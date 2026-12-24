/*
 *   keyboard.c
 *
 *   This file is part of Emu71
 *
 *   Copyright (C) 2010 Christoph Gieﬂelink
 *
 */
#include "pch.h"
#include "Emu71.h"
#include "io.h"								// I/O definitions

DWORD dwKeyMinDelay = 50;					// minimum time for key hold in ms

#ifdef EMUPLUS_PORT_ANDROID
// Android: the text typed with the keyboard of the phone (IME) is sent key by key
__thread BOOL bSyntheticKeyTap=FALSE;
__thread BOOL bSyntheticKeyFailed=FALSE;
__thread DWORD dwSyntheticKeyStarted;
// The calculator's program has read the input register with the ON key down, since it went down. ON is not in
// the keys that KEYSCN stores, so this is the only sign that the calculator took it.
volatile BOOL bOnKeyRead=FALSE;
#endif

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
// Plus: a key that goes down is held until the calculator has started its key scan (KEYSCN) with the key
// down, not only for KeyHoldMin and until its row was read. The ROM reads the rows now and then without
// scanning (its debounce wait, which starts again at every change), and a calculator that gets little
// time from the PC runs few cycles in 50 ms. A key that went up before KEYSCN ran was never seen as a
// key: a typed shift was lost (and with it the shift of the next key), as was a whole key. At most
// KeyScanWait ms; only for the operating system ROM that has KEYSCN where the table says.
#define KeyScanWait		300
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
static VOID KeyboardHold(BOOL bPress, BOOL bScan, DWORD dwEntries)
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
#if !defined(EMUPLUS_PORT_WEB) && !defined(EMUPLUS_PORT_ANDROID)	// the browser holds a key edge until KEYSAV shows the ROM scanned it (emu-web)
	if (bPress && bScan && nState == SM_RUN && (!bDeaf || (int) (GetTickCount() - dwDeafUntil) >= 0) && KeyscnRom())
	{
		// KEYSCN started after the key went down: dwKeyscnEntries moved
		while (nState == SM_RUN && dwKeyscnEntries == dwEntries)
		{
			if (GetTickCount() - dwStart >= KeyScanWait)
			{
				bDeaf = TRUE;				// the calculator does not scan keys (a program runs, it is stopped): not again for a while
				dwDeafUntil = GetTickCount() + KeyDeafMs;
				break;
			}
			Sleep(1);
		}
	}
#endif
	lWatchRows = 0;
	return;
}

static WORD Keyboard_GetIR(VOID)
{
	WORD r = 0;

	// OR[0:11] are wired on Saturn CPU
	if (Chipset.out==0) return 0;
	if (Chipset.out&0x001) r|=Chipset.Keyboard_Row[0];
	if (Chipset.out&0x002) r|=Chipset.Keyboard_Row[1];
	if (Chipset.out&0x004) r|=Chipset.Keyboard_Row[2];
	if (Chipset.out&0x008) r|=Chipset.Keyboard_Row[3];
//	if (Chipset.out&0x010) r|=Chipset.Keyboard_Row[4];
//	if (Chipset.out&0x020) r|=Chipset.Keyboard_Row[5];
//	if (Chipset.out&0x040) r|=Chipset.Keyboard_Row[6];
//	if (Chipset.out&0x080) r|=Chipset.Keyboard_Row[7];
//	if (Chipset.out&0x100) r|=Chipset.Keyboard_Row[8];
//	if (Chipset.out&0x200) r|=Chipset.Keyboard_Row[9];
	_ASSERT(4 == ARRAYSIZEOF(Chipset.Keyboard_Row));

	// out = 0x400 and out = 0x800 are reserved for beeper
	return r;
}

