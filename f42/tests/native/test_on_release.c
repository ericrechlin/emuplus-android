// The ON key of the HP-42S, with its own ROM and the app's core: a press must be taken wherever ON comes up.
// While ON is down the ROM waits for the keys to come up, in turns: each turn is an interrupt of its own. A key
// that comes up between two of them is seen by neither.
//
// GPL-2.0-or-later.
#define EvalOpcode TestOpcode				// the engine's loop calls the test before each instruction
#include "engine.c"
#undef EvalOpcode
extern VOID EvalOpcode(LPBYTE I);
#include <stdio.h>
#include <unistd.h>
#include <assert.h>
void win32Init();
VOID KeyboardUserBegin(VOID); VOID KeyboardUserEnd(VOID); BOOL KeyboardStep(VOID); VOID KeyboardQueueEvent(BOOL bPress, UINT out, UINT in);

static CHIPSET_M sAsleep;					// the calculator asleep, before each press
static LPBYTE pbyAsleep;
static volatile LONG lOps;					// instructions since ON went down; -1: no press runs
static LONG lReleaseAt;						// ON comes up before this one; -1: never
static LONG lReads, lReadsAtUp;				// A=IN and C=IN since the interrupt began
static volatile DWORD dwUpAt;						// where the ROM was when ON came up
static LONG lTurn[8], lTurnReads[8], nTurn; static DWORD dwTurnCycles[8];	// where the first turns begin, and the reads of the one before
static volatile LONG nTaken;				// times the ROM took ON for pressed and let go
static LONG lReadsAfter;					// reads from the release until the ROM goes on

static BOOL bWasDown;
static DWORD dwKeyDown, dwKeyWas; static LONG nKeyReads;	// how long a key of the last column was down
static LONG nSlow;							// the core gets 1 ms of rest after so many instructions

static BOOL IsRead(DWORD pc)
{
	BYTE op[3];

	Npeek(op,pc,sizeof op);
	return op[0] == 8 && op[1] == 0 && (op[2] == 2 || op[2] == 3);
}

VOID TestOpcode(LPBYTE I)
{
	if (lOps >= 0)
	{
		if (Chipset.pc == 0x0000F)
		{
			if (nTurn < ARRAYSIZEOF(lTurn)) { dwTurnCycles[nTurn] = (DWORD) Chipset.cycles; lTurn[nTurn] = lOps; lTurnReads[nTurn++] = lReads; }
			lReads = 0;
		}
		if (lOps == lReleaseAt)
		{
#ifdef EMUPLUS_ON_TURNS
			KeyboardOnNote();				// the calculator chooses the moment
#else
			Chipset.IR15X = 0;				// as KeyboardEvent() does it
			ScanKeyboard(FALSE,FALSE);
#endif
		}
		if (bWasDown && Chipset.IR15X == 0) { dwUpAt = Chipset.pc; lReadsAtUp = lReads; lReadsAfter = 0; }
		bWasDown = Chipset.IR15X != 0;
		if (Chipset.pc == 0x0015A) ++nTaken;
		if (Chipset.Keyboard_Row[0]) { if (!dwKeyDown) { dwKeyDown = GetTickCount(); nKeyReads = 0; } if (IsRead(Chipset.pc)) ++nKeyReads; }
		else if (dwKeyDown) { dwKeyWas = GetTickCount() - dwKeyDown; dwKeyDown = 0; }
		if (nSlow && lOps % nSlow == 0) usleep(1000);
		if (IsRead(Chipset.pc)) { ++lReads; ++lReadsAfter; }
		++lOps;
	}
	EvalOpcode(I);
}

static BOOL WaitUp(VOID)					// until the core has seen ON come up
{
	DWORD dwStart = GetTickCount();

	while (dwUpAt == 0) { if (GetTickCount() - dwStart > 20000) return FALSE; usleep(200); }
	return TRUE;
}

static BOOL WaitAsleep(DWORD ms)			// asleep for 10 ms without a break
{
	DWORD dwStart = GetTickCount(), dwSince = dwStart;

	while (GetTickCount() - dwSince < 10)
	{
		if (!Chipset.Shutdn || Chipset.bShutdnWake) dwSince = GetTickCount();
		if (GetTickCount() - dwStart > ms) return FALSE;
		usleep(500);
	}
	return TRUE;
}

static VOID On(BOOL bDown)
{
	Chipset.IR15X = bDown ? 0x8000 : 0;
	ScanKeyboard(FALSE,FALSE);
}

