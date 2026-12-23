// The clock of an HP-48GX while keys are typed (timer.c): the emulation is held up for some ms while the display
// is drawn, and then the calculator sets its timer anew. The time it was held up must not be lost.
//
// GPL-2.0-or-later.
#include <stdio.h>
#include "timer.c"

CHIPSET Chipset;
CRITICAL_SECTION csT1Lock, csT2Lock;
LARGE_INTEGER lFreq;
DWORD dwT2Cycles = 123;						// CPU cycles in 1/16384 s, as for the G series
BOOL bInterrupt;
HANDLE hEventShutdn;
static LONGLONG now;						// in 0.1 us
static LPTIMECALLBACK pT2Event;				// the timer event that waits

BOOL QueryPerformanceCounter(PLARGE_INTEGER p)	{ p->QuadPart = now; return TRUE; }
MMRESULT timeSetEvent(UINT d, UINT r, LPTIMECALLBACK f, DWORD_PTR u, UINT e)	{ if (u == 2) pT2Event = f; return (MMRESULT) u; }
MMRESULT timeKillEvent(UINT id)			{ return 0; }
MMRESULT timeBeginPeriod(UINT p)		{ return 0; }
MMRESULT timeEndPeriod(UINT p)			{ return 0; }
MMRESULT timeGetDevCaps(LPTIMECAPS p, UINT n)	{ p->wPeriodMin = 1; p->wPeriodMax = 1000000; return 0; }
VOID EnterCriticalSection(CRITICAL_SECTION *p)	{}
VOID LeaveCriticalSection(CRITICAL_SECTION *p)	{}
BOOL SetEvent(HANDLE h)					{ return TRUE; }
VOID IOBit(DWORD d, BYTE b, BOOL s)		{}

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)
#define MS(ms)		((ms) * 10000LL)
#define TICKS(t)	((long) ((t) * T2_FREQ / 10000000))

// The calculator works for so many cycles, at its own speed.
static void Work(DWORD cycles)			{ Chipset.cycles += cycles; now += cycles * 10000000LL / (123 * 16384); }

// The calculator's clock is the time of its next event less the timer. It sets another event: reads the timer,
// works out the new value and sets it.
static long long event;
static void NextEvent(DWORD dwTicks)
{
	DWORD dwRead = ReadT2();

	Work(500);
	SetT2(dwTicks);
	event += (long long) dwTicks - (LONG) dwRead;
}
static long Clock(void)					{ return (long) (event - (LONG) ReadT2()); }

// 100 keys, each with a pause of `held` ms before the calculator sets its timer; returns how late the clock is then.
static long Keys(int held, DWORD after)
{
	LONGLONG start;
	int i;

	StopTimers();
	now += MS(1000);
	Chipset.t2 = 29491200;
	event = 29491200;
	StartTimers();
	start = now;
	for (i = 0; i < 100; i++)
	{
		Chipset.Shutdn = TRUE;
		now += MS(400);
		Chipset.Shutdn = FALSE;
		Work(2000);
		ReadT2();
		now += MS(held);
		Work(after);
		NextEvent(i & 1 ? 29491200 : 4915200);
		CHECK(Chipset.t2 - ReadT2() <= 2);	// the calculator finds what it has set, not a jump
		Work(3000);
		NextEvent(29491200);				// and a second time, before it has caught up
	}
	Chipset.Shutdn = TRUE;
	now += MS(1000);
	return TICKS(now - start) - Clock();
}

int main(void)
{
	static const int held[] = { 0, 1, 5, 10, 15, 20, 30 };
	int i, j;

	lFreq.QuadPart = 10000000;
	Chipset.IORam[TIMER2_CTRL] = RUN;

	// Each time the timer is set takes a tick at most, and the 500 cycles in between; nothing else.
	for (i = 0; i < 7; i++) for (j = 0; j < 3; j++)
	{
		long late = Keys(held[i],j * 1500), none = Keys(0,j * 1500);

		if (late - none > 200) printf("held up for %d ms at each of 100 keys: %ld ms late\n",held[i],(late - none) * 1000 / T2_FREQ);
		CHECK(late - none <= 200);			// 0.25 ms a key
		CHECK(late >= 0);					// never fast
	}

	// An event of the timer while the calculator is late: no time is lost there either.
	{
		LONGLONG start;
		DWORD dwBefore;

		StopTimers();
		Chipset.Shutdn = FALSE;
		Chipset.t2 = 200;					// 24 ms
		StartTimers();
		start = now;
		ReadT2();
		now += MS(20);
		dwBefore = ReadT2();
		CHECK(dwBefore > 100);				// late
		pT2Event(2,0,2,0,0);
		Chipset.Shutdn = TRUE;
		CHECK(TICKS(now - start) - (200 - (LONG) ReadT2()) <= 2);
	}

	// A timer started after a stop does not take over what was late before.
	Chipset.Shutdn = FALSE;
	ReadT2();
	now += MS(20);
	ReadT2();
	StopTimers();
	Chipset.t2 = 1000;
	StartTimers();
	CHECK(ReadT2() == 1000);

	if (failures == 0) printf("PASS: the clock loses no time when the emulation is held up before the timer is set\n");
	return failures != 0;
}
