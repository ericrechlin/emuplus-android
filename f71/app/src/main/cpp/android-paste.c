// SPDX-License-Identifier: GPL-2.0-or-later
// Edit, Paste. One line goes in at the cursor, and END LINE stays the user's key. Several lines are entered one by one,
// each with END LINE, the next one when the calculator is back at its command line, as Load Program enters the lines of
// a program. The functions for that are private to LOADPROG.C. What cannot go in is told, in one message at the end.
// On a thread that may wait (LoadGuard.java).
#include <jni.h>
#include "pch.h"
extern BOOL WaitForSleepState(VOID);
static BOOL FinishCommand(VOID);
#define WaitForSleepState FinishCommand
#define KeyboardEvent HoldKey
#include "core/loadprog.c"
#undef KeyboardEvent
#undef WaitForSleepState
#include "android-hpil.h"
#include "calculator-pause.h"
#include "paste-text.h"
#include "keys-taken.h"

extern BOOL ReadyForPaste(VOID);
extern VOID PasteOneLine(LPCSTR szLine);

extern VOID KeyboardEvent(BOOL bPress,UINT uRow,UINT uCol);
extern BOOL CursorBlinks(VOID);

// WAIT can sleep with the command still on the display, but without the blinking cursor.
// Let it finish before the loader stops the CPU or tries END LINE again.
static BOOL CommandBusy(VOID)
{
	return (Chipset.dd[MASTER].IORam[DD1CTL & 0xFF] & DON) && !CursorBlinks()
		&& Read2(A_DSPBFS) == '>' && Read2(A_CURSOR) > 1;
}

// At the end of WaitIdle. A command that woke again needs another 50 ms at rest.
static BOOL FinishCommand(VOID)
{
	DWORD start = GetTickCount(), rest = start;

	if (!CommandBusy()) return WaitForSleepState();
	while (!bAbandonLoad && nState == SM_RUN && GetTickCount() - start < LOAD_TIMEOUT)
	{
		Sleep(5);
		if (!CalculatorSleeps() || Chipset.SoftInt || Chipset.bShutdnWake || CommandBusy()) rest = GetTickCount();
		else if (GetTickCount() - rest >= 50) return WaitForSleepState();
	}
	return TRUE;							// busy, leave the next line alone
}

extern BOOL OnWouldBreak(VOID);
extern BOOL bKeyDownLast;
extern DWORD dwKeyDownEntries;
BOOL KeyboardTaken(VOID) {
    KeysScan scan = { Chipset.IR15X != 0, bKeyDownLast, dwKeyscnEntries != dwKeyDownEntries, KeyscnBusy(), Chipset.pc };
    BYTE saved[KEYS_TAKEN_COLUMNS];
    for (UINT col = 0; col < KEYS_TAKEN_COLUMNS; ++col) Npeek(&saved[col], 0x2f46f - col, 1);
    return KeysTaken(&scan, Chipset.Keyboard_Row, saved);
}

// Load Program and Paste press END LINE and ATTN themselves. On a phone that is busy the processor's thread can stand
// still when it has just woken up, and a key that goes up meanwhile is never seen. So the key stays down until the
// calculator has scanned it. For other ROMs use the length of a tap in calculator time, as before.
#define TAP_CYCLES 32000						// about 50 ms of an HP-71B
VOID HoldKey(BOOL bPress,UINT uRow,UINT uCol)
{
	static DWORD dwPressed;						// one loader at a time
	static BOOL bLeftOut;
	DWORD t = GetTickCount();

	// without the key the loader finds the calculator busy, says so and loads nothing
	if (bPress) bLeftOut = uRow == ROW_ON && uCol == COL_ON && OnWouldBreak();
	if (bLeftOut) return;
	// Cancel stops after the current line and can still be set before the next load.
	// Only abandoning the engine interrupts the wait for this key.
	if (bPress) dwPressed = (DWORD) Chipset.cycles;
	else while ((DWORD) Chipset.cycles - dwPressed < TAP_CYCLES && !CalculatorSleeps() && !bAbandonLoad && GetTickCount() - t < 750)
		Sleep(1);
	KeyboardEvent(bPress,uRow,uCol);
	// Wait on the press, so TapKey can see that the calculator woke up before it tests for a missed key.
	if (bPress && !(uRow == ROW_ON && uCol == COL_ON) && KeyscnRom())
		while (nState == SM_RUN && !bAbandonLoad && GetTickCount() - t < 750 && !KeyboardTaken())
			Sleep(1);
	return;
}

static const CHAR szNotIdle[] = "the HP-71B did not become idle";	// TapKey(): the key woke it, but it works on

