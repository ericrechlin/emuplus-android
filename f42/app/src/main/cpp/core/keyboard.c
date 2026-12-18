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
#define KeyDeafMs		2000		// after a wait ran out, the ROM is not looking: do not wait for this long
static HANDLE hKeyRead = NULL;				// a read of the watched row
static volatile LONG lWatchRows = 0;		// the rows watched, one bit each; 0: none
static volatile DWORD dwReadTick = 0;		// when the watched row was first read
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

// Hold the key at least KeyHoldMin (dwKeyMinDelay), and until its row was read.
static VOID KeyboardHold(BOOL bPress)
{
	DWORD dwStart = GetTickCount();
	DWORD dwMax = bPress ? KeyWaitPress : KeyWaitRelease;
	DWORD dwUsed;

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

		WORD wOldIn = Chipset.in;			// save old Chipset.in state

		Chipset.in = Keyboard_GetIR();		// update Chipset.in register
		if (bActive && !bReset && ((Chipset.out & 0x3FF) == (UINT) lWatchRows))
		{
			if (!bReadSeen) { bReadSeen = TRUE; dwReadTick = GetTickCount(); }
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

VOID KeyboardEvent(BOOL bPress, UINT out, UINT in)
{
	UINT row;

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
				if (held && (row != out || held != in)) KeyboardRelease(row,held);
			}
		}
		else if (!(Chipset.Keyboard_Row[out] & in) || (wFaceHeld[out] & in))
			return;							// released when the next key went down, or still held on the faceplate
	}

	KeyMacroRecord(bPress,out,in);			// save all keyboard events

	if (in == 0x8000)						// ON key ?
	{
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
