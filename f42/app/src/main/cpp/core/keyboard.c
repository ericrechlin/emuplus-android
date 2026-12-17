/*
 *   keyboard.c
 *
 *   This file is part of Emu42
 *
 *   Copyright (C) 2004 Christoph Gießelink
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

static VOID KeyboardRelease(UINT out, UINT in)
{
	KeyMacroRecord(FALSE,out,in);			// as if released here
	Chipset.Keyboard_Row[out] &= (~in);		// clear key marker in keyboard row
	AdjKeySpeed();							// adjust key repeat speed
	ScanKeyboard(FALSE,FALSE);				// update Chipset.in register by 1ms keyboard poll
	Sleep(dwKeyMinDelay);					// keep it released for a definite time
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
	ScanKeyboard(FALSE,FALSE);				// update Chipset.in register by 1ms keyboard poll
	Sleep(dwKeyMinDelay);					// hold key state for a definite time
	return;
}