// One press from the same sleep each time. TRUE: the calculator has done something with it.
static BOOL Press(LONG lAt)
{
	QWORD qwCycles;

	memcpy(&Chipset,&sAsleep,sizeof Chipset);
	memcpy(mNCE2,pbyAsleep,Chipset.NCE2Size);
	lReleaseAt = lAt;
	lReads = nTurn = nTaken = 0;
	dwUpAt = 0;
	lOps = 0;
	On(TRUE);
	if (!WaitUp() || !WaitAsleep(20000)) { printf("does not go to sleep again, released at %ld\n",(long) lAt); exit(1); }
	lOps = -1;
	return nTaken == 1 && memcmp(Chipset.IORam,sAsleep.IORam,0x2F8) != 0;	// the display's part
}

// Keys through the app's queue, polled every few ms as the UI thread does it.
static VOID Pause(DWORD ms)
{
	DWORD dwEnd = GetTickCount() + ms;

	while ((int) (GetTickCount() - dwEnd) < 0) { KeyboardStep(); usleep(1000 + rand() % 4000); }
}
static VOID Key(BOOL bPress, UINT out, UINT in)
{
	KeyboardUserBegin(); KeyboardQueueEvent(bPress,out,in); KeyboardUserEnd();
}
static VOID Tap(UINT out, UINT in, DWORD ms) { Key(TRUE,out,in); Pause(ms); Key(FALSE,out,in); }
static VOID AllDone(VOID) { while (KeyboardStep()) usleep(1000 + rand() % 4000); }
static VOID Restore(VOID)
{
	lOps = -1;
	memcpy(&Chipset,&sAsleep,sizeof Chipset);
	memcpy(mNCE2,pbyAsleep,Chipset.NCE2Size);
	lReleaseAt = -1; lReads = nTurn = nTaken = 0; dwUpAt = 0; lOps = 0;
}
static VOID Remember(VOID) { memcpy(&sAsleep,&Chipset,sizeof Chipset); memcpy(pbyAsleep,mNCE2,Chipset.NCE2Size); }

enum { ONCE, TWICE, WITH_PLUS, WITH_MINUS, CLEAR_ALL, IN_PROGRAM, CLOSED };
static BYTE byCleared[0x2F8];				// the display with "Memory Clear"
static UINT Result(VOID) { UINT s = Chipset.IORam[DSPTEST] * 16 + Chipset.IORam[CONTRAST]; for (UINT i = 0; i < sizeof byCleared; ++i) s = s * 31 + Chipset.IORam[i]; return s; }
static UINT nResult; static BOOL bFirst;
static LONG Row(const char *szName, int nHow, LONG nPresses, DWORD dwLeast, DWORD dwMost)
{
	LONG n, nBad = 0;
	DWORD dwLongest = 0;

	for (n = 0; n < nPresses; ++n)
	{
		DWORD ms = dwLeast + rand() % (dwMost - dwLeast + 1), dwAt;
		BOOL  bGood, bUp = FALSE;

		Restore();
		if (nHow == IN_PROGRAM) { Tap(1,1,60); AllDone(); Pause(40 + rand() % 60); nTaken = 0; if (Chipset.Shutdn) printf("  the program does not run\n"); }
		if (nHow == TWICE) { Tap(0,0x8000,ms); Pause(rand() % 80); }
		if (nHow == WITH_PLUS || nHow == WITH_MINUS) { Key(TRUE,0,0x8000); Pause(60); Tap(0,nHow == WITH_PLUS ? 1 : 2,ms); Pause(60); Key(FALSE,0,0x8000); }
		else if (nHow == CLEAR_ALL) { Key(TRUE,0,0x8000); Pause(60); Key(TRUE,5,64); Pause(60); Tap(0,64,ms); Pause(60); Key(FALSE,5,64); Pause(60); Key(FALSE,0,0x8000); }
		else Tap(0,0x8000,ms);
		dwAt = GetTickCount();
		if (nHow == CLOSED) { KeyboardFinish(); bUp = Chipset.IR15X == 0 && (Chipset.in & 0x8000) == 0; }	// saved, closed, another calculator
		AllDone();
		if (GetTickCount() - dwAt > dwLongest) dwLongest = GetTickCount() - dwAt;
		if (nHow >= WITH_PLUS && nHow <= CLEAR_ALL && n == 0) bFirst = TRUE;
		if (!WaitUp() || !WaitAsleep(20000)) { printf("%s: does not go to sleep again, at %05X\n",szName,(UINT) Chipset.pc); exit(1); }
		if (bFirst)
		{
			LONG nRam = 0;

			for (UINT i = 0; i < Chipset.NCE2Size; ++i) nRam += mNCE2[i] != pbyAsleep[i];
			nResult = Result(); bFirst = FALSE;
			printf("  %s: contrast %X%X to %X%X, display %s, %ld nibbles of the memory changed; the key was down for %lu ms, %ld reads\n",szName,sAsleep.IORam[DSPTEST],sAsleep.IORam[CONTRAST],
				   Chipset.IORam[DSPTEST],Chipset.IORam[CONTRAST],memcmp(Chipset.IORam,byCleared,sizeof byCleared) == 0 ? "Memory Clear" : "another",(long) nRam,(unsigned long) dwKeyWas,(long) nKeyReads);
		}
		if (nHow >= WITH_PLUS && nHow <= CLEAR_ALL) bGood = Chipset.IR15X == 0 && Result() == nResult;	// each time the same
		else if (nHow == CLOSED) bGood = bUp;
		else bGood = Chipset.IR15X == 0 && nTaken == (nHow == TWICE ? 2 : 1);
		if (!bGood && ++nBad <= 8) printf("  %s: wrong at %ld, %lu ms: up at %05X, taken %ld\n",szName,(long) n,(unsigned long) ms,(UINT) dwUpAt,(long) nTaken);
	}
	lOps = -1;
	printf("%s: %ld of %ld wrong; the queue was empty at most %lu ms after the finger\n",szName,(long) nBad,(long) nPresses,(unsigned long) dwLongest);
	return nBad;
}

