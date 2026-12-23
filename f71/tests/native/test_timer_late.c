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

// The app was in the background and stood still for an hour. Then the timer runs at its right speed soon.
static void Standstill(void)
{
	LONGLONG from;
	long ticks;

	now = 5000000;
	ZeroMemory(&Chipset, sizeof(Chipset));
	bStarted = FALSE;
	StartTimers();
	while (now < 65000000) { now = due; TimeProc(id, 0, user, 0, 0); }
	now += 3600000000LL;
	TimeProc(id, 0, user, 0, 0);
	for (from = now; now < from + 180000000LL; ) { now = due; TimeProc(id, 0, user, 0, 0); }
	ticks = Ticks();
	for (from = now; now < from + 60000000LL; ) { now = due; TimeProc(id, 0, user, 0, 0); }
	ticks = Ticks() - ticks;
	if (labs(ticks - 60 * 512) > 2)
	{
		printf("FAIL: 3 minutes after a standstill of an hour: %ld ticks in a minute, not %d\n", ticks, 60 * 512);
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
	Standstill();
	if (failures == 0) printf("PASS: the timer makes up all delays\n");
	return failures != 0;
}
