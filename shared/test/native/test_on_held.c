// ON of the HP-28C and HP-48 (key-on.inc, key-queue.inc) with a clock of the test's own: on a busy phone the
// calculator can stand still for longer than a finger holds ON, and must still see it.
//
// GPL-2.0-or-later.
#include <stdio.h>
#include "keyboard.c"

CHIPSET Chipset;
CRITICAL_SECTION csKeyLock;
UINT  nState = SM_RUN;
BOOL  bInterrupt;
HANDLE hEventShutdn;
#if EMUXX == 48
DWORD dwT2Cycles = 123;						// CPU cycles in 1/16384 s, as for the G series
BYTE  cCurrentRomType = 'G';
VOID  UpdateKdnBit(VOID)				{}
#else
DWORD dwSaturnCycles = 39;
#endif
VOID  AdjKeySpeed(VOID)					{}
VOID  KeyMacroRecord(BOOL b, UINT out, UINT in)	{}
VOID  RunKeyNow(BYTE nId, BOOL b)		{}
BOOL  KmlKeyLooks(BYTE nId, BOOL b)		{ return FALSE; }
BOOL  KmlReleaseBefore(BYTE nId)		{ return FALSE; }
enum MMUMAP MapData(DWORD d)			{ return M_ROM; }
VOID  Npeek(BYTE *a, DWORD d, UINT s)	{ memset(a,0,s); }
static DWORD now = 1000;					// PC time in ms

DWORD GetTickCount(VOID)				{ return now; }
void  Sleep(int ms)						{ now += ms; }
VOID  EnterCriticalSection(CRITICAL_SECTION *p)	{}
VOID  LeaveCriticalSection(CRITICAL_SECTION *p)	{}
BOOL  SetEvent(HANDLE h)				{ return TRUE; }
BOOL  ResetEvent(HANDLE h)				{ return TRUE; }
HANDLE CreateEvent(LPVOID a, BOOL b, BOOL c, LPCTSTR s)	{ return (HANDLE) &csKeyLock; }
DWORD WaitForSingleObject(HANDLE h, DWORD ms)	{ now += ms; return WAIT_TIMEOUT; }

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static void Finger(BOOL bPress)			{ KeyboardUserBegin(); KeyboardQueueEvent(bPress,0,0x8000); KeyboardUserEnd(); }
static BOOL OnIsDown(void)				{ return Chipset.IR15X != 0; }
static void Wait(DWORD ms)				{ for (; ms; --ms) { ++now; KeyboardStep(); } }		// the calculator stands still
static void Reads(int n)				{ while (n-- > 0) { Chipset.cycles += 60; ScanKeyboard(TRUE,FALSE); } }
static void Runs(DWORD ms)				{ for (; ms; --ms) { Chipset.cycles += KeyCycles(1); ++now; KeyboardStep(); } }
static void Awake(void)					// all keys up, the calculator runs outside of any interrupt routine
{
	Chipset.inte = TRUE;
	Chipset.Shutdn = Chipset.bShutdnWake = FALSE;
	Runs(6000);
	KeyboardTurnEnd();
	CHECK(!OnIsDown());
}

int main(void)
{
	// the calculator stands still while ON is tapped, and then finds it
	Awake();
	Finger(TRUE); CHECK(OnIsDown());
	Wait(30); Finger(FALSE);
	Wait(1000); CHECK(OnIsDown());
	Chipset.inte = FALSE;					// ON's interrupt routine begins
	Reads(OnReadsLeast - 1); Wait(5); CHECK(OnIsDown());
	Reads(1); CHECK(!OnIsDown());
	Awake();

	// the routine has read ON while the finger was down, and the calculator sleeps until ON comes up
	Finger(TRUE); Chipset.inte = FALSE; Reads(70); Chipset.Shutdn = TRUE;
	Wait(3000); CHECK(OnIsDown());
	Finger(FALSE); Wait(1); CHECK(!OnIsDown());
	Awake();

	// the routine of the key before still runs: ON waits for its end, and its reads do not count
	Chipset.inte = FALSE;
	Finger(TRUE); CHECK(!OnIsDown());
	Wait(30); Finger(FALSE);
	Reads(100); Wait(1000); CHECK(!OnIsDown());
	Chipset.inte = TRUE; KeyboardTurnEnd(); Wait(1); CHECK(OnIsDown());
	Wait(200); CHECK(OnIsDown());
	Chipset.inte = FALSE; Reads(OnReadsLeast); CHECK(!OnIsDown());
	Awake();

	// a finger holds another key and its routine goes on: ON does not wait for that finger
	Chipset.inte = FALSE;
	Finger(TRUE); Runs(200); CHECK(!OnIsDown());
	Runs(100); CHECK(OnIsDown());
	Finger(FALSE);
	Awake();

	// a program runs and never looks at ON
	Finger(TRUE); Runs(30); Finger(FALSE); CHECK(OnIsDown());
	Runs(300); CHECK(!OnIsDown());
	Awake();

	// closing while ON waits: the next ON has its whole time again
	Chipset.inte = FALSE;
	Finger(TRUE); CHECK(!OnIsDown());
	KeyboardWork(FALSE); CHECK(OnIsDown());
	Chipset.inte = TRUE; KeyboardTurnEnd(); Finger(FALSE);
	Awake();
	Chipset.inte = FALSE;
	Finger(TRUE); Runs(200); CHECK(!OnIsDown());

	if (failures) printf("%d failures\n",failures); else printf("ON held until the calculator has read it: ok\n");
	return failures != 0;
}
