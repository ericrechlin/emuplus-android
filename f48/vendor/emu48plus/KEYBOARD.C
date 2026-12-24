/*
 *   keyboard.c
 *
 *   This file is part of Emu48
 *
 *   Copyright (C) 1995 Sebastien Carlier
 *
 */
#include "pch.h"
#include "Emu48.h"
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

// Plus: keys typed fast on a PC keyboard roll over: the next key
// goes down before the last is up. The calculator is interrupted only when
// the first key goes down; a key going down while another is held waits for
// the ROM's next scan of the keyboard. The first key typed on the stack opens
// the command line, and for that time (about 0.1 s on the 49G) the ROM doesn't
// scan, so the keys typed meanwhile meet in one scan and are lost ("123"
// gives 1). So a PC key going down releases a PC key held for less than
// RollMs: that was a roll, and each key then reaches the calculator on its
// own. A key held longer is held on purpose and stays down (a chord), as do
// keys held on the faceplate (mouse, right-click, touch), the ON key, and the
// keys of one KML Map. The 49G series also needs its modifiers held for
// quick chords. RunKey sets bKeyboardPc while it sends the PC keyboard's
// keys, and counts each call in dwKeyboardPcRun.
#define RollMs 150							// a key held this long is a chord
BOOL  bKeyboardPc = FALSE;					// the key comes from the PC keyboard
DWORD dwKeyboardPcRun = 0;					// RunKey's call: keys of one KML Map
static BYTE byFaceHeld[ARRAYSIZEOF(Chipset.Keyboard_Row)];	// keys held on the faceplate
static struct { UINT out; BYTE in; DWORD dwDown, dwRun; } sPcHeld[16];	// PC keys held, by age
static UINT nPcHeld = 0;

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
// On a slow computer the calculator gets little time in those 24 ms, and a key was lost: typed as one
// PC key, shift and the letter of the HP 38G's semicolon. The ROMs of the HP 48S, 48G and 38G scan the
// keyboard, one row after the other and then all at once, 7 times in a row, and take a change only when
// all those scans agree. So a key that was read stays as it is until such a run is over. A row read out
// of that order, as a first look before the run, is no scan; after KeyReadsMost reads of any kind the
// wait is over too. The ROMs of the 39G, 40G and 49G series take a key that was read twice.
#define KeyScansRun		7
#define KeyReadsMost	18
// A program can read the keyboard itself, say once in a frame of a game, and makes no such scans: it gets
// the key as it always did, KeyReadSettle ms after its first read. It runs in RAM or on a card, or
// calls a short routine of the ROM for the read, and the ROM's own scan does neither.
#define KeyScanMs		500			// calculator time; the ROM waits for a timer between two scans, and a slow computer is late with it
#define KeyWaitScans	500			// PC time, for a calculator that stands still
#define KeyCycles(ms)	((ms) * 16 * (DWORD) dwT2Cycles)	// CPU cycles in so many ms (2% less)
#endif
#define KeyDeafMs		2000		// after a wait ran out, the ROM is not looking: do not wait for this long
static HANDLE hKeyRead = NULL;				// a read of the watched row
static volatile LONG lWatchRows = 0;		// the rows watched, one bit each; 0: none
static volatile DWORD dwReadTick = 0;		// when the watched row was first read
#ifdef EMUPLUS_KEY_RULE
static LONG lScans = 0;						// scans of the watched row since then
static LONG lReads = 0;						// and all reads of it
static LONG lLastRows = 0;					// the rows of the read before
static volatile BOOL bScansDone = FALSE;	// a whole run of scans is over
static volatile BOOL bProgram = FALSE;		// it was read by a program, not by the ROM
static volatile DWORD dwReadCycles = 0;		// calculator time of the first read
static BOOL bPressProgram = FALSE;			// the last press was read by a program
static UINT uWatchIn = 0;					// the key watched, with lWatchRows
static LONG lUnseenRow = 0;					// the key let go last, if the calculator is awake and has not read its row
static UINT uUnseenIn = 0;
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
static BOOL RomScansInRuns(VOID)
{
	return Chipset.type == 'S' || Chipset.type == 'G' || Chipset.type == '6' || Chipset.type == 'A';
}
#endif

#ifdef EMUPLUS_KEY_RULE
static BOOL InProgram(DWORD d)
{
	enum MMUMAP eMap = MapData(d);

	return eMap == M_RAM || eMap == M_P1 || eMap == M_P2;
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
	while (   RomScansInRuns() && lWatchRows != 0 && bReadSeen && !KeyTaken()
		   && nState == SM_RUN && !Chipset.Shutdn)
		Sleep(1);
	if (bPress) bPressProgram = bProgram;
	lUnseenRow = (!bPress && !bPressProgram && !bReadSeen && !Chipset.Shutdn && RomScansInRuns()) ? lWatchRows : 0;
	uUnseenIn = uWatchIn;
#endif
	lWatchRows = 0;
	return;
}

