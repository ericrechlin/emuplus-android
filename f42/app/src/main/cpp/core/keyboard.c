/*
 *   keyboard.c
 *
 *   This file is part of Emu42
 *
 *   Copyright (C) 2004 Christoph Gieﬂelink
 *
 */
#include "pch.h"
#include "Emu42.h"
#include "io.h"								// I/O definitions

#if defined(EMUPLUS_PORT_WEB) || defined(EMUPLUS_PORT_ANDROID)
#define EMUPLUS_KEY_RULE					// a key stays until the calculator has taken it
#endif
#ifdef EMUPLUS_PORT_ANDROID
static BOOL  bStepping = FALSE;				// key-queue.inc: no waits here
static BOOL  bKeyAgain = FALSE;				// and one key at a time
static DWORD dwKeyTime = 0;					// when the key was typed
#endif

DWORD dwKeyMinDelay = 50;					// minimum time for key hold

// Plus: one key at a time applies to the PC keyboard, where keys
// typed fast roll over. A key held on the faceplate, by a finger on a touch
// screen or a right-click, is held on purpose: it stays down while other
// keys are typed or held, until it is let go. RunKey sets bKeyboardPc while
// it sends the PC keyboard's keys.
BOOL bKeyboardPc = FALSE;					// the key comes from the PC keyboard
static WORD wFaceHeld[ARRAYSIZEOF(Chipset.Keyboard_Row)];	// keys held on the faceplate

// Plus: one key at a time. Typed fast on a PC keyboard, keys are
// held down together ("123": 1, 2 and 3 all down before 1 comes up), and the
// calculators lose one of three keys held at once (the 20S keeps 12, the 28S
// 13), as a real one would. A key going down while another is held releases
// that one first, so each reaches the calculator on its own; its own release
// later is then ignored. The ON key is apart: ON+C and the like are held on
// purpose.

// Plus: with Authentic Calculator Speed the calculator is slow, and a
// key held a fixed time can come and go between two reads of its keyboard:
// letters were lost, and a key typed twice ran together into one. So a key
// that changes is held, after the usual minimum, until the emulated
// calculator has read the keyboard row of that key (A=IN or C=IN with the
// row selected), as a real one does when it takes a key or sees it let go.
// A wait ends after at most KeyWaitPress ms for a key going down, KeyWaitRelease
// ms for one going up, and is not made while the calculator sleeps (SHUTDN)
// for a key going up, as nothing reads then.
#define KeyWaitPress	500
#ifdef EMUPLUS_PORT_WEB
// The browser build: the key is held until the ROM has read it, not for a time
// fixed beforehand, and a key going up, which the ROM often never looks at, is
// kept 150 ms at most (measured on the HP 17BII: 60 ms loses keys, 100 ms
// sometimes, 150 ms did not in 24 runs of fast typing).
#define KeyWaitRelease	150
// Not shorter than the plain hold: right after the ON key (ATTN) the ROM reads a key's row and
// throws what it read away, and a key let go 24 ms after that read was lost (ATTN, then MEM
// on the HP-71B).
#define KeyHoldMin		dwKeyMinDelay
#else
#define KeyWaitRelease	250
#define KeyHoldMin		dwKeyMinDelay
#endif
#define KeyReadSettle	24			// the key stays so long after the first read, for the ROM's debounce
#ifdef EMUPLUS_KEY_RULE
// On a slow computer the calculator gets little time in those 24 ms, and a key was lost. These ROMs
// scan the whole keyboard several times in a row and take a change only when all those scans agree:
// 7 times on the HP 17BII, 27S and 42S, which then read all rows at once, 13 on the 22S and 32SII,
// 18 on the 10B. So a key that was read stays as it is until such a run is over.
#define KeyScansLeast	7
#define KeyScansMost	18
// A program can read the keyboard itself, say once in a frame of a game, and makes no such scans: it gets
// the key as it always did, KeyReadSettle ms after its first read. It runs in RAM or on a card, or
// calls a short routine of the ROM for the read, and the ROM's own scan does neither.
#define KeyScanMs		500			// calculator time; the ROM waits for a timer between two scans, and a slow computer is late with it
#define KeyWaitScans	500			// PC time, for a calculator that stands still
#define KeyCycles(ms)	((ms) * 16 * (DWORD) T2CYCLES)	// CPU cycles in so many ms (2% less)
#endif
#define KeyDeafMs		2000		// after a wait ran out, the ROM is not looking: do not wait for this long
static HANDLE hKeyRead = NULL;				// a read of the watched row
static volatile LONG lWatchRows = 0;		// the rows watched, one bit each; 0: none
static volatile DWORD dwReadTick = 0;		// when the watched row was first read
#ifdef EMUPLUS_KEY_RULE
static volatile LONG lScans = 0;			// scans of the watched row since then
static volatile BOOL bScansDone = FALSE;	// a whole run of them is over
static volatile BOOL bProgram = FALSE;		// it was read by a program, not by the ROM
static volatile DWORD dwReadCycles = 0;		// calculator time of the first read
static BOOL bPressProgram = FALSE;			// the last press was read by a program
static UINT uWatchIn = 0;					// the key watched, with lWatchRows
static LONG lUnseenRow = 0;					// the key let go last, if the calculator is awake and has not read its row
static UINT uUnseenIn = 0;
static LONG lLastRows = 0;					// the rows of the read before: some ROMs read the last row twice in a scan
#endif
static volatile BOOL bReadSeen = FALSE;		// it has been read since the key changed
static BOOL bDeaf = FALSE;					// a wait ran out: no waiting until dwDeafUntil (tested only while set,
static DWORD dwDeafUntil = 0;				// as a tick of 2^31 or more, 24.8 days after a boot, is negative as an int)

