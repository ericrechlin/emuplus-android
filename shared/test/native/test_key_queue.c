// The queue of the keys typed on the Emu28+, Emu42+ and Emu48+ (cpp/key-queue.inc), with a calculator and a
// clock that the test moves: nothing here sleeps for real.
//
// GPL-2.0-or-later.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned char BYTE;
typedef int BOOL;
typedef unsigned int UINT;
typedef uint32_t DWORD;
typedef int32_t LONG;
#define VOID void
#define TRUE 1
#define FALSE 0
#define EnterCriticalSection(p)
#define LeaveCriticalSection(p)
enum { SM_RUN, SM_INVALID };

static DWORD dwClock = 1000;				// ms
static UINT  nSleeps;
static DWORD GetTickCount(VOID) { return dwClock; }
static VOID  Calculator(VOID);
static VOID  Sleep(DWORD ms) { ++nSleeps; while (ms--) { ++dwClock; Calculator(); } }

// what keyboard.c has around the queue
#define KeyHoldMin		50
#define KeyWaitPress	500
#define KeyWaitRelease	250
#define KeyReadSettle	24
#define KeyDeafMs		2000
#define KeyRuleFor(bPress)	(bPress)
#define KeyHoldEnd(bPress)
#define KeyUnseen(bPress,o,i)	FALSE
#define KeyRun				0
#define KeyRunSet(d)		((void) (d))
#define KeyCycles(ms)	((ms) * 1000)
static struct { BOOL Shutdn, bShutdnWake; UINT in; uint64_t cycles; } Chipset;
static UINT  nState = SM_RUN;
static BOOL  bStepping, bKeyAgain, bKeyboardPc, bReadSeen, bDeaf;
static LONG  lWatchRows;
static DWORD dwKeyTime, dwReadTick, dwReadCycles, dwDeafUntil;
#define KeyScanMs		500
static BOOL  bTaken;
static BOOL  KeyScansOver(VOID) { return bTaken; }

VOID KeyboardFinish(VOID);
VOID KeyboardEvent(BOOL bPress, UINT out, UINT in);
static VOID KeyboardEventNow(BOOL bPress, UINT out, UINT in);
static VOID KeyboardHoldBegin(BOOL bPress);
static VOID RunKeyNow(BYTE nId, BOOL bPress);
static BOOL KmlKeyLooks(BYTE nId, BOOL bPress);
static BOOL KmlReleaseBefore(BYTE nId);

#include "key-queue.inc"

// The calculator: reads a key nReadAfter ms after it changed and has taken it nTakeAfter ms after that.
static char  szGot[8192];
static UINT  nReadAfter, nTakeAfter;
static BOOL  bLooks;						// the PC keys' scripts look into the memory
static UINT  nHeld;							// a key that is still down, and has to be let go first
static DWORD dwChanged;

static BOOL  bStarved;						// a busy phone: the calculator gets no time

static VOID Calculator(VOID)
{
	if (bStarved) return;
	if (!Chipset.Shutdn) Chipset.cycles += 4000;	// four times the speed of the real one
	if (lWatchRows == 0) return;
	if (!bReadSeen && nReadAfter && dwClock - dwChanged >= nReadAfter) 
	{
		bReadSeen = TRUE;
		dwReadTick = dwClock;
		dwReadCycles = (DWORD) Chipset.cycles;
	}
	bTaken = bReadSeen && dwClock - dwReadTick >= nTakeAfter;
}

static VOID Put(BOOL bPress, UINT in)
{
	size_t n = strlen(szGot);
	snprintf(szGot + n,sizeof(szGot) - n,"%c%c",bPress ? '+' : '-',(char) in);
	lWatchRows = 1;
	bReadSeen = bTaken = FALSE;
	dwChanged = dwClock;
	KeyboardHoldBegin(bPress);
}

static VOID KeyboardEventNow(BOOL bPress, UINT out, UINT in)
{
	(void) out;
	if (nState != SM_RUN) return;
	if (bPress && nHeld && nHeld != in)
	{
		UINT held = nHeld;
		nHeld = 0;
		Put(FALSE,held);
		bKeyAgain = TRUE;
		return;
	}
	if (bPress) nHeld = in; else if (nHeld == in) nHeld = 0; else return;
	Put(bPress,in);
}

// A small letter is one calculator key; a capital is shift (s), then the letter.
static VOID RunKeyNow(BYTE nId, BOOL bPress)
{
	BOOL bCapital = nId >= 'A' && nId <= 'Z';

	if (bCapital && bPress) { KeyboardQueueEvent(TRUE,0,'s'); KeyboardQueueEvent(FALSE,0,'s'); }
	KeyboardQueueEvent(bPress,0,bCapital ? nId + 32 : nId);
}
static BOOL KmlKeyLooks(BYTE nId, BOOL bPress) { (void) nId; return bLooks && bPress; }

