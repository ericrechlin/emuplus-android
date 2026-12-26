/*
 *   timer.c
 *
 *   This file is part of Emu71
 *
 *   Copyright (C) 2010 Christoph Gießelink
 *
 */
#include "pch.h"
#include "Emu71.h"
#include "ops.h"
#include "io.h"								// I/O definitions

// HP71B memory address for clock
#define NXTIRQ		0x2F70D					// clock (12 nibbles)

static TIMECAPS tc;							// timer information

// event for shut down timer, created once and never closed: when StopTimers()
// stops waiting before a late TimeProc() call, that call still signals it
static HANDLE hEvent = NULL;

static BOOL bAccurateTimer = FALSE;			// flag if accurate timer is used

static volatile BOOL bStarted = FALSE;
static volatile DWORD dwTimerRun = 0;		// current timer run, TimeProc() gets it as dwUser

#ifdef EMUPLUS_PORT_ANDROID
static DWORD wCnt = 0;						// a phone that stood still has many ticks to make up
#else
static WORD  wCnt = 0;						// cycle counter for timing
#endif
static BOOL  bRanOut = FALSE;				// a timer ran out while the cpu was awake
#ifdef EMUPLUS_PORT_WEB_COOP
#include "emu-web-timer.h"
#endif
#ifdef EMUPLUS_PORT_WEB

#endif
static DWORD dwRefTime = 0;					// timestamp of 0 reference
#ifdef EMUPLUS_PORT_ANDROID
// When the timer comes late, on a busy phone for example, it makes up the missing ticks afterwards. A new
// reference time at each overflow of the counter, every 128 s, gave up what was still missing, and the
// clock went late. So the reference time moves on by just the time of the ticks taken from the counter.
#define SPAN_CNT	64000					// these ticks
#define SPAN_MS		125000					// are exactly this time in ms

// Awake, the missing ticks come one at a time, at twice the speed: the ROM counts single changes of the timer
// when it waits for a key to settle. While the CPU sleeps nobody reads the timers, so all missing ticks are
// taken at once here, except the last, which TimeProc() takes as always. The timers stop at the tick that may
// wake the CPU, so none is passed over; what is missing after it comes with the next calls.
static VOID CatchUp(VOID)
{
	LONGLONG llMiss;
	DWORD    dwTime,dwVal,dwMost;
	UINT     i;

	if (wCnt == 0 || !Chipset.Shutdn) return;

	dwTime = timeGetTime() - dwRefTime;
	if (dwTime > 0xFFFF0000) return;		// a call before the reference time, nothing is missing

	llMiss = (LONGLONG) dwTime * 512 / 1000 - wCnt - 1;
	if (llMiss <= 0) return;

	EnterCriticalSection(&csTLock);
	{
		for (i = 0; i < ARRAYSIZEOF(Chipset.dd); ++i)
		{
			dwVal = Npack(Chipset.dd[i].IORam + (TIMER1 & 0xFF),6);
			// the next tick after these goes below zero, or out of the negative half
			dwMost = (dwVal & 0x800000) ? dwVal - 0x800000 : dwVal;
			if (llMiss > dwMost) llMiss = dwMost;
		}
		for (i = 0; i < ARRAYSIZEOF(Chipset.dd); ++i)
		{
			dwVal = Npack(Chipset.dd[i].IORam + (TIMER1 & 0xFF),6);
			Nunpack(Chipset.dd[i].IORam + (TIMER1 & 0xFF),dwVal - (DWORD) llMiss,6);
		}
	}
	LeaveCriticalSection(&csTLock);
	wCnt += (DWORD) llMiss;
	return;
}
#endif

BOOL bClockLost = FALSE;					// a new calculator: its cold start clears the date

