// Android: the keys of the Emu28+, Emu42+ and Emu48+, one after the other, without a wait on the UI thread.
// Included at the end of the core's keyboard.c, which holds a key until the calculator has taken it. That can
// take up to a second on a busy device, and a PC key can be several calculator keys (shift and a key). So the
// keys are queued here, and KeyboardStep(), called from the UI thread every few ms, does what can be done now.
//
// GPL-2.0-or-later.

#define KeyFinishMs		300			// closing or saving: the keys that wait are done, but not waited for longer than this
#define KeySettleStep	600			// as KeySettleMax and KeySettleDeaf in keyboard.c
#define KeySettleSkip	2000
// The limits of a wait are for a calculator that runs and does not look at its keyboard. On a busy phone it may
// not have run at all: in half a second a 48GX got 538 cycles and read the key once, of the seven times it
// wants, and the key was lost. So a limit counts only when the calculator has had that time too, by its own
// clock, or has gone to sleep. And its own clock alone is no measure for the scans of a key it has begun to
// read: between two of them the ROM waits for a timer, which is late on a busy phone, and at full speed its
// processor runs through half a second in no time. KeyWaitMost ends every wait,
// and KeyWaitStill that of a press while the calculator stands still and could not take it anyway.
#define KeyWaitMost		2000
#define KeyWaitStill	5000

enum { KQ_PC, KQ_EDGE };				// a PC key with its script; one calculator key
typedef struct
{
	BYTE  byKind, nId;
	BOOL  bPress, bPc;
	UINT  out, in;
	DWORD dwTime;						// when it was typed
	DWORD dwRun;						// the run of RunKey() it belongs to
} KEYITEM;
#define KQ_SIZE	256
typedef struct { KEYITEM s[KQ_SIZE]; UINT nHead, nCount; } KEYQUEUE;

static KEYQUEUE sTyped;					// typed or touched, in that order
static KEYQUEUE sEdges;					// the calculator keys of the PC key that is being done
static __thread BOOL bKeysQueued = FALSE;	// this thread is the UI thread, sending keys of the user
static __thread BOOL bKeysUi = FALSE;		// this thread is the UI thread
static BOOL  bHolding = FALSE, bHoldPress;	// the last change waits for the calculator
static DWORD dwHoldStart, dwHoldCycles;
static BOOL  bNoScans = FALSE;				// a key was read, but never scanned to the end: until dwNoScans do not wait so long
static DWORD dwNoScans;
static BOOL  bSettling = FALSE;				// waiting until the calculator has done the keys before
static DWORD dwSettleStart, dwSettleCycles;
#ifdef EMUPLUS_ON_TURNS
static BOOL  bOnRises = FALSE;				// ON is to come up, the calculator chooses the moment
static BOOL  bHoldOn = FALSE;				// the change that is held is ON coming up
#endif
static BOOL  bStepDeaf = FALSE;
static DWORD dwStepDeaf;

static VOID KqPut(KEYQUEUE *q, const KEYITEM *pItem)
{
	if (q->nCount == KQ_SIZE && !bStepping) KeyboardFinish();
	if (q->nCount == KQ_SIZE) return;		// a script with so many keys: there is none
	q->s[(q->nHead + q->nCount++) % KQ_SIZE] = *pItem;
}

static VOID KqDrop(KEYQUEUE *q)
{
	q->nHead = (q->nHead + 1) % KQ_SIZE;
	--q->nCount;
}

static BOOL KeyboardWork(BOOL bWait);

// The UI thread sends keys of the user from here to KeyboardUserEnd(), which does at once what can be done.
VOID KeyboardUserBegin(VOID)	{ bKeysUi = bKeysQueued = TRUE; }
VOID KeyboardUserEnd(VOID)		{ bKeysQueued = FALSE; KeyboardWork(TRUE); }

// RunKey(): FALSE if the key is not to be queued, but done now.
BOOL KeyboardQueuePc(BYTE nId, BOOL bPress)
{
	KEYITEM item = { KQ_PC, nId, bPress, TRUE, 0, 0, GetTickCount(), 0 };

	if (!bKeysQueued) return FALSE;
	if (bPress && sTyped.nCount)			// a repeat of a key whose press still waits
	{
		const KEYITEM *pLast = &sTyped.s[(sTyped.nHead + sTyped.nCount - 1) % KQ_SIZE];
		if (pLast->byKind == KQ_PC && pLast->nId == nId && pLast->bPress) return TRUE;
	}
	KqPut(&sTyped,&item);
	return TRUE;
}