// A program that reads the keys itself, with interrupts off, and never ends: ON must come up all the same.
static LONG Alone(BOOL bOwnSpeed)
{
	static const BYTE byLoop[] = { 8,0,2, 6,0xC,0xF,0xF };	// A=IN, and back to it
	DWORD dwAt, dwUp;
	LONG  nBad;

	if (!bOwnSpeed) { Restore(); lOps = -1; memcpy(mNCE2 + 0x4000,byLoop,sizeof byLoop); Chipset.pc = 0x54000; Chipset.inte = FALSE; Chipset.bShutdnWake = TRUE; SetEvent(hEventShutdn); }
	SetSpeed(bOwnSpeed);
	Key(TRUE,0,0x8000); Pause(300); Key(FALSE,0,0x8000);
	dwAt = GetTickCount();
	while (Chipset.IR15X && KeyboardStep()) usleep(1000);
	dwUp = GetTickCount() - dwAt;
	AllDone();
	nBad = Chipset.IR15X != 0 || Chipset.pc < 0x54000 || Chipset.pc > 0x54003;
	printf("a program that never ends, %s speed: ON is %s %lu ms after the finger, the next key can come after %lu\n",bOwnSpeed ? "its own" : "full",nBad ? "DOWN, or it does not run," : "up",(unsigned long) dwUp,(unsigned long) (GetTickCount() - dwAt));
	return nBad;
}

static VOID TypeProgram(VOID)				// LBL 01, GTO 01
{
	static const BYTE key[][2] = { {5,2},{1,1}, {5,2},{1,2},{5,64},{3,1},{3,2}, {5,2},{0,64},{3,1},{3,2}, {5,2},{1,1} };

	lOps = -1;
	for (UINT i = 0; i < ARRAYSIZEOF(key); ++i) { Tap(key[i][0],key[i][1],80); AllDone(); WaitAsleep(2000); }
}