VOID SetHPTime(VOID)						// set date and time
{
	SYSTEMTIME ts;
	LONGLONG   ticks;
	DWORD      dw;
	WORD       i;

	_ASSERT(sizeof(LONGLONG) == 8);			// check size of datatype

	GetLocalTime(&ts);						// local time, _ftime() cause memory/resource leaks

	// calculate days until 01.01.0000 (Erlang BIF localtime/0)
	dw = (DWORD) ts.wMonth;
	if (dw > 2)
		dw -= 3L;
	else
	{
		dw += 9L;
		--ts.wYear;
	}
	dw = (DWORD) ts.wDay + (153L * dw + 2L) / 5L;
	dw += (146097L * (((DWORD) ts.wYear) / 100L)) / 4L;
	dw +=   (1461L * (((DWORD) ts.wYear) % 100L)) / 4L;
	dw += (-719469L + 719528L);				// days from year 0

	ticks = (ULONGLONG) dw;					// convert to 64 bit

	// convert into seconds and add time
	ticks = ticks * 24L + (ULONGLONG) ts.wHour;
	ticks = ticks * 60L + (ULONGLONG) ts.wMinute;
	ticks = ticks * 60L + (ULONGLONG) ts.wSecond;

	// create timerticks = (s + ms) * 512
	ticks = (ticks << 9) | (((LONGLONG) ts.wMilliseconds << 6) / 125);

	// add actual timer value
	ticks += (LONG) Npack(&Chipset.dd[SLAVE2].IORam[TIMER2 & 0xFF],6);

	if (Chipset.type == 'T')				// Titan, HP71B
	{
		LPBYTE pbyNxtIrq = IRAM(NXTIRQ);	// HP address for clock (=NEXTIRQ) in RAM

		for (i = 0; i < 12; ++i)			// write date and time
		{
			*pbyNxtIrq++ = (BYTE) ticks & 0xf;
			ticks >>= 4;
		}
	}
	return;
}

// a timer that ran out while the cpu was awake and still asks for service: its wake up
// has been used up without a sleep to end; the caller holds csTLock
BOOL TimerRanOut(VOID)
{
	BOOL bService = FALSE;
	UINT i;

	for (i = 0; bRanOut && i < ARRAYSIZEOF(Chipset.dd); ++i)
	{
		bService |= (Chipset.dd[i].IORam[(TIMER1 + 5) & 0xFF] & 0x8) != 0
				 && (Chipset.dd[i].IORam[DD1CTL & 0xFF] & WKE) != 0;
	}
	bRanOut = FALSE;
	return bService;
}

