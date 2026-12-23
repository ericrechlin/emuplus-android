// The clock of an HP-71B on a busy phone (timer.c): the timer's calls come late now and then. It makes up the
// missing ticks, also when its counter starts over in between, and none may be lost or added.
//
// GPL-2.0-or-later.
#include <stdio.h>
#include "timer.c"

CHIPSET Chipset;
CRITICAL_SECTION csTLock;
HANDLE hEventShutdn;
static LONGLONG now;						// in us
static LONGLONG due;						// the time of the timer event that waits
static DWORD_PTR user;
static UINT id;

DWORD timeGetTime(VOID)					{ return (DWORD) (now / 1000); }
MMRESULT timeSetEvent(UINT d, UINT r, LPTIMECALLBACK f, DWORD_PTR u, UINT e)	{ due = now + d * 1000LL; user = u; return ++id; }
MMRESULT timeBeginPeriod(UINT p)		{ return 0; }
MMRESULT timeGetDevCaps(LPTIMECAPS p, UINT n)	{ p->wPeriodMin = 1; p->wPeriodMax = 1000000; return 0; }
VOID EnterCriticalSection(CRITICAL_SECTION *p)	{}
VOID LeaveCriticalSection(CRITICAL_SECTION *p)	{}
HANDLE WINAPI CreateEvent(LPVOID a, BOOL m, BOOL i, LPCTSTR n)	{ return (HANDLE) 1; }
BOOL SetEvent(HANDLE h)					{ return TRUE; }
VOID ChangeBit(BYTE *d, BYTE b, BOOL s)	{ if (s) *d |= b; else *d &= ~b; }

static int failures;

// The ticks the calculator has seen: its timer counts down from 0, in 6 nibbles.
static long Ticks(void)
{
	DWORD v = 0;
	int i;

	for (i = 5; i >= 0; --i) v = (v << 4) | Chipset.dd[SLAVE2].IORam[(TIMER2 & 0xFF) + i];
	return (long) (-v & 0xFFFFFF);
}

// 20 minutes in which the timer is held up by `held` ms every `every` ms, then one minute without
static void Run(LONGLONG start, long held, long every)
{
	LONGLONG next, end;
	long ms, ticks, ahead = 0;

	now = start * 1000;
	ZeroMemory(&Chipset, sizeof(Chipset));
	bStarted = FALSE;
	StartTimers();
	next = now + every * 1000LL;
	end = now + 1200000000LL;
	while (now < end + 60000000LL)
	{
		if (now < due) now = due;
		if (held && now >= next && now < end) { now += held * 1000LL; next += every * 1000LL; }
		TimeProc(id, 0, user, 0, 0);
		ticks = Ticks() - (long) ((now / 1000 - start) * 512 / 1000);
		if (ticks > ahead) ahead = ticks;
	}
	ms = (long) (now / 1000 - start);
	ticks = Ticks();
	if (labs(ticks - ms * 512 / 1000) > 1 || ahead > 1)
	{
		printf("FAIL: held up for %ld ms every %ld ms: %ld ms late after 21 minutes, at most %ld ticks ahead\n",
			   held, every, ms - ticks * 1000 / 512, ahead);
		failures++;
	}
}