// A calculator key of the faceplate, or of a PC key's script.
VOID KeyboardQueueEvent(BOOL bPress, UINT out, UINT in)
{
	KEYITEM item = { KQ_EDGE, 0, bPress, bKeyboardPc, out, in, GetTickCount(), KeyRun };

	if (bStepping)							// from the script of the PC key that is being done
	{
		item.dwTime = dwKeyTime;
		KqPut(&sEdges,&item);
	}
	else if (bKeysQueued) KqPut(&sTyped,&item);
	else KeyboardEvent(bPress,out,in);		// the macro player has its own times
}

// Has the calculator had ms of its own time since the cycle dwFrom, or done what it had to do and gone to sleep?
static BOOL CalculatorRan(DWORD dwFrom, DWORD ms)
{
	DWORD dwRan = (DWORD) (Chipset.cycles & 0xFFFFFFFF) - dwFrom;

	return dwRan >= KeyCycles(ms) || (Chipset.Shutdn && dwRan != 0);
}

// The calculator sleeps and the key does not wake it, as when it is off: it looks at no row, or at others.
static BOOL CalculatorSleepsOn(VOID)
{
	return Chipset.Shutdn && !Chipset.bShutdnWake && Chipset.in == 0;
}

// The calculator has read the key: has it taken it?
static BOOL KeyScanned(BOOL bPress, DWORD dwNow)
{
	BOOL bShort = bNoScans && (int) (dwNow - dwNoScans) < 0;
	BOOL bRan = CalculatorRan(dwReadCycles,KeyScanMs);

	if (KeyScansOver()) { bNoScans = FALSE; return TRUE; }
	if (bShort && bRan) return TRUE;
	if (dwNow - dwReadTick < (DWORD) (bPress && !bRan ? KeyWaitStill : KeyWaitMost)) return FALSE;
	if (bPress && bRan)
	{
		bNoScans = TRUE;
		dwNoScans = dwNow + KeyDeafMs;
	}
	return TRUE;
}

// Begin to hold the key that has just changed: KeyboardHold() without its wait.
static VOID KeyboardHoldBegin(BOOL bPress)
{
	bHolding = TRUE;
	bHoldPress = bPress;
	dwHoldStart = GetTickCount();
	dwHoldCycles = (DWORD) (Chipset.cycles & 0xFFFFFFFF);
}

// The rules of KeyboardHold(), asked once.
static BOOL KeyboardHoldOver(VOID)
{
	BOOL  bPress = bHoldPress, bOver = TRUE;
	DWORD dwNow, dwUsed;

	EnterCriticalSection(&csKeyLock);
	dwNow = GetTickCount();
	dwUsed = dwNow - dwHoldStart;
	if (dwUsed < KeyHoldMin) bOver = FALSE;
#ifdef EMUPLUS_ON_TURNS
	// The next key comes when the ROM has seen ON come up and is through with it.
	else if (bHoldOn && nState == SM_RUN && !Chipset.inte && !Chipset.Shutdn && dwUsed < KeyWaitMost) bOver = FALSE;
#endif
	else if (lWatchRows != 0 && nState == SM_RUN && (bPress || !Chipset.Shutdn))
	{
		if (bReadSeen)
			bOver = dwNow - dwReadTick >= KeyReadSettle && (!KeyRuleFor(bPress) || Chipset.Shutdn || KeyScanned(bPress,dwNow));
		else if (!bDeaf || (int) (dwNow - dwDeafUntil) >= 0)
		{
			DWORD dwLimit = bPress ? KeyWaitPress : KeyWaitRelease;
			BOOL  bRan = CalculatorRan(dwHoldCycles,dwLimit) || CalculatorSleepsOn();

			bOver = dwUsed >= (DWORD) (bPress ? KeyWaitStill : KeyWaitMost) || (dwUsed >= dwLimit && bRan);
			if (bOver && bPress && bRan)	// a press the ROM never looked at
			{
				bDeaf = TRUE;
				dwDeafUntil = dwNow + KeyDeafMs;
			}
		}
	}
	if (bOver)
	{
		KeyHoldEnd(bPress);
		lWatchRows = 0;
		bHolding = FALSE;
	}
	LeaveCriticalSection(&csKeyLock);
	return bOver;
}