// A key has just changed: watch its row. Call before ScanKeyboard() lets the calculator see it.
static VOID KeyboardWatch(UINT out, UINT in)
{
	if (!hKeyRead) hKeyRead = CreateEvent(NULL,TRUE,FALSE,NULL);
	EnterCriticalSection(&csKeyLock);
	{
		if (hKeyRead && in != 0x8000 && out < ARRAYSIZEOF(Chipset.Keyboard_Row))
		{
			ResetEvent(hKeyRead);
			bReadSeen = FALSE;
#ifdef EMUPLUS_KEY_RULE
			bScansDone = bProgram = FALSE;
			uWatchIn = in;
#endif
			lWatchRows = 1L << out;
		}
		else
		{
			lWatchRows = 0;
		}
	}
	LeaveCriticalSection(&csKeyLock);
	return;
}

#ifdef EMUPLUS_KEY_RULE
static BOOL InProgram(DWORD d)
{
	switch (MapData(d))
	{
	case B_RAM:   return TRUE;
	case M_NCE2:  return Chipset.NCE2Ram;
	case M_NCE3:  return Chipset.NCE3Ram;
	case M_NCE2S: return ChipsetS.NCE2Ram;
	case M_NCE3S: return ChipsetS.NCE3Ram;
	default:      return FALSE;
	}
}

// The code that reads the keyboard now is a program's, or a program has called it with GOSBVL, not the ROM.
// The top of the return stack alone does not tell: in the ROM's interrupt routine, which scans the keyboard
// too, it is the code that was interrupted. So the call must be there, and lead to just before the read.
static BOOL ProgramReads(VOID)
{
	DWORD dwReturn = Chipset.rstk[(Chipset.rstkp - 1) & 7];
	DWORD dwCalled = 0;
	BYTE byCall[7];							// 8F and the address, its lowest digit first
	UINT i;

	if (InProgram(Chipset.pc)) return TRUE;
	if (!InProgram(dwReturn)) return FALSE;
	Npeek(byCall,(dwReturn - ARRAYSIZEOF(byCall)) & 0xFFFFF,ARRAYSIZEOF(byCall));
	if (byCall[0] != 0x8 || byCall[1] != 0xF) return FALSE;
	for (i = ARRAYSIZEOF(byCall); i-- > 2; ) dwCalled = (dwCalled << 4) | byCall[i];
	return Chipset.pc - dwCalled < 0x40;
}