VOID ScanKeyboard(BOOL bActive, BOOL bReset)
{
	// bActive = TRUE  -> function called by direct read (A=IN, C=IN, RSI)
	//           FALSE -> function called by 1ms keyboard poll simulation
	// bReset  = TRUE  -> Reset Chipset.in interrupt state register
	//           FALSE -> generate interrupt only for new pressed keys

	// Chipset.IR15X interrupts are alway handled because OR0 is always driven
	// high at executing an opcode independent from the out register state

	// keyboard read not active?
	if (!(bActive || Chipset.Shutdn || Chipset.IR15X || Chipset.intk))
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
		if (bActive && !bReset && ((LONG) (Chipset.out & 0x3FF) == lWatchRows))
		{
			if (!bReadSeen) { bReadSeen = TRUE; dwReadTick = GetTickCount(); }
			SetEvent(hKeyRead);		// the calculator looked at this row alone, as its key scan does
		}
		if (Chipset.out != 0)				// ON key is wired to the OR0 output pin
		{
			Chipset.in |= Chipset.IR15X;	// add ON key to in register
#ifdef EMUPLUS_PORT_ANDROID
			if (bActive && !bReset && Chipset.IR15X) bOnKeyRead = TRUE;
#endif
		}

		// interrupt for any new pressed keys?
		bKbdInt = (Chipset.in && wOldIn == 0) || bReset; // 1LK7, Chipset.IR15X edge triggered

		// update keyboard interrupt pending flag when 1ms keyboard scan is disabled
		Chipset.intd = Chipset.intd || (bKbdInt && !Chipset.intk);

		// keyboard interrupt enabled?
		bKbdInt = bKbdInt && Chipset.intk;

		// 1LK7, interrupt at rising edge of ON key
		bKbdInt = bKbdInt || (wOldIn == 0 && Chipset.IR15X != 0);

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

// Plus: the HP-71 keeps the state of its f and g shift keys in a nibble of the display chip (the
// annunciators). Its key scan, KEYSCN, reads that nibble, works out the new state from the keys it
// found, and writes it back. Interrupts are on again for the last part of the scan, so a key that
// goes down in that moment makes the interrupt routine run a second scan inside the first one; when
// the first scan goes on it writes back the state it worked out before, and the shift the second one
// saw is gone: the next key comes out unshifted ("+" for "?"). A person is too slow to ever hit that
// (it takes about a tenth of a millisecond of the calculator's time); keys typed by a program, or
// fast, do. So a key that goes down waits, for a few milliseconds at most, until the calculator has
// left KEYSCN. Only for the HP-71B operating system ROM that has KEYSCN where the table says.
#define KeyscnWaitMax	40					// ms; a scan is over in 2 ms of the calculator's time

VOID KeyboardKeyscnWait(VOID)
{
	DWORD i;

	// KeyscnBusy() is in ENGINE.C: the calculator is inside KEYSCN of an operating system that has it
	for (i = 0; i < KeyscnWaitMax && nState == SM_RUN && KeyscnBusy(); ++i)
	{
		Sleep(1);
	}
}

VOID KeyboardEvent(BOOL bPress, UINT out, UINT in)
{
	DWORD dwEntries;
	if (nState != SM_RUN)					// not in running state
		return;								// ignore key

	KeyMacroRecord(bPress,out,in);			// save all keyboard events

	if (bPress) KeyboardKeyscnWait();		// not while the calculator is inside its key scan

	if ((in & 0x8000) != 0)					// ON key ?
	{
#ifdef EMUPLUS_PORT_ANDROID
		bOnKeyRead = FALSE;
#endif
		Chipset.IR15X = bPress?0x8000:0x0000; // refresh special ON key flag
	}

	// "out" is outside Keyboard_Row
	if (out >= ARRAYSIZEOF(Chipset.Keyboard_Row)) return;

	_ASSERT(out < ARRAYSIZEOF(Chipset.Keyboard_Row));
	if (bPress)								// key pressed
		Chipset.Keyboard_Row[out] |= in;	// set key marker in keyboard row
	else
		Chipset.Keyboard_Row[out] &= (~in);	// clear key marker in keyboard row
	dwEntries = dwKeyscnEntries;				// the scans that start from here on see this key

	AdjKeySpeed();							// adjust key repeat speed
	KeyboardWatch(out,in);
	ScanKeyboard(FALSE,FALSE);				// update Chipset.in register by 1ms keyboard poll
	KeyboardHold(bPress,in != 0x8000,dwEntries);	// hold key state for a definite time (the ON key is not scanned by KEYSCN)
#ifdef EMUPLUS_PORT_ANDROID
	if (bSyntheticKeyTap && !(in & 0x8000)) {
		// HP-71 IDS KEYSCN stores the scanned matrix at KEYSAV. Let ROM
		// finish debounce before the next IME edge; physical input is unchanged.
		for (;;) {
			BOOL seen=TRUE;
			UINT col;
			for (col=0; col<14; ++col) if (in & (1u<<col)) {
				BYTE saved; Npeek(&saved,0x2f46f-col,1);
				if (!!(saved & (1u<<out)) != !!bPress) seen=FALSE;
			}
			if (seen) break;
			if (nState!=SM_RUN || timeGetTime()-dwSyntheticKeyStarted>=750) {
				bSyntheticKeyFailed=TRUE;
				break;
			}
			Sleep(1);
		}
	}
#endif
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