int main(int argc, char **argv)
{
	FILE *f = fopen(argv[1],"rb");
	LONG i, nLost = 0, nLostInWait = 0, nTried = 0;
	DWORD dwThread;
	LONG nTaps = argc > 2 ? atoi(argv[2]) : 200;

	srand(argc > 3 ? atoi(argv[3]) : 1);

	setvbuf(stdout,NULL,_IONBF,0);
	assert(f && fseek(f,0,SEEK_END) == 0);
	i = ftell(f); rewind(f);
	pbyRom = malloc(2 * i); dwRomSize = 2 * i;
	assert(pbyRom && fread(pbyRom + i,1,i,f) == (size_t) i);
	fclose(f);
	for (LONG n = 0; n < i; ++n) { BYTE b = pbyRom[i + n]; pbyRom[2 * n] = b & 15; pbyRom[2 * n + 1] = b >> 4; }

	win32Init();
	InitializeCriticalSection(&csGDILock); InitializeCriticalSection(&csLcdLock); InitializeCriticalSection(&csKeyLock);
	InitializeCriticalSection(&csT1Lock); InitializeCriticalSection(&csT2Lock); InitializeCriticalSection(&csSlowLock);
	InitializeCriticalSection(&csIOLock); InitializeCriticalSection(&csDbgLock);
	QueryPerformanceFrequency(&lFreq);
	hEventShutdn = CreateEvent(NULL,FALSE,FALSE,NULL);
	hEventDebug = CreateEvent(NULL,FALSE,FALSE,NULL);
	nCurrentHardware = HDW_LEWIS; cCurrentRomType = Chipset.type = 'D'; nCurrentClass = 32;
	Chipset.RegBase = 0x40300; Chipset.RegMask = 0xFFFF0; Chipset.DispBase = 0x40000; Chipset.DispMask = 0xFFC00;
	Chipset.NCE2Base = 0x50000; Chipset.NCE2Mask = 0xF0000; Chipset.NCE3Base = 0x20000; Chipset.NCE3Mask = 0xE0000;
	Chipset.RomMask = 0xE0000; Chipset.RomSize = _KB(64); Chipset.NCE3Size = _KB(32);
	Chipset.NCE2Ram = TRUE; Chipset.NCE2Size = _KB(32);
	Chipset.IORam[RATECTL] = 7; Chipset.IORam[LPE] = RST;
	mNCE2 = calloc(Chipset.NCE2Size,1); pbyAsleep = malloc(Chipset.NCE2Size);
	bRealSpeed = FALSE;
	InitIO(); CpuReset();
	lOps = -1; nState = SM_INVALID; nNextState = SM_RUN;
	bWasDown = FALSE;
	hThread = CreateThread(NULL,0,WorkerThread,NULL,0,&dwThread);
	assert(hThread && WaitAsleep(20000));
	// New from the factory: ON until it runs and sleeps between keys, with "Memory Clear" in the display.
	for (i = 0; ; ++i)
	{
		printf("asleep at %05X, display %s, in %04X inte %d\n",(UINT) Chipset.pc,(Chipset.IORam[DSPCTL] & DON) ? "on" : "off",Chipset.in,Chipset.inte);
		if (Chipset.pc == 0x00A67 && (Chipset.IORam[DSPCTL] & DON)) break;
		if (i == 10) { printf("does not switch on\n"); return 2; }
		On(TRUE); usleep(200000); On(FALSE);
		usleep(100000);
		if (!WaitAsleep(20000)) { printf("runs on at %05X\n",(UINT) Chipset.pc); return 2; }
	}
	memcpy(&sAsleep,&Chipset,sizeof Chipset);
	memcpy(pbyAsleep,mNCE2,Chipset.NCE2Size);

	if (!Press(100000)) { printf("up at %05X, not taken\n",(UINT) dwUpAt); return 2; }	// in the middle of the first wait: the message goes
	printf("up in the wait at %05X, read %ld of its turn: taken, the ROM read the keys %ld times more\n",(UINT) dwUpAt,(long) lReadsAtUp,(long) lReadsAfter);
	Press(3000000);							// long enough for three turns
	for (i = 0; i < nTurn; ++i) printf("turn at %ld after %ld reads\n",(long) lTurn[i],(long) lTurnReads[i]);
	if (nTurn < 3) { printf("only %ld turns, up at %05X\n",(long) nTurn,(UINT) dwUpAt); return 2; }
	printf("turns begin at %ld, %ld, %ld; %ld and %ld reads in one\n",(long) lTurn[0],(long) lTurn[1],(long) lTurn[2],(long) lTurnReads[1],(long) lTurnReads[2]);
	printf("one turn takes %lu cycles, %lu ms at the calculator's own speed\n",(unsigned long) (dwTurnCycles[2] - dwTurnCycles[1]),
		   (unsigned long) ((QWORD) (dwTurnCycles[2] - dwTurnCycles[1]) * 1000 / ((QWORD) dwLewisCycles * SAMPLE)));
	LONG lSecond = lTurn[1], lOne = lTurn[2] - lTurn[1];

	BOOL bWas = FALSE;
	for (i = lSecond - 6000; i < lSecond + 400; i += i < lSecond - 600 ? 20 : 1)	// each instruction around the change of turns
	{
		BOOL bLost = !Press(i);

		++nTried; nLost += bLost;
		if (bLost != bWas) printf("  %s from %ld on, up at %05X after %ld reads\n",bLost ? "lost" : "taken",(long) (i - lSecond),(UINT) dwUpAt,(long) lReadsAtUp);
		bWas = bLost;
	}
	printf("around the change of turns: %ld of %ld lost\n",(long) nLost,(long) nTried);
	for (i = 0; i < 5 * nTaps; ++i) if (!Press(lSecond + 400 + (LONG) ((QWORD) i * (lOne - 800) / (5 * nTaps)))) { ++nLostInWait; printf("lost at %05X\n",(UINT) dwUpAt); }
	printf("elsewhere in the turn: %ld of %ld lost\n",(long) nLostInWait,(long) (5 * nTaps));
	fflush(stdout);
	nLost += nLostInWait;
	nLost += Row("a tap of 20 to 120 ms",ONCE,nTaps,20,120);
	nLost += Row("two taps, 0 to 80 ms apart",TWICE,nTaps / 5,40,80);
	memcpy(byCleared,sAsleep.IORam,sizeof byCleared);
	nLost += Row("ON held, + tapped",WITH_PLUS,nTaps / 10,60,100);
	nLost += Row("ON held, - tapped",WITH_MINUS,nTaps / 10,60,100);
	nLost += Row("closed just after the finger",CLOSED,nTaps / 10,40,80);
	nSlow = 500; nLost += Row("the calculator gets little time",ONCE,nTaps / 10,40,80); nSlow = 0;
	SetSpeed(TRUE); nLost += Row("at its own speed",ONCE,nTaps / 25,40,900); nLost += Row("at its own speed, closed just after the finger",CLOSED,nTaps / 25,40,900); nLost += Row("at its own speed, ON held, + tapped",WITH_PLUS,1,60,61); nLost += Row("at its own speed, ON held, - tapped",WITH_MINUS,1,60,61); SetSpeed(FALSE);
	Restore(); lOps = -1; Chipset.IR15X = 0; TypeProgram(); WaitAsleep(2000); Remember();
	nLost += Row("ON held with the two keys that clear all",CLEAR_ALL,nTaps / 20,60,100);
	SetSpeed(TRUE); nLost += Row("at its own speed, the two keys that clear all",CLEAR_ALL,1,400,500); SetSpeed(FALSE);
	nLost += Row("while a program runs",IN_PROGRAM,nTaps / 5,40,80);
	nLost += Alone(FALSE) + Alone(TRUE);
	return nLost != 0;
}