static void CALLBACK TimeProc(UINT uEventId, UINT uMsg, DWORD_PTR dwUser, DWORD_PTR dw1, DWORD_PTR dw2)
{
	UINT  i,uNib,uDelay;
	DWORD dwTime,dwAddr;
	BOOL  bSReq,bWke;

	struct
	{
		DWORD dwTimerVal;					// timer value after update
		BYTE  byDecr;						// borrow for subtraction
		BYTE  byMsb;						// state of timer MSB before decr.
	}
	sState[ARRAYSIZEOF(Chipset.dd)];

	// finish timer; a call left over from an earlier run also ends there
	if (bStarted == FALSE || (DWORD) dwUser != dwTimerRun)
	{
		if ((DWORD) dwUser == dwTimerRun)	// this run's last call
		{
			_ASSERT(hEvent != NULL);
			SetEvent(hEvent);				// signal that TimeProc() will finish
		}
		return;
	}

	if (uEventId == 0) return;				// illegal EventId

#ifdef EMUPLUS_PORT_WEB_COOP
	if (!Chipset.Shutdn || !WebTimerStep(TRUE,&bSReq,&bWke))
		goto reschedule;
#else
#ifdef EMUPLUS_PORT_ANDROID
	CatchUp();								// all missing ticks but the last, when the CPU sleeps
#endif
	bSReq = FALSE;							// no service request

	// initialize decrement register belonging to the 1LF3 chips
	for (i = 0; i < ARRAYSIZEOF(Chipset.dd); ++i)
	{
		_ASSERT(i < ARRAYSIZEOF(sState));

		sState[i].dwTimerVal = 0;			// packed timer value
		sState[i].byDecr = 1;				// decrement with borrow

		// timer MSB state before decrement
		sState[i].byMsb = Chipset.dd[i].IORam[(DCONTR - 1) & 0xFF] >> 3;
	}

	// lower 8 bit of all timers must point to the same address
	_ASSERT((TIMER1 & 0xFF) == (TIMER2 & 0xFF));
	_ASSERT((TIMER1 & 0xFF) == (TIMER3 & 0xFF));

	// SetHPTime must see all six nibbles on the same side of a borrow.
	EnterCriticalSection(&csTLock);
	for (uNib = 0, dwAddr = (TIMER1 & 0xFF); dwAddr < (DCONTR & 0xFF); ++dwAddr, uNib += 4)
	{
		// update all timer internally independent if they are mapped or not
		for (i = 0; i < ARRAYSIZEOF(Chipset.dd); ++i)
		{
			_ASSERT(i < ARRAYSIZEOF(sState));
			Chipset.dd[i].IORam[dwAddr] -= sState[i].byDecr;

			// no underflow
			if ((Chipset.dd[i].IORam[dwAddr]) <= 0x0F)
			{
				sState[i].byDecr = 0;	// clear borrow
			}
			else
			{
				// adjust timer nibble
				Chipset.dd[i].IORam[dwAddr] &= 0x0F;
			}

			// packed timer value
			sState[i].dwTimerVal |= (Chipset.dd[i].IORam[dwAddr] << uNib);
		}
	}
	LeaveCriticalSection(&csTLock);

	// check wakeup condition of each 1LF3 chip
	for (bWke = FALSE, i = 0; i < ARRAYSIZEOF(Chipset.dd); ++i)
	{
		// one timer needs service
		bSReq |= (   (sState[i].dwTimerVal & 0x800000) != 0
				  && (Chipset.dd[i].IORam[DD1CTL & 0xFF] & WKE) != 0
				 );

		// WKE = rising edge of MSB timer + rising edge of bit3 in display-timer control nibble
		if (   (sState[i].dwTimerVal & 0x800000) != 0
			&& (sState[i].byMsb == 0 || Chipset.dd[i].bWkeEn)
		   )
		{
			Chipset.dd[i].bWkeEn = FALSE;	// wait for new rising edge of bit3 in display-timer control
			bWke = TRUE;					// wakeup condition
		}
	}

#endif
#ifdef EMUPLUS_PORT_WEB

#endif
	EnterCriticalSection(&csTLock);			// not between the parts of a SHUTDN
	{
		ChangeBit(&Chipset.SREQ,0x01,bSReq); // update service request of timer

		// cpu sleeping and T -> Wake Up
		if (Chipset.Shutdn && bWke)
		{
			Chipset.bShutdnWake = TRUE;		// wake up from SHUTDN mode
			SetEvent(hEventShutdn);			// wake up emulation thread
		}
		else if (bWke) bRanOut = TRUE;		// the next SHUTDN must not sleep over it
	}
	LeaveCriticalSection(&csTLock);

	// calculate the delay for the next loop (timer frequency is 512Hz)
#ifdef EMUPLUS_PORT_WEB_COOP
reschedule:
	uDelay = 4;							// elapsed ticks are applied in a batch
#else
	dwTime = timeGetTime();					// the actual time stamp
	if (wCnt++ == 0)						// new reference time
	{
		dwRefTime = dwTime;					// the reference time
		uDelay = 1;							// 1 ms
	}
	else
	{
#ifdef EMUPLUS_PORT_ANDROID
		while (wCnt > SPAN_CNT)
		{
			wCnt -= SPAN_CNT;
			dwRefTime += SPAN_MS;
		}
#endif
		uDelay = (wCnt * 1000) / 512;		// nominal time for next trigger since dwCnt = 0
		dwTime -= dwRefTime;				// elapsed time since dwCnt = 0
		if (uDelay > dwTime)				// nominal time > elapsed time
		{
			uDelay -= dwTime;				// calculate remain time
		}
		else
		{
			uDelay = 1;						// 1 ms minimum delay
		}
	}
#endif
	VERIFY(timeSetEvent(uDelay,0,(LPTIMECALLBACK)&TimeProc,dwUser,TIME_ONESHOT));
	return;
	UNREFERENCED_PARAMETER(uMsg);
	UNREFERENCED_PARAMETER(dw1);
	UNREFERENCED_PARAMETER(dw2);
}

VOID StartTimers(VOID)
{
	if (bStarted)							// timer running
		return;								// -> quit

	if (hEvent == NULL)						// creating auto event for timer shut down
	{
		VERIFY(hEvent = CreateEvent(NULL,FALSE,FALSE,NULL));
	}

#ifdef EMUPLUS_PORT_WEB_COOP
	WebTimerStart();
#endif
	wCnt = 0;								// create new reference time
	++dwTimerRun;							// new run, before the timer is flagged running
	bStarted = TRUE;						// flag timer running
	timeGetDevCaps(&tc,sizeof(tc));			// get timer resolution

	// set timer resolution to greatest possible one
	bAccurateTimer = (timeBeginPeriod(tc.wPeriodMin) == TIMERR_NOERROR);

	// time for a periodic calling is too short, so CPU thread my not get enough
	// time to read a value between two timer update calls

	// set timer immediately
	VERIFY(timeSetEvent(1,0,(LPTIMECALLBACK)&TimeProc,dwTimerRun,TIME_ONESHOT));
	return;
}

VOID StopTimers(VOID)
{
	if (!bStarted)							// timer stopped
		return;								// -> quit

	ResetEvent(hEvent);
	bStarted = FALSE;						// quit timer function at next call

	WaitForSingleObject(hEvent,100);		// wait for timer function finished

	if (bAccurateTimer)						// "Accurate timer" running
	{
		timeEndPeriod(tc.wPeriodMin);		// finish service
	}
	// hEvent stays open: the wait above may end before TimeProc()'s last call
	return;
}