// Has the calculator taken the last change of a key, whose row it has read? Only asks, never waits.
static BOOL KeyTaken(VOID)
{
	DWORD dwUsed = (DWORD) (Chipset.cycles & 0xFFFFFFFF) - dwReadCycles;

	return bScansDone || bProgram
		|| dwUsed >= KeyCycles(KeyScanMs)
		|| GetTickCount() - dwReadTick >= KeyWaitScans;
}
#endif

// Hold the key at least KeyHoldMin (dwKeyMinDelay), and until its row was read.
#ifdef EMUPLUS_PORT_ANDROID
static VOID KeyboardHoldBegin(BOOL bPress);
#endif

static VOID KeyboardHold(BOOL bPress)
{
	DWORD dwStart = GetTickCount();
	DWORD dwMax = bPress ? KeyWaitPress : KeyWaitRelease;
	DWORD dwUsed;

#ifdef EMUPLUS_PORT_ANDROID
	if (bStepping) { KeyboardHoldBegin(bPress); return; }
#endif
	Sleep(KeyHoldMin);
	if (lWatchRows != 0 && nState == SM_RUN && (bPress || !Chipset.Shutdn))
	{
		dwUsed = GetTickCount() - dwStart;
		if (dwUsed < dwMax && (!bDeaf || (int) (GetTickCount() - dwDeafUntil) >= 0))
		{
			if (WaitForSingleObject(hKeyRead,dwMax - dwUsed) == WAIT_OBJECT_0)
			{
				// the ROM debounces: it wants the key to stay as it is for a few reads, not one
				DWORD dwSince = GetTickCount() - dwReadTick;
				if (dwSince < KeyReadSettle) Sleep(KeyReadSettle - dwSince);
			}
			else if (bPress)
			{
				// a press the ROM never looked at: it is busy or off, do not hold the window for the next keys
				bDeaf = TRUE;
				dwDeafUntil = GetTickCount() + KeyDeafMs;
			}
		}
	}
#ifdef EMUPLUS_KEY_RULE
	while (   lWatchRows != 0 && bReadSeen && !KeyTaken()
		   && nState == SM_RUN && !Chipset.Shutdn)
		Sleep(1);
	if (bPress) bPressProgram = bProgram;
	lUnseenRow = (!bPress && !bPressProgram && !bReadSeen && !Chipset.Shutdn) ? lWatchRows : 0;
	uUnseenIn = uWatchIn;
#endif
	lWatchRows = 0;
	return;
}

static VOID KeyboardRelease(UINT out, UINT in)
{
	KeyMacroRecord(FALSE,out,in);			// as if released here
	Chipset.Keyboard_Row[out] &= (~in);		// clear key marker in keyboard row
	AdjKeySpeed();							// adjust key repeat speed
	KeyboardWatch(out,in);
	ScanKeyboard(FALSE,FALSE);				// update Chipset.in register by 1ms keyboard poll
	KeyboardHold(FALSE);					// keep it released for a definite time
	return;
}