// What the core calls of the rest of the app: nothing of it matters here.
CRITICAL_SECTION csGDILock, csLcdLock, csKeyLock, csT1Lock, csT2Lock, csSlowLock, csIOLock, csDbgLock;
LARGE_INTEGER lFreq;
HANDLE hThread, hEventShutdn;
HWND hWnd;
LPBYTE mNCE2, mNCE3, sNCE2, sNCE3, pbyRom;
DWORD dwRomSize;
UINT nCurrentHardware, nCurrentClass;
BYTE cCurrentRomType;
static VOID NoContrast(VOID) {}
VOID (*UpdateContrast)(VOID) = NoContrast;
VOID StartDisplay(VOID) {}
VOID StopDisplay(VOID) {}
VOID UpdateAnnunciators(DWORD dwUpdateMask) {}
VOID StartBatMeasure(VOID) {}
VOID StopBatMeasure(VOID) {}
VOID KeyMacroRecord(BOOL bPress, UINT out, UINT in) {}
LRESULT OnToolMacroStop(VOID) { return 0; }
VOID SoundOut(CHIPSET_M *w, WORD wOut) {}
BOOL KmlReleaseBefore(BYTE nId) { return FALSE; }
BOOL KmlKeyLooks(BYTE nId, BOOL bPress) { return FALSE; }
BOOL KmlReleasePresses(BYTE nId) { return FALSE; }
VOID KmlRunRelease(BYTE nId) {}
VOID RunKeyNow(BYTE nId, BOOL bPress) {}
BOOL CheckBreakpoint(DWORD dwAddr, DWORD wRange, UINT nType) { return FALSE; }
VOID GetBatteryState(BOOL *pbLBI, BOOL *pbVLBI) { *pbLBI = *pbVLBI = FALSE; }
VOID IrPrinter(BYTE c) {}
VOID NotifyDebugger(INT nType) {}
VOID UpdateDbgCycleCounter(VOID) {}
BOOL bLowBatDisable;
int jniDetachCurrentThread(void) { return 0; }
VOID SoundBeep(DWORD dwFrequency, DWORD dwDuration) {}