// The calculator is at its empty command line, in SM_SLEEP. szWhy stays empty when all lines went in.
static VOID EnterLines(const PASTETEXT *pText,LPSTR szWhy,UINT nWhy)
{
	CHAR szShown[N_DSPCHARS + 1], szTap[MAX_WHY];
	UINT i;

	bLoading = TRUE;
	ProgressBegin("The text",pText->lines);
	if (hProgress != NULL) SetWindowTextA(hProgress,"Paste");
	for (i = 0; i < pText->lines; ++i)
	{
		BOOL bLast = i + 1 == pText->lines;
		UINT nRow = pText->row[i];

		PumpProgress();
		if (bCancelLoad)
		{
			snprintf(szWhy,nWhy,"Pasting was stopped before line %u of the text. That line and the ones after it were not typed.",nRow);
			break;
		}
		ProgressStep(i + 1);
		szTap[0] = 0;
		PasteLine(pText->line[i]);
		(VOID) EndLine(pText->line[i],szTap,sizeof(szTap));
		if (strncmp(szTap,szNotIdle,sizeof(szNotIdle) - 1) == 0)
		{
			if (!bLast) snprintf(szWhy,nWhy,"Pasting stopped at line %u of the text: the HP-71B is still busy with it. "
								 "The lines after it were not typed.",nRow);
			break;
		}
		if (AtCommandLine() && !ProgramRuns()) continue;
		CommandLine(szShown,sizeof(szShown));
		// the last line may leave its result in the display
		if (!bLast || strncmp(szShown,"ERR:",4) == 0 || LineShown(pText->line[i]))
			snprintf(szWhy,nWhy,"Pasting stopped at line %u of the text: the HP-71B shows \"%s\".%s",nRow,szShown,
					 bLast ? "" : " The lines after it were not typed.");
		break;
	}
	ProgressEnd();
	CpuRun();
	bLoading = FALSE;
	return;
}

static VOID PasteLines(const PASTETEXT *pText,LPSTR szWhy,UINT nWhy)
{
	CHAR szShown[N_DSPCHARS + 1];
	UINT i, nRoom;

	for (i = 0; pText->lines > 1 && i < pText->lines; ++i)
	{
		if (strlen(pText->line[i]) <= HP71_LINE) continue;
		snprintf(szWhy,nWhy,"Line %u of the text has %u characters, a line of the HP-71B takes %u. Nothing was pasted.",
				 pText->row[i],(UINT) strlen(pText->line[i]),(UINT) HP71_LINE);
		return;
	}
	if (!ReadyForPaste())
	{
		snprintf(szWhy,nWhy,"The calculator is busy: nothing was pasted. Paste again when the cursor blinks.");
		return;
	}
	if (pText->lines == 1)
	{
		i = (UINT) strlen(pText->line[0]);
		nRoom = MIN(N_DSPCHARS - Read2(A_CURSOR),HP71_LINE);
		if (i <= nRoom) PasteOneLine(pText->line[0]);
		else snprintf(szWhy,nWhy,"The text has %u characters, the line of the HP-71B takes %u more. Nothing was pasted.",i,nRoom);
		return;
	}
	SuspendDebugger();							// as OnStackPaste() does it
	bDbgAutoStateCtrl = FALSE;
	if (!WaitIdle()) snprintf(szWhy,nWhy,"The calculator is busy: nothing was pasted. Paste again when the cursor blinks.");
	else
	{
		CommandLine(szShown,sizeof(szShown));
		if (AtCommandLine() && !ProgramRuns() && strcmp(szShown,">") == 0) EnterLines(pText,szWhy,nWhy);
		else snprintf(szWhy,nWhy,"Several lines go into an empty command line only, and the HP-71B shows \"%s\". "
					  "Nothing was pasted.",szShown);
	}
	CpuRun();
	bDbgAutoStateCtrl = TRUE;
	ResumeDebugger();
	return;
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_LargeScreen_paste(JNIEnv *env, jclass cls, jstring text)
{
	PASTETEXT paste = { 0 };
	CHAR szWhy[MAX_WHY] = "";
	const jchar *units;
	int ok;

	if (!bDocumentAvail || !text || bLoading || (units = (*env)->GetStringChars(env,text,NULL)) == NULL) return;
	ok = PasteRead(units,(size_t) (*env)->GetStringLength(env,text),&paste,szWhy,sizeof(szWhy));
	(*env)->ReleaseStringChars(env,text,units);
	if (ok && paste.lines) PasteLines(&paste,szWhy,sizeof(szWhy));
	PasteFree(&paste);
	if (szWhy[0]) InfoMessage(szWhy);			// the last thing: the app saves the calculator now
}