#ifdef EMUPLUS_ON_TURNS
// While ON is down the ROM waits in its interrupt routine for the keys to come up, for a while, returns, and is
// interrupted by ON again: turn after turn. An ON that came up between the last read of one turn and the first
// of the next was seen by neither, and the press was lost. So the release is only noted here, and the
// calculator's own thread does it at a read inside such a wait: not at the first reads of a turn, which only ask
// what the interrupt was, and not at the last. On the HP-42S a turn has 24467 reads, and takes 5 seconds at
// its own speed; other models are measured by the turns seen while ON is down.
#define OnTurn			24467
#define OnReadsLeast	20
#define OnReadsLast(t)	((t) - (t) / 50)
#define OnWaitDeaf		250			// calculator time: ON is down and the ROM does not wait for it
#define OnWaitMost		12000		// calculator time: two turns
#define OnWaitStill		5000		// PC time, for a calculator that stands still
#define OnWaitAsleep	100			// PC time; ON has not waked it
static volatile BOOL bOnNoted = FALSE;		// ON is to come up
static volatile LONG lOnReads = 0;			// reads in this turn with ON down
static volatile LONG lOnTurn = OnTurn;		// reads in a whole turn
static volatile BOOL bOnWaits;				// the ROM has begun to wait since the note
static DWORD dwOnTick, dwOnCycles, dwOnAsleep, dwOnMoved;
static DWORD dwOnLast;
static volatile BOOL bOnSeen = FALSE;		// ON came up at such a read: the ROM will see it

// ON is to come up. Then ask KeyboardOnUp().
VOID KeyboardOnNote(VOID)
{
	EnterCriticalSection(&csKeyLock);
	bOnWaits = bOnSeen = FALSE;
	dwOnTick = dwOnAsleep = dwOnMoved = GetTickCount();
	dwOnCycles = dwOnLast = (DWORD) (Chipset.cycles & 0xFFFFFFFF);
	bOnNoted = Chipset.IR15X != 0;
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
		 || lOnReads > 2 * OnTurn			// no turn at all: a program reads the keys itself
		 || (!bOnWaits && dwCycles - dwOnCycles >= KeyCycles(OnWaitDeaf));
	if (bOver) bOnNoted = FALSE;
	return bOver;
}

// The ROM returns from its interrupt routine.
VOID KeyboardTurnEnd(VOID)
{
	if (lOnReads > OnReadsLeast && Chipset.IR15X != 0) lOnTurn = lOnReads;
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
	if (lOnReads > OnReadsLast(lOnTurn)) return;
	Chipset.IR15X = 0;
	bOnSeen = TRUE;
	bOnNoted = FALSE;
	return;
}
#endif

static WORD Keyboard_GetIR(VOID)
{
	WORD r = 0;

	// OR[0:9] are wired to keyboard on Lewis chip
	if (Chipset.out==0) return 0;
	if (Chipset.out&0x001) r|=Chipset.Keyboard_Row[0];
	if (Chipset.out&0x002) r|=Chipset.Keyboard_Row[1];
	if (Chipset.out&0x004) r|=Chipset.Keyboard_Row[2];
	if (Chipset.out&0x008) r|=Chipset.Keyboard_Row[3];
	if (Chipset.out&0x010) r|=Chipset.Keyboard_Row[4];
	if (Chipset.out&0x020) r|=Chipset.Keyboard_Row[5];
	if (Chipset.out&0x040) r|=Chipset.Keyboard_Row[6];
	if (Chipset.out&0x080) r|=Chipset.Keyboard_Row[7];
	if (Chipset.out&0x100) r|=Chipset.Keyboard_Row[8];
	if (Chipset.out&0x200) r|=Chipset.Keyboard_Row[9];
	return r;
}