// One hour stood still, with the calculator asleep. The clock is right soon after, and a timer of another chip that
// ran out meanwhile wakes the CPU: after `other` ticks, once for each time it goes below zero.
static void Standstill(long hold, DWORD other, int wakes)
{
	LONGLONG start;
	long ticks, right, calls = 0;
	int woken = 0, awake = 0;

	now = 5000000;
	ZeroMemory(&Chipset, sizeof(Chipset));
	Chipset.Shutdn = TRUE;
	Nunpack(Chipset.dd[MASTER].IORam + (TIMER1 & 0xFF), other, 6);
	Nunpack(Chipset.dd[SLAVE2].IORam + (TIMER2 & 0xFF), 0x7FFFFF, 6);	// far from its own end
	bStarted = FALSE;
	StartTimers();
	start = now;
	while (now < start + 10000000) { now = due; TimeProc(id, 0, user, 0, 0); if (Chipset.bShutdnWake) { ++woken; Chipset.bShutdnWake = FALSE; } }
	now += hold * 1000000LL;
	for (; calls < 3000; ++calls)
	{
		if (Chipset.bShutdnWake)
		{
			Chipset.bShutdnWake = FALSE;			// the CPU wakes, works for some ticks and sleeps again
			Chipset.Shutdn = FALSE;
			++woken;
			awake = 5;
		}
		else if (awake && --awake == 0) Chipset.Shutdn = TRUE;
		if (now < due) now = due;
		TimeProc(id, 0, user, 0, 0);
	}
	ticks = (long) (0x7FFFFF - Npack(Chipset.dd[SLAVE2].IORam + (TIMER2 & 0xFF), 6)) & 0xFFFFFF;
	right = (long) ((now - start) / 1000 * 512 / 1000);
	if (labs(ticks - right) > 1 || woken != wakes)
	{
		printf("FAIL: asleep, stood still for %ld s, a timer at %06lx: %ld ticks, not %ld; woken %d times, not %d\n",
			   hold, (unsigned long) other, ticks, right, woken, wakes);
		failures++;
	}
}

// Awake for an hour's standstill: one tick a call as before, never a jump, and the rest when it sleeps.
static void AwakeThenAsleep(void)
{
	long before, i;

	now = 5000000;
	ZeroMemory(&Chipset, sizeof(Chipset));
	Nunpack(Chipset.dd[SLAVE2].IORam + (TIMER2 & 0xFF), 0x7FFFFF, 6);
	Nunpack(Chipset.dd[MASTER].IORam + (TIMER1 & 0xFF), 0x7FFFFF, 6);
	Nunpack(Chipset.dd[SLAVE1].IORam + (TIMER1 & 0xFF), 0x7FFFFF, 6);
	bStarted = FALSE;
	StartTimers();
	for (i = 0; i < 100; ++i) { now = due; TimeProc(id, 0, user, 0, 0); }
	now += 3600000000LL;
	for (i = 0; i < 1000; ++i)
	{
		before = Npack(Chipset.dd[SLAVE2].IORam + (TIMER2 & 0xFF), 6);
		if (now < due) now = due;
		TimeProc(id, 0, user, 0, 0);
		if (before - (long) Npack(Chipset.dd[SLAVE2].IORam + (TIMER2 & 0xFF), 6) != 1)
		{
			printf("FAIL: awake, a call took more than one tick\n");
			failures++;
			break;
		}
	}
	Chipset.Shutdn = TRUE;
	now = due;
	TimeProc(id, 0, user, 0, 0);
	i = 0x7FFFFF - (long) Npack(Chipset.dd[SLAVE2].IORam + (TIMER2 & 0xFF), 6);
	if (labs(i - (long) ((now - 5000000) / 1000 * 512 / 1000)) > 1)
	{
		printf("FAIL: the first call asleep did not make up the rest: %ld ticks\n", i);
		failures++;
	}
}

int main(void)
{
	LONGLONG start[] = { 5000, 0x100000000LL - 60000 };	// the second: timeGetTime() starts over during the test
	int i;

	for (i = 0; i < 2; ++i)
	{
		Run(start[i], 0, 0);
		Run(start[i], 5, 50);
		Run(start[i], 40, 700);
		Run(start[i], 900, 9000);
		Run(start[i], 30000, 127000);		// longer than the way to the next start of the counter
	}
	Standstill(3600, 0x7FFFFF, 1);		// the third chip's timer starts at 0 and goes below it at once
	Standstill(3600, 6000, 2);			// this one runs out during the standstill
	Standstill(3600, 0x800000 + 6000, 1);	// this one leaves the negative half during it: no wake-up
	Standstill(5 * 3600, 6000, 3);		// so long that the clock's own timer goes below zero too, after 4.5 hours
	AwakeThenAsleep();
	if (failures == 0) printf("PASS: the timer makes up all delays\n");
	return failures != 0;
}