// KeyboardSettle() without its wait: has the calculator done the keys it was given?
static BOOL KeyboardSettled(VOID)
{
	DWORD dwNow = GetTickCount();

	if (!bSettling)
	{
		if (bStepDeaf && (int) (dwNow - dwStepDeaf) < 0) return TRUE;
		bSettling = TRUE;
		dwSettleStart = dwNow;
		dwSettleCycles = (DWORD) (Chipset.cycles & 0xFFFFFFFF);
	}
	if (nState == SM_RUN && !Chipset.Shutdn)
	{
		BOOL bRan = CalculatorRan(dwSettleCycles,KeySettleStep);

		if (dwNow - dwSettleStart < (DWORD) (bRan ? KeySettleStep : KeyWaitMost)) return FALSE;
		if (bRan)
		{
			bStepDeaf = TRUE;				// a program runs: do not wait for each key
			dwStepDeaf = dwNow + KeySettleSkip;
		}
	}
	else bStepDeaf = FALSE;
	bSettling = FALSE;
	return TRUE;
}

// Do what can be done without a wait. TRUE: something is left, call again in a few ms.
static BOOL KeyboardWork(BOOL bWait)
{
	for (;;)
	{
		KEYQUEUE *q = sEdges.nCount ? &sEdges : &sTyped;
		KEYITEM  *pItem = &q->s[q->nHead], item;

		if (bHolding && !KeyboardHoldOver())
		{
			if (bWait) return TRUE;
			KeyHoldEnd(bHoldPress);
			lWatchRows = 0;
			bHolding = FALSE;
		}
		if (q->nCount == 0) return FALSE;
		item = *pItem;
		if (item.byKind == KQ_PC && item.bPress)
		{
			BOOL bOne;

			bStepping = TRUE;
			dwKeyTime = item.dwTime;
			bOne = KmlReleaseBefore(item.nId);	// its keys go first, this one stays in the queue
			bStepping = FALSE;
			if (bOne) continue;
		}
		if (bWait && (item.byKind == KQ_PC ? KmlKeyLooks(item.nId,item.bPress) : KeyUnseen(item.bPress,item.out,item.in))
			&& !KeyboardSettled()) return TRUE;
#if defined(EMUPLUS_ON_TURNS) && !defined(OnTurn)
		if (bWait && item.byKind == KQ_EDGE && item.bPress && item.in == 0x8000 && !KeyboardOnMayGoDown()) return TRUE;
#endif
#ifdef EMUPLUS_ON_TURNS
		if (item.byKind == KQ_EDGE && !item.bPress && item.in == 0x8000)
		{
			if (!bOnRises) { KeyboardOnNote(); bOnRises = TRUE; }
			if (bWait && !KeyboardOnUp()) return TRUE;
		}
		bOnRises = FALSE;
#endif

		bStepping = TRUE;
		dwKeyTime = item.dwTime;
		if (item.byKind == KQ_PC)
		{
			KqDrop(q);
			RunKeyNow(item.nId,item.bPress);
		}
		else
		{
			BOOL bPc = bKeyboardPc;
			DWORD dwRun = KeyRun;

			bKeyboardPc = item.bPc;
			KeyRunSet(item.dwRun);
			bKeyAgain = FALSE;				// TRUE: a key held before was released first, this one is still to do
			KeyboardEventNow(item.bPress,item.out,item.in);
#ifdef EMUPLUS_ON_TURNS
			bHoldOn = !item.bPress && item.in == 0x8000 && bOnSeen;
#endif
			if (!bKeyAgain) KqDrop(q);
			KeyRunSet(dwRun);
			bKeyboardPc = bPc;
		}
		bStepping = FALSE;
	}
}

BOOL KeyboardStep(VOID)
{
	bKeysUi = TRUE;
	return KeyboardWork(TRUE);
}

// Do all keys that wait, before the calculator stops (saved, closed, another opened) or something else presses keys.
VOID KeyboardFinish(VOID)
{
	DWORD dwStart = GetTickCount();

	if (!bKeysUi || bStepping) return;
	while (KeyboardWork(TRUE))
	{
		if (GetTickCount() - dwStart >= KeyFinishMs)
		{
			KeyboardWork(FALSE);
			break;
		}
		Sleep(1);
	}
}

VOID KeyboardEvent(BOOL bPress, UINT out, UINT in)
{
	KeyboardFinish();
	KeyboardEventNow(bPress,out,in);
}