VOID ScanKeyboard(BOOL bActive, BOOL bReset)
{
	// bActive = TRUE  -> function called by direct read (A=IN, C=IN, RSI)
	//           FALSE -> function called by 1ms keyboard poll simulation
	// bReset  = TRUE  -> Reset Chipset.in interrupt state register
	//           FALSE -> generate interrupt only for new pressed keys

	// keyboard read not active?
	if (!(   bActive || Chipset.Shutdn || Chipset.IR15X
		  || (Chipset.intk && (Chipset.IORam[TIMERCTL_2]&RUN) != 0)))
	{
		EnterCriticalSection(&csKeyLock);
		{
			Chipset.in &= ~0x8000;			// remove ON key
		}
		LeaveCriticalSection(&csKeyLock);
		return;
	}

	EnterCriticalSection(&csKeyLock);		// synchronize
	{
		BOOL bKbdInt;

#ifdef EMUPLUS_ON_TURNS
		if (bActive && !bReset) KeyboardOnRead();
#endif
		WORD wOldIn = Chipset.in;			// save old Chipset.in state

		Chipset.in = Keyboard_GetIR();		// update Chipset.in register
#ifdef EMUPLUS_KEY_RULE
		if (bActive && !bReset && lWatchRows != 0)
		{
			LONG lNow = Chipset.out & 0x3FF;

			if (!bReadSeen) dwReadCycles = (DWORD) (Chipset.cycles & 0xFFFFFFFF);
			if ((lNow & lWatchRows) != 0 && ProgramReads())
			{
				bProgram = TRUE;			// a program may also read all rows at once, and never this one alone
				if (!bReadSeen) { dwReadTick = GetTickCount(); bReadSeen = TRUE; }
				SetEvent(hKeyRead);
			}
		}
		if (bActive && !bReset)
		{
			LONG lRows = Chipset.out & 0x3FF;

			if (lRows == lWatchRows)
			{
				if (!bReadSeen) { lScans = 0; bScansDone = FALSE; lLastRows = 0; }
				if (lRows != lLastRows && ++lScans >= KeyScansMost) bScansDone = TRUE;
			}
			else if (bReadSeen && lScans >= KeyScansLeast && (lRows & (lRows - 1)) != 0)
			{
				bScansDone = TRUE;			// several rows at once: the run is over
			}
			lLastRows = lRows;
		}
#endif
		if (bActive && !bReset && ((LONG) (Chipset.out & 0x3FF) == lWatchRows))
		{
			if (!bReadSeen) { dwReadTick = GetTickCount(); bReadSeen = TRUE; }
			SetEvent(hKeyRead);		// the calculator looked at this row alone, as its key scan does
		}
		Chipset.in |= Chipset.IR15X;		// add ON key

		// interrupt for any new pressed keys?
		bKbdInt = (Chipset.in && (wOldIn & 0x7FFF) == 0) || Chipset.IR15X || bReset;

		// update keyboard interrupt pending flag when 1ms keyboard scan is disabled
		Chipset.intd = Chipset.intd || (bKbdInt && !Chipset.intk);

		// keyboard interrupt enabled?
		bKbdInt = bKbdInt && Chipset.intk;

		// interrupt at ON key pressed
		bKbdInt = bKbdInt || Chipset.IR15X != 0;

		// no interrupt if still inside interrupt service routine
		bKbdInt = bKbdInt && Chipset.inte;

		if (Chipset.in != 0)				// any key pressed
		{
			if (bKbdInt)					// interrupt enabled
			{
				Chipset.SoftInt = TRUE;		// interrupt request
				bInterrupt = TRUE;			// exit emulation loop
			}

			if (Chipset.Shutdn)				// cpu sleeping
			{
				Chipset.bShutdnWake = TRUE;	// wake up from SHUTDN mode
				SetEvent(hEventShutdn);		// wake up emulation thread
			}
		}
		else
		{
			Chipset.intd = FALSE;			// no keyboard interrupt pending
		}
	}
	LeaveCriticalSection(&csKeyLock);
	return;
}

