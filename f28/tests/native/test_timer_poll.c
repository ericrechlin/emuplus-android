// A new HP-28C waits until it has read one value of a timer byte (timer.c): a phone that stops the emulation
// for 50 ms in step with that value must not hide it.
//
// GPL-2.0-or-later.
#include <stdio.h>
#include "timer.c"

CHIPSET Chipset;
CRITICAL_SECTION csTLock;
LARGE_INTEGER lFreq;
DWORD dwSaturnCycles = 39;					// 640 kHz
BOOL bInterrupt;
HANDLE hEventShutdn;
static LONGLONG now;						// us

BOOL QueryPerformanceCounter(PLARGE_INTEGER p)	{ p->QuadPart = now; return TRUE; }
MMRESULT timeSetEvent(UINT d, UINT r, LPTIMECALLBACK f, DWORD_PTR u, UINT e)	{ return 1; }
MMRESULT timeKillEvent(UINT id)			{ return 0; }
MMRESULT timeBeginPeriod(UINT p)		{ return 0; }
MMRESULT timeEndPeriod(UINT p)			{ return 0; }
MMRESULT timeGetDevCaps(LPTIMECAPS p, UINT n)	{ p->wPeriodMin = 1; p->wPeriodMax = 1000000; return 0; }
VOID EnterCriticalSection(CRITICAL_SECTION *p)	{}
VOID LeaveCriticalSection(CRITICAL_SECTION *p)	{}
BOOL SetEvent(HANDLE h)					{ return TRUE; }

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static DWORD real(DWORD start)			{ return start - (DWORD) (now * T_FREQ / 1000000); }

// The loop at 01F24: true if it reads the byte `want` twice in a row within `ms`. pause: how long the phone stops
// the emulation each time that value comes. The processor then runs faster until it has made up the time.
static BOOL Finds(BYTE want, DWORD start, int pause, int ms)
{
	LONGLONG end, behind = 0;
	BOOL bBefore = FALSE, bPaused = FALSE;

	now += 20000;							// the search before ended at a value that may still be there
	Chipset.cycles += 12800;
	end = now + ms * 1000LL;
	while (now < end)
	{
		BYTE v = (BYTE) (ReadT(MASTER) >> 4), r = (BYTE) (real(start) >> 4);

		if (v == want && bBefore) return TRUE;
		bBefore = v == want;
		Chipset.cycles += 36;
		if (behind > 0) { now += 5; behind -= 51; }
		else now += 56;						// 36 cycles at 640 kHz
		if ((BYTE) (r - want) == 2 && !bPaused) { now += pause * 1000; behind += pause * 1000; bPaused = TRUE; }
		if ((BYTE) (r - want) == 128) bPaused = FALSE;
	}
	return FALSE;
}

// The calculator reads the timer and falls asleep, a key wakes it, and it reads the timer `cycles` later. SHUTDN reads
// the timer itself just before; a key wakes the processor without a read, as engine.c does it.
static void Sleep28(enum CHIP eChip, int ms, int cycles)
{
	now += 200000;
	Chipset.cycles += 128000;
	ReadT(eChip);
	Chipset.cycles += 5;
	Chipset.Shutdn = TRUE;
	now += ms * 1000LL;
#ifndef NOT_TOLD							// (to see that the checks below find it)
	TimerSlept();
#endif
	Chipset.Shutdn = FALSE;
	Chipset.cycles += cycles;
	now += cycles * 1000 / 640;
}

static void TestSleep(enum CHIP eChip)
{
	static const int asleep[] = { 40, 100, 5000, 60000 }, after[] = { 0, 20, 60, 120, 180, 240, 400 };
	const DWORD start = 0x00100000;			// 128 s
	int i, j, k;

	for (i = 0; i < 4; i++) for (j = 0; j < 7; j++)
	{
		StopTimers(MASTER);
		now = 0;
		Chipset.tM = Chipset.tS = start;
		StartTimers(MASTER);
		StartTimers(SLAVE);
		Sleep28(eChip,asleep[i],after[j]);
		for (k = 0; k < 20; k++)			// the first read is right, and so are the next ones
		{
			CHECK(ReadT(eChip) - real(start) <= 1);
			Chipset.cycles += 40;
			now += 62;
		}
	}

	// A sleep of less than 32 ms is made up slowly, as ever. A pause of the phone right after it ends that.
	Sleep28(eChip,20,20);
	CHECK(ReadT(eChip) - real(start) <= 0x100);
	now += 20000;
	Chipset.cycles += 36;
	CHECK(ReadT(eChip) - real(start) <= 1);
}

int main(void)
{
	const DWORD start = 0xFFFFFF80;
	int want;

	lFreq.QuadPart = 1000000;
	Chipset.IORamM[DSPTEST] = IAM;
	Chipset.IORamM[TIMERCTL] = RUN;
	Chipset.tM = start;
	StartTimers(MASTER);

	for (want = 0; want < 256; want += 5)
	{
		CHECK(Finds((BYTE) want,start,0,1100));		// a phone that never stops
		CHECK(Finds((BYTE) want,start,50,1100));	// 215 rounds of 215 went by on a phone that does
		CHECK(Finds((BYTE) want,start,300,1700));
	}

	// The timer is not late for good: right at the next read that is not part of such a loop,
	Finds(0x40,start,50,1100);
	now += 200000;
	Chipset.cycles += 128000;
	CHECK(ReadT(MASTER) - real(start) <= 1);
	// also while the calculator sleeps,
	now += 5000000;
	Chipset.Shutdn = TRUE;
	CHECK(ReadT(MASTER) == real(start));
	Chipset.Shutdn = FALSE;
	// and when it is stopped, for a file.
	Chipset.cycles += 36;
	now += 3000000;
	StopTimers(MASTER);
	CHECK(Chipset.tM == real(start));

	// The time asleep counts at once when a key has woken the calculator, and a pause still hides nothing then.
	Chipset.IORamS[TIMERCTL] = RUN;
	TestSleep(MASTER);
	TestSleep(SLAVE);
	Sleep28(MASTER,5000,20);
	CHECK(Finds(0x40,0x00100000,50,1100));

	if (failures == 0) printf("PASS: a pause of the phone does not hide a timer value, and a sleep is not taken for one\n");
	return failures != 0;
}