static VOID KeyboardRelease(UINT out, BYTE in)
{
	KeyMacroRecord(FALSE,out,in);			// as if released here
	Chipset.Keyboard_Row[out] &= (BYTE) ~in;		// clear key marker in keyboard row
	AdjKeySpeed();							// adjust key repeat speed
	KeyboardWatch(out,in);
	ScanKeyboard(FALSE,FALSE);				// update Chipset.in register by 1ms keyboard poll
	KeyboardHold(FALSE);					// keep it released for a definite time
	return;
}

static VOID PcHeldRemove(UINT i)
{
	sPcHeld[i] = sPcHeld[--nPcHeld];
	return;
}

static BOOL PcKeyIsModifier(UINT out, BYTE in)
{
	// HP 49G, 48gII, 49g+ and 50g share the same matrix positions for
	// right shift (2), left shift (4) and ALPHA (8).
	return (Chipset.type == 'X' || Chipset.type == '2' || Chipset.type == 'Q')
		&& out == 7 && (in & (2 | 4 | 8)) != 0;
}

// A PC key goes down: release a roll; return FALSE if the key is down already.
static BOOL PcKeyDown(UINT out, BYTE in)
{
#ifdef EMUPLUS_PORT_ANDROID
	DWORD dwNow = bStepping ? dwKeyTime : GetTickCount();
#else
	DWORD dwNow = GetTickCount();
#endif
	UINT i, row;
	BYTE byKept[ARRAYSIZEOF(Chipset.Keyboard_Row)];

	ZeroMemory(byKept, sizeof(byKept));
	for (i = 0; i < nPcHeld; )
	{
		if (sPcHeld[i].out == out && sPcHeld[i].in == in) return FALSE;
		if (dwNow - sPcHeld[i].dwDown < RollMs && sPcHeld[i].dwRun != dwKeyboardPcRun
			&& !PcKeyIsModifier(sPcHeld[i].out,sPcHeld[i].in))
		{
			UINT o = sPcHeld[i].out;
			BYTE b = sPcHeld[i].in;
			PcHeldRemove(i);				// a roll: released now, its own release ignored
			if (byFaceHeld[o] & b) continue;
			KeyboardRelease(o,b);
#ifdef EMUPLUS_PORT_ANDROID
			if (bStepping) { bKeyAgain = TRUE; return FALSE; }
#endif
			continue;
		}
		byKept[sPcHeld[i].out] |= sPcHeld[i].in;
		++i;
	}
	// keys restored from a document or backup, held by nothing: released too
	for (row = 0; row < ARRAYSIZEOF(Chipset.Keyboard_Row); ++row)
	{
		BYTE stale = Chipset.Keyboard_Row[row] & ~byFaceHeld[row] & ~byKept[row];
		if (row == out) stale &= ~in;
		if (!stale) continue;
		KeyboardRelease(row,stale);
#ifdef EMUPLUS_PORT_ANDROID
		if (bStepping) { bKeyAgain = TRUE; return FALSE; }
#endif
	}
	if (nPcHeld == ARRAYSIZEOF(sPcHeld))	// too many held: forget the oldest
	{
		UINT oldest = 0;
		for (i = 1; i < nPcHeld; ++i)
			if (dwNow - sPcHeld[i].dwDown > dwNow - sPcHeld[oldest].dwDown) oldest = i;
		PcHeldRemove(oldest);
	}
	sPcHeld[nPcHeld].out = out;
	sPcHeld[nPcHeld].in = in;
	sPcHeld[nPcHeld].dwDown = dwNow;
	sPcHeld[nPcHeld].dwRun = dwKeyboardPcRun;
	++nPcHeld;
	return TRUE;
}

// A PC key goes up: FALSE if it was released already (a roll) or is still held on the faceplate.
static BOOL PcKeyUp(UINT out, BYTE in)
{
	UINT i;
	for (i = 0; i < nPcHeld; ++i)
		if (sPcHeld[i].out == out && sPcHeld[i].in == in) break;
	if (i == nPcHeld) return FALSE;
	PcHeldRemove(i);
	return !(byFaceHeld[out] & in);
}

#ifdef EMUPLUS_ON_TURNS
// The ROMs wait in the interrupt routine of ON. An ON that came up after up to 5 reads was lost on the HP 48GX.
#define OnReadsLeast	12
#include "key-on.inc"
#endif