#ifdef EMUPLUS_PORT_ANDROID
static VOID KeyboardEventNow(BOOL bPress, UINT out, UINT in)
#else
VOID KeyboardEvent(BOOL bPress, UINT out, UINT in)
#endif
{
	UINT row;

#if defined(EMUPLUS_KEY_RULE) && !defined(EMUPLUS_PORT_ANDROID)	// Android: key-queue.inc asks
	// The same key again, and the calculator has not seen it let go: both presses would be one to it.
	if (bPress && in != 0x8000 && out < ARRAYSIZEOF(Chipset.Keyboard_Row) && lUnseenRow == (1L << out) && uUnseenIn == in)
		KeyboardSettle();
#endif
	// A key held on the faceplate stops being held when it is let go, even
	// while the calculator isn't running; and the matrix, replaced by a
	// document, a new calculator or a reset, no longer holds a key it has lost.
	if (!bKeyboardPc && !bPress && in != 0x8000 && out < ARRAYSIZEOF(Chipset.Keyboard_Row))
		wFaceHeld[out] &= ~in;
	for (row = 0; row < ARRAYSIZEOF(Chipset.Keyboard_Row); ++row)
		wFaceHeld[row] &= Chipset.Keyboard_Row[row];

	if (nState != SM_RUN)					// not in running state
		return;								// ignore key

	if (in != 0x8000 && out < ARRAYSIZEOF(Chipset.Keyboard_Row))
	{
		if (!bKeyboardPc)					// held on the faceplate: as long as it is held
		{
			if (bPress) wFaceHeld[out] |= in; else wFaceHeld[out] &= ~in;
		}
		// The matrix also holds keys restored from a document or backup.
		else if (bPress)
		{
			for (row = 0; row < ARRAYSIZEOF(Chipset.Keyboard_Row); ++row)
			{
				WORD held = Chipset.Keyboard_Row[row] & ~wFaceHeld[row];
				if (!held || (row == out && held == in)) continue;
				KeyboardRelease(row,held);
#ifdef EMUPLUS_PORT_ANDROID
				if (bStepping) { bKeyAgain = TRUE; return; }
#endif
			}
		}
		else if (!(Chipset.Keyboard_Row[out] & in) || (wFaceHeld[out] & in))
			return;							// released when the next key went down, or still held on the faceplate
	}

	KeyMacroRecord(bPress,out,in);			// save all keyboard events

	if (in == 0x8000)						// ON key ?
	{
#ifdef EMUPLUS_ON_TURNS
		bOnNoted = FALSE;
		if (bPress) lOnTurn = OnTurn;		// measured anew in each press
#endif
		Chipset.IR15X = bPress?0x8000:0x0000; // refresh special ON key flag
		// IR15X line high on Lewis chip
		if (Chipset.IR15X != 0 && nCurrentHardware == HDW_LEWIS)
		{
			Chipset.IORam[RATECTL] = 7;		// set to mask-programmed CPU speed
			dwCyclesRate = dwLewisCycles;	// don't init speed reference!
		}
	}
	else
	{
		// "out" is outside Keyboard_Row 
		if (out >= ARRAYSIZEOF(Chipset.Keyboard_Row)) return;

		// in &= 0xFFFF;					// only IR[0:15] are wired on Lewis chip

		_ASSERT(out < ARRAYSIZEOF(Chipset.Keyboard_Row));
		if (bPress)							// key pressed
			Chipset.Keyboard_Row[out] |= in; // set key marker in keyboard row
		else
			Chipset.Keyboard_Row[out] &= (~in); // clear key marker in keyboard row
	}
	AdjKeySpeed();							// adjust key repeat speed
	KeyboardWatch(out,in);
	ScanKeyboard(FALSE,FALSE);				// update Chipset.in register by 1ms keyboard poll
	KeyboardHold(bPress);					// hold key state for a definite time
	return;
}

// Plus: one PC key can be two calculator keys. A letter of the
// business models is two menu keys: T is F5 when the PC key goes down and F3
// when it comes up. Typed fast, keys overlap (T down, O down, T up, O up) and
// the calculator got F5 F4 F3 F2: "TO" came out as "UK". So when a PC key goes
// down, every other PC key still down whose release would press a calculator
// key has that release done first, and its own release later is ignored. The
// keys then reach the calculator in the order they were typed, whatever the
// speed of the typing or of the calculator. KML.C tells what a release does.
static BYTE byPcDown[256];					// PC keys that went down and are not yet up
static BYTE byPcDone[256];					// their release has been done early