// '3' sends its calculator key when it is let go, or before the next key goes down
static BOOL  bThree;
static BOOL KmlReleaseBefore(BYTE nId)
{
	if (!bThree || nId == '3') return FALSE;
	bThree = FALSE;
	KeyboardQueueEvent(TRUE,0,'3');
	KeyboardQueueEvent(FALSE,0,'3');
	return TRUE;
}

static VOID Type(BYTE nId, BOOL bPress)
{
	KeyboardUserBegin();
	if (!KeyboardQueuePc(nId,bPress)) abort();
	KeyboardUserEnd();
}
static VOID Tap(BYTE nId) { Type(nId,TRUE); Type(nId,FALSE); }

// The UI thread asks every 5 ms. Returns the ms it took until nothing was left.
static DWORD Run(DWORD dwMost)
{
	DWORD dwStart = dwClock;
	UINT i;

	while (KeyboardStep() && dwClock - dwStart < dwMost)
		for (i = 0; i < 5; ++i) { ++dwClock; Calculator(); }
	return dwClock - dwStart;
}

static VOID Start(UINT nRead, UINT nTake)
{
	KeyboardWork(FALSE);
	dwClock += 10000;
	memset(&sTyped,0,sizeof(sTyped));
	memset(&sEdges,0,sizeof(sEdges));
	bHolding = bSettling = bStepDeaf = bDeaf = bNoScans = bLooks = FALSE;
	lWatchRows = 0;
	Chipset.Shutdn = Chipset.bShutdnWake = bThree = FALSE;
	Chipset.in = 1;
	nState = SM_RUN;
	nHeld = nSleeps = 0;
	bStarved = FALSE;
	szGot[0] = 0;
	nReadAfter = nRead;
	nTakeAfter = nTake;
}

#define CHECK(c) do { if (!(c)) { printf("line %d: %s; got %s, clock %u\n",__LINE__,#c,szGot,(unsigned) dwClock); return 1; } } while (0)