static WORD Keyboard_GetIR(VOID)
{
	WORD r = 0;

	// OR[0:8] are wired on Clarke/Yorke chip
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
		  || (Chipset.intk && (Chipset.IORam[TIMER2_CTRL]&RUN) != 0)))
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

		UpdateKdnBit();						// update KDN bit
		Chipset.dwKdnCycles = (DWORD) (Chipset.cycles & 0xFFFFFFFF);

		Chipset.in = Keyboard_GetIR();		// update Chipset.in register
#ifdef EMUPLUS_KEY_RULE
		if (bActive && !bReset && lWatchRows != 0)
		{
			LONG lNow = Chipset.out & 0x3FF;

			if (!bReadSeen) dwReadCycles = (DWORD) (Chipset.cycles & 0xFFFFFFFF);
			if ((lNow & lWatchRows) != 0 && RomScansInRuns() && ProgramReads())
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
				if (!bReadSeen) { lScans = lReads = 0; bScansDone = FALSE; }
				if (lRows == 1 || lLastRows == (lRows >> 1)) ++lScans;
				if (++lReads >= KeyReadsMost) bScansDone = TRUE;
			}
			else if (bReadSeen && lScans >= KeyScansRun && (lRows & (lRows - 1)) != 0)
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
		bKbdInt = (Chipset.in && (wOldIn & 0x1FF) == 0) || Chipset.IR15X || bReset;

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
	UINT row, i;

#if defined(EMUPLUS_KEY_RULE) && !defined(EMUPLUS_PORT_ANDROID)	// Android: key-queue.inc asks
	// The same key again, and the calculator has not seen it let go: both presses would be one to it.
	if (bPress && in != 0x8000 && out < ARRAYSIZEOF(Chipset.Keyboard_Row) && lUnseenRow == (1L << out) && uUnseenIn == in)
		KeyboardSettle();
#endif
	// A key held on the faceplate stops being held when it is let go, even
	// while the calculator isn't running; and the matrix, replaced by a
	// document, a new calculator or a reset, no longer holds a key it has lost.
	if (!bKeyboardPc && !bPress && in != 0x8000 && out < ARRAYSIZEOF(Chipset.Keyboard_Row))
		byFaceHeld[out] &= (BYTE) ~in;
	for (row = 0; row < ARRAYSIZEOF(Chipset.Keyboard_Row); ++row)
		byFaceHeld[row] &= Chipset.Keyboard_Row[row];
	for (i = 0; i < nPcHeld; )
	{
		if (Chipset.Keyboard_Row[sPcHeld[i].out] & sPcHeld[i].in) ++i;
		else PcHeldRemove(i);
	}

	if (nState != SM_RUN)					// not in running state
		return;								// ignore key

	if (in != 0x8000 && out < ARRAYSIZEOF(Chipset.Keyboard_Row))
	{
		if (!bKeyboardPc)					// held on the faceplate: as long as it is held
		{
			if (bPress) byFaceHeld[out] |= (BYTE) in;
		}
		else if (bPress ? !PcKeyDown(out,(BYTE) in) : !PcKeyUp(out,(BYTE) in))
			return;							// down already, released by a roll, or held on the faceplate
	}

	KeyMacroRecord(bPress,out,in);			// save all keyboard events

	if (in == 0x8000)						// ON key ?
	{
#ifdef EMUPLUS_ON_TURNS
		KeyboardOnSet(bPress);
#endif
		Chipset.IR15X = bPress?0x8000:0x0000; // refresh special ON key flag
	}
	else
	{
		// "out" is outside Keyboard_Row 
		if (out >= ARRAYSIZEOF(Chipset.Keyboard_Row)) return;

		// in &= 0x1FF;						// only IR[0:8] are wired on Clarke/Yorke chip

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
#define KeyRuleFor(bPress)	RomScansInRuns()
#define KeyHoldEnd(bPress)	{ if (bPress) bPressProgram = bProgram; \
	lUnseenRow = (!(bPress) && !bPressProgram && !bReadSeen && !Chipset.Shutdn && RomScansInRuns()) ? lWatchRows : 0; uUnseenIn = uWatchIn; }
#define KeyUnseen(bPress,o,i)	((bPress) && (i) != 0x8000 && (o) < ARRAYSIZEOF(Chipset.Keyboard_Row) && lUnseenRow == (1L << (o)) && uUnseenIn == (i))
#define KeyRun				dwKeyboardPcRun
#define KeyRunSet(d)		(dwKeyboardPcRun = (d))
#define KeyScansOver()	(bScansDone || bProgram)
#include "key-queue.inc"
#endif