#ifdef EMUPLUS_PORT_ANDROID
// The first step of PcKeyOrder() on its own: do one release that has to come before this key goes down. FALSE: none
// is left. The keys it sends reach the calculator before the script of this key looks into the memory.
BOOL PcKeyReleaseOne(BYTE nId)
{
	UINT i;

	for (i = 0; i < ARRAYSIZEOF(byPcDown); ++i)
	{
		if (i != nId && byPcDown[i] && !byPcDone[i] && KmlReleasePresses((BYTE) i))
		{
			byPcDone[i] = TRUE;
			KmlRunRelease((BYTE) i);
			return TRUE;
		}
	}
	return FALSE;
}
#endif

// Called by RunKey for a PC key that has a script. FALSE: its release was already done, do nothing.
BOOL PcKeyOrder(BYTE nId, BOOL bPress)
{
	UINT i;

	if (bPress)
	{
		for (i = 0; i < ARRAYSIZEOF(byPcDown); ++i)
		{
			if (i != nId && byPcDown[i] && !byPcDone[i] && KmlReleasePresses((BYTE) i))
			{
				byPcDone[i] = TRUE;			// its second key goes now, before this key's first
				KmlRunRelease((BYTE) i);
			}
		}
		byPcDown[nId] = TRUE;
		byPcDone[nId] = FALSE;
		return TRUE;
	}
	byPcDown[nId] = FALSE;
	if (byPcDone[nId])
	{
		byPcDone[nId] = FALSE;
		return FALSE;
	}
	return TRUE;
}

// Plus: the script of a PC key can look into the calculator's memory (IfMem: is it in
// alpha mode? shifted?) to choose the keys it presses. With Authentic Calculator Speed
// the calculator is slow, and the key typed before has been read but not yet taken: the
// mode is still the old one, and the script chose the wrong keys (a semicolon came out
// as a comma). So before a script looks, wait until the calculator has finished with the
// keys it was given: it is asleep (SHUTDN) again, as it is when it has nothing to do.
// This runs on the window thread, so it is bounded: at most KeySettleMax ms, and a wait
// that ran out (a program is running and the calculator never sleeps) is not repeated for
// KeySettleDeaf ms, so a burst of typed keys costs one wait, not one for each key.
#define KeySettleMax	600
#define KeySettleDeaf	2000
static BOOL bSettleDeaf = FALSE;			// a wait ran out: no waiting until dwSettleDeaf (tested only while set)
static DWORD dwSettleDeaf = 0;

VOID KeyboardSettle(VOID)
{
	DWORD dwStart = GetTickCount();

	if (bSettleDeaf && (int) (dwStart - dwSettleDeaf) < 0) return;
	while (nState == SM_RUN && !Chipset.Shutdn)
	{
		if (GetTickCount() - dwStart >= KeySettleMax)
		{
			bSettleDeaf = TRUE;
			dwSettleDeaf = GetTickCount() + KeySettleDeaf;
			break;
		}
		Sleep(2);
	}
}

#ifdef EMUPLUS_PORT_ANDROID
#define KeyRuleFor(bPress)	TRUE
#define KeyHoldEnd(bPress)	{ if (bPress) bPressProgram = bProgram; \
	lUnseenRow = (!(bPress) && !bPressProgram && !bReadSeen && !Chipset.Shutdn) ? lWatchRows : 0; uUnseenIn = uWatchIn; }
#define KeyUnseen(bPress,o,i)	((bPress) && (i) != 0x8000 && (o) < ARRAYSIZEOF(Chipset.Keyboard_Row) && lUnseenRow == (1L << (o)) && uUnseenIn == (i))
#define KeyRun				0
#define KeyRunSet(d)		((void) (d))
#define KeyScansOver()	(bScansDone || bProgram)
#include "key-queue.inc"
#endif