int main(void)
{
	DWORD dw;
	UINT i;

	// in the order typed, a shifted one as two keys, and the UI thread never sleeps
	Start(5,5);
	Tap('a'); Tap('B'); Tap('c');
	dw = Run(5000);
	CHECK(!strcmp(szGot,"+a-a+s-s+b-b+c-c"));
	CHECK(nSleeps == 0);
	CHECK(dw < 8 * (KeyHoldMin + 10));

	// the first change is with the calculator at once, and the next key brings the queue on, even if nobody asks
	Start(5,5);
	Type('a',TRUE);
	CHECK(!strcmp(szGot,"+a"));
	for (i = 0; i < 100; ++i) { ++dwClock; Calculator(); }
	Type('a',FALSE);
	CHECK(!strcmp(szGot,"+a-a"));

	// a busy device: a press stays until the calculator has taken it, however late, and the next one waits
	Start(5,350);
	Tap('a'); Tap('b');
	Run(300);
	CHECK(!strcmp(szGot,"+a"));
	Run(5000);
	CHECK(!strcmp(szGot,"+a-a+b-b"));
	CHECK(nSleeps == 0);

	// keys typed while others wait come after them
	Start(5,200);
	Tap('A');
	Run(50);
	Tap('b');
	Run(5000);
	CHECK(!strcmp(szGot,"+s-s+a-a+b-b"));

	// rolling: b goes down before a is up. a is let go first, then b is pressed, and only once
	Start(5,5);
	Type('a',TRUE); Type('b',TRUE); Type('a',FALSE); Type('b',FALSE);
	Run(5000);
	CHECK(!strcmp(szGot,"+a-a+b-b"));

	// the repeats of a held key do not pile up behind a slow calculator, but the key typed twice is two
	Start(5,200);
	Tap('x');
	KeyboardStep();
	for (i = 0; i < 40; ++i) Type('a',TRUE);
	Type('a',FALSE); Tap('a');
	Run(9000);
	CHECK(!strcmp(szGot,"+x-x+a-a+a-a"));

	// a calculator that does not look at the keyboard: one long wait, then the keys go at the plain pace
	Start(0,0);
	Tap('a'); Tap('b'); Tap('c');
	dw = Run(9000);
	CHECK(!strcmp(szGot,"+a-a+b-b+c-c"));
	CHECK(dw >= KeyWaitPress && dw < KeyWaitPress + 5 * (KeyHoldMin + 10));

	// a busy phone: the calculator gets no time for four seconds, and then takes the keys. None is lost, and the
	// calculator does not count as one that does not look
	Start(5,5);
	bStarved = TRUE;
	Tap('a'); Tap('b');
	Run(4000);
	CHECK(!strcmp(szGot,"+a") && !bDeaf);
	bStarved = FALSE;
	Run(200);
	bStarved = TRUE;						// and once more, with a key let go
	Run(1000);
	bStarved = FALSE;
	CHECK(!bDeaf);
	Run(5000);
	CHECK(!strcmp(szGot,"+a-a+b-b"));

	// off: it sleeps and the keys do not wake it. They hold up what comes after them for half a second, once
	Start(0,0);
	Chipset.Shutdn = TRUE;
	Chipset.in = 0;
	Tap('a'); Tap('b'); Tap('c');
	dw = Run(9000);
	CHECK(!strcmp(szGot,"+a-a+b-b+c-c") && bDeaf);
	CHECK(dw >= KeyWaitPress && dw < KeyWaitPress + 5 * (KeyHoldMin + 10));

	// asleep, and woken by the key, on a busy phone: it is only late
	Start(5,5);
	bStarved = Chipset.Shutdn = Chipset.bShutdnWake = TRUE;
	Tap('a');
	Run(3000);
	CHECK(!strcmp(szGot,"+a") && !bDeaf);
	bStarved = Chipset.Shutdn = Chipset.bShutdnWake = FALSE;
	Run(5000);
	CHECK(!strcmp(szGot,"+a-a"));

	// a key let go early is with the calculator before the script of the next one looks into the memory
	Start(5,5);
	bThree = bLooks = TRUE;
	Tap('a');
	Run(300);
	CHECK(!strcmp(szGot,"+3-3"));
	Chipset.Shutdn = TRUE;
	Run(5000);
	CHECK(!strcmp(szGot,"+3-3+a-a"));

	// a calculator that never gets time does not hold the keys for ever
	Start(5,5);
	bStarved = TRUE;
	Tap('a');
	dw = Run(9000);
	CHECK(!strcmp(szGot,"+a-a") && !bDeaf);
	CHECK(dw >= KeyWaitStill + KeyWaitMost && dw < KeyWaitStill + KeyWaitMost + 50);

	// the timer the ROM waits for between two scans is late: the calculator runs, and needs a second. Not lost
	Start(5,1000);
	Tap('a');
	Run(900);
	CHECK(!strcmp(szGot,"+a"));
	Run(5000);
	CHECK(!strcmp(szGot,"+a-a") && !bNoScans);

	// a calculator that reads a key once and never scans it: one long wait in a burst of keys
	Start(5,1000000);
	Tap('a');
	dw = Run(9000);
	CHECK(!strcmp(szGot,"+a-a") && bNoScans);
	CHECK(dw >= KeyWaitMost && dw < KeyWaitMost + 300);

	// a script that looks into the memory waits until the calculator is done, but not for ever
	Start(5,5);
	bLooks = TRUE;
	Tap('a');
	Run(300);
	CHECK(!strcmp(szGot,""));
	Chipset.Shutdn = TRUE;
	Run(5000);
	CHECK(!strcmp(szGot,"+a-a"));
	Chipset.Shutdn = FALSE;
	Tap('b'); Tap('c');
	dw = Run(5000);
	CHECK(!strcmp(szGot,"+a-a+b-b+c-c"));
	CHECK(dw >= KeySettleStep && dw < KeySettleStep + 400);

	// before the calculator is saved or closed: all keys are done, in a bounded time
	Start(5,1000);
	Tap('a'); Tap('B');
	dw = dwClock;
	KeyboardFinish();
	CHECK(!strcmp(szGot,"+a-a+s-s+b-b"));
	CHECK(dwClock - dw <= KeyFinishMs + 1);
	CHECK(!KeyboardStep());

	// more keys than the queue holds: none is dropped, and none passes another
	Start(5,1000);
	for (i = 0; i < KQ_SIZE; ++i) Tap((BYTE) ('a' + i % 26));
	Run(1000000);
	CHECK(strlen(szGot) == KQ_SIZE * 4);
	for (i = 0; i < KQ_SIZE; ++i)
		CHECK(szGot[i * 4 + 1] == (char) ('a' + i % 26) && szGot[i * 4] == '+' && szGot[i * 4 + 2] == '-');

	// a calculator that is not running takes no keys, and keeps none for later
	Start(5,5);
	nState = SM_INVALID;
	Tap('a');
	Run(1000);
	nState = SM_RUN;
	Run(1000);
	CHECK(!strcmp(szGot,""));

	printf("key queue: ok\n");
	return 0;
}
