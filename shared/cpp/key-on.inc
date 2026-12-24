// Android: ON comes up when the ROM can see it. Included by the keyboard.c of the Emu28+, Emu42+ and Emu48+.
// ON interrupts the calculator, and the ROM's interrupt routine then reads the keys until they are up. An ON that
// came up before the first of these reads was never seen, and the press was lost: on a busy phone the
// calculator gets no time for longer than the key is held. So the release is only noted here, and the
// calculator's own thread does it at a read inside that wait, and not at the first reads, which only ask what the
// interrupt was. All limits are in the calculator's own time, but for a calculator that stands still or sleeps.
//
// The core says before the #include:
//   OnReadsLeast   so many reads of one interrupt routine with ON down, before ON may come up
//   OnTurn         only if the ROM waits in turns, returns and is interrupted by ON again: the reads in a whole turn.
//                  An ON that comes up between the last read of one turn and the first of the next is
//                  seen by neither, so it does not come up at the last reads of a turn. The core
//                  says it for one model, others are measured by the turns seen while ON is down.
//
// GPL-2.0-or-later.

#ifdef OnTurn
#define OnReadsLast(t)	((t) - (t) / 50)
#endif
#define OnWaitDeaf		250			// calculator time: ON is down and the ROM does not wait for it
#define OnWaitMost		12000		// calculator time: two turns
#define OnWaitStill		5000		// PC time, for a calculator that stands still
#define OnWaitAsleep	100			// PC time; ON has not waked it
static volatile BOOL bOnNoted = FALSE;		// ON is to come up
static volatile LONG lOnReads = 0;			// reads in this turn with ON down
#ifdef OnTurn
static volatile LONG lOnTurn = OnTurn;		// reads in a whole turn
#endif
static volatile BOOL bOnWaits;				// the ROM has begun to wait since the note
#ifndef OnTurn
static BOOL bOnBehind = FALSE;				// ON waits until it may go down
#endif
static DWORD dwOnTick, dwOnCycles, dwOnAsleep, dwOnMoved;
static DWORD dwOnLast;
static volatile BOOL bOnSeen = FALSE;		// ON came up at such a read: the ROM will see it

// ON has just been pressed, or let go otherwise than by a read of the ROM.
static __inline VOID KeyboardOnSet(BOOL bPress)
{
	bOnNoted = FALSE;
#ifdef OnTurn
	if (bPress) lOnTurn = OnTurn;			// measured anew in each press
#else
	if (bPress) lOnReads = 0;
	bOnBehind = FALSE;
#endif
	return;
}

#ifndef OnTurn
// May ON go down? Not while the ROM is still in the interrupt routine of the key before: the HP-28C never sees an
// ON that goes down there, however long it is held, and the HP-48 sees it only in the next routine. (The calculator
// can still enter a routine by itself, for a timer, in the microseconds between this question and the key.)
BOOL KeyboardOnMayGoDown(VOID)
{
	static DWORD dwTick, dwCycles;
	DWORD dwNow = GetTickCount(), dwRan = (DWORD) (Chipset.cycles & 0xFFFFFFFF);

	if (!bOnBehind) { bOnBehind = TRUE; dwTick = dwNow; dwCycles = dwRan; }
	// the other key can be held longer than that; at full speed calculator time alone is over at once
	if (   nState != SM_RUN || Chipset.inte || Chipset.Shutdn
		|| (dwNow - dwTick >= OnWaitDeaf && dwRan - dwCycles >= KeyCycles(OnWaitDeaf))
		|| dwNow - dwTick >= OnWaitStill)
		bOnBehind = FALSE;
	return !bOnBehind;
}
#endif

// ON is to come up. Then ask KeyboardOnUp().
VOID KeyboardOnNote(VOID)
{
	EnterCriticalSection(&csKeyLock);
	bOnWaits = bOnSeen = FALSE;
	dwOnTick = dwOnAsleep = dwOnMoved = GetTickCount();
	dwOnCycles = dwOnLast = (DWORD) (Chipset.cycles & 0xFFFFFFFF);
	bOnNoted = Chipset.IR15X != 0;
#ifndef OnTurn
	// the routine has read ON often enough while the finger was down; the HP-48G then sleeps until ON is up
	if (bOnNoted && lOnReads >= OnReadsLeast) { bOnNoted = FALSE; bOnSeen = TRUE; }
#endif
	LeaveCriticalSection(&csKeyLock);
	return;
}

// Is ON up, or is there nothing to wait for?
BOOL KeyboardOnUp(VOID)
{
	DWORD dwNow = GetTickCount(), dwCycles = (DWORD) (Chipset.cycles & 0xFFFFFFFF);
	BOOL  bOver;

	if (!bOnNoted) return TRUE;
	if (!Chipset.Shutdn || Chipset.bShutdnWake) dwOnAsleep = dwNow;
	if (dwCycles != dwOnLast) { dwOnLast = dwCycles; dwOnMoved = dwNow; }
	bOver = nState != SM_RUN
		 || dwNow - dwOnAsleep >= OnWaitAsleep
		 || dwNow - dwOnMoved >= OnWaitStill
		 || dwCycles - dwOnCycles >= KeyCycles(OnWaitMost)
#ifdef OnTurn
		 || lOnReads > 2 * OnTurn			// no turn at all: a program reads the keys itself
#endif
		 || (!bOnWaits && dwCycles - dwOnCycles >= KeyCycles(OnWaitDeaf));
	if (bOver) bOnNoted = FALSE;
	return bOver;
}

// The ROM returns from its interrupt routine.
VOID KeyboardTurnEnd(VOID)
{
#ifdef OnTurn
	if (lOnReads > OnReadsLeast && Chipset.IR15X != 0) lOnTurn = lOnReads;
#endif
	lOnReads = 0;
	return;
}

// The ROM reads the keyboard; called with csKeyLock held.
static __inline VOID KeyboardOnRead(VOID)
{
	if (Chipset.IR15X == 0 || Chipset.inte) return;
	++lOnReads;
	if (!bOnNoted || lOnReads < OnReadsLeast) return;
	bOnWaits = TRUE;
#ifdef OnTurn
	if (lOnReads > OnReadsLast(lOnTurn)) return;
#endif
	Chipset.IR15X = 0;
	bOnSeen = TRUE;
	bOnNoted = FALSE;
	return;
}
