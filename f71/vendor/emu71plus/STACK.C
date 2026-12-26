/*
 *   stack.c
 *
 *   This file is part of Emu71
 *
 *   Copyright (C) 2010 Christoph Gieﬂelink
 *
 */
#include "pch.h"
#include "resource.h"
#include "Emu71.h"
#include "io.h"
#include "ops.h"

#define BitsOK		(1 << (1 - 0))			// display status bits
#define UpdOff		(1 << (4 - 4))
#define CurOff		(1 << (6 - 4))
#define KeyWait		(1 << (10 - 8))			// a text is shown until a key is pressed

#define flCALC		64						// CALC mode?

#define DSPSTA		0x2F475					// display status
#define FIRSTC		0x2F47C					// first character
#define	CURSOR		0x2F47E					// cursor position
#define	DSPBFS		0x2F480					// display buffer start
#define	DSPBFE		0x2F540					// display buffer end
#define	SYSFLG		0x2F6D9					// start of system flags

#define BLDDSP		0x01898

BOOL GetSystemFlag(INT nFlag)
{
	DWORD dwAddr;
	BYTE byMask,byFlag;

	_ASSERT(nFlag > 0);						// first flag is 1

	// calculate memory address and bit mask
	dwAddr = SYSFLG + (nFlag - 1) / 4;
	byMask = 1 << ((nFlag - 1) & 0x3);

	Npeek(&byFlag,dwAddr,sizeof(byFlag));
	return (byFlag & byMask) != 0;
}

static VOID DspRedraw(VOID)					// variables must be in system RAM
{
	CHIPSET *pOrgChipset = (CHIPSET *) malloc(sizeof(CHIPSET));
	if (pOrgChipset != NULL)
	{
		*pOrgChipset = Chipset;				// save original chipset

		// entry for =BLDDSP
		Chipset.P = 0;						// P=0
		Chipset.mode_dec = FALSE;			// hex mode
		Chipset.dd[SLAVE1].Ram[0x78] &= ~BitsOK; // display bits not ok

		Chipset.pc = BLDDSP;				// =BLDDSP entry
		rstkpush(0xFFFFF);					// return address for stopping

		while (Chipset.pc != 0xFFFFF)		// wait for stop address
		{
			EvalOpcode(FASTPTR(Chipset.pc));// execute opcode
		}

		// update display area of original chipset
		CopyMemory(pOrgChipset->dd[0].IORam, Chipset.dd[0].IORam, 0x60);
		CopyMemory(pOrgChipset->dd[1].IORam, Chipset.dd[1].IORam, 0x60);
		CopyMemory(pOrgChipset->dd[2].IORam, Chipset.dd[2].IORam, 0x60);

		Chipset = *pOrgChipset;				// restore original chipset
		free(pOrgChipset);
	}
	return;
}

//################
//#
//#    Stack routines
//#
//################

//
// ID_STACK_COPY
//
LRESULT OnStackCopy(VOID)					// copy data from stack
{
	BYTE   byBuffer[DSPBFE-DSPBFS];
	HANDLE hClipObj;
	LPBYTE lpbyData;
	DWORD  dwStart,dwStop,dwSize;
	UINT   i;

	_ASSERT(nState == SM_RUN);				// emulator must be in RUN state
	if (WaitForSleepState())				// wait for cpu SHUTDN then sleep state
	{
		InfoMessage(_T("The emulator is busy."));
		return 0;
	}

	_ASSERT(nState == SM_SLEEP);

	// fetch content of display buffer
	Npeek(byBuffer,DSPBFS,ARRAYSIZEOF(byBuffer));

	// pack the display buffer
	for (i = 0; i < ARRAYSIZEOF(byBuffer) / 2; ++i)
	{
		byBuffer[i] = (byBuffer[i*2+1] << 4) | byBuffer[i*2];
	}

	// skip heading spaces
	for (dwStart = 0; dwStart < ARRAYSIZEOF(byBuffer) / 2 && byBuffer[dwStart] == ' '; ++dwStart) { }

	// skip tailing 0
	for (dwStop = ARRAYSIZEOF(byBuffer) / 2 - 1; dwStop > 0 && byBuffer[dwStop] == 0; --dwStop) { }

	// skip tailing spaces
	for (; dwStop > 0 && byBuffer[dwStop] == ' '; --dwStop) { }

	byBuffer[dwStop+1] = 0;					// write EOS

	if (dwStart > dwStop)					// only spaces
	{
		dwStart = dwStop = 0;
	}

	// get string length of buffer
	dwSize = dwStop + 1 - dwStart;

	// memory allocation for clipboard data
	if ((hClipObj = GlobalAlloc(GMEM_MOVEABLE,dwSize + 1)) == NULL)
		goto error;

	if ((lpbyData = (LPBYTE) GlobalLock(hClipObj))) // lock memory
	{
		// copy data into clipboard buffer
		CopyMemory(lpbyData,&byBuffer[dwStart],dwSize + 1);

		GlobalUnlock(hClipObj);				// unlock memory

		if (OpenClipboard(hWnd))
		{
			if (EmptyClipboard())
				SetClipboardData(CF_TEXT,hClipObj);
			else
				GlobalFree(hClipObj);
			CloseClipboard();
		}
		else								// clipboard open failed
		{
			GlobalFree(hClipObj);
		}
	}

error:
	SwitchToState(SM_RUN);
	return 0;
}

// A program of the calculator executes: it runs, or it waits in an INPUT, a
// WAIT, or a PAUSE. That is PgmRun, the status bit 13 of the operating system
BOOL ProgramRuns(VOID)
{
	return (Chipset.ST[3] & 0x2) != 0;
}

// The calculator is on, and the cursor blinks in a line
static BOOL AtLine(VOID)
{
	BYTE byCtl = Chipset.dd[MASTER].IORam[DD1CTL & 0xFF];

	return (byCtl & DON) && (byCtl & WKE) && !(Read2(DSPSTA+4) & CurOff);
}

// Paste writes into the display buffer. That is right only while the calculator
// waits in a line with the cursor: the command line or an INPUT. A CPU at rest
// is not enough, it also rests in the middle of a command. ON is sent only to a
// calculator that is off, or that shows a text until a key is pressed: in a
// running command, a COPY to a drive for example, ON breaks it off.
// FALSE when the line does not come: then nothing was written.
static BOOL WaitForLine(VOID)
{
	DWORD dwRefTime = timeGetTime(), dwRest = 0;
	BOOL  bRest = FALSE, bKey = FALSE;

	while (timeGetTime() - dwRefTime < 1500L)
	{
		if (Chipset.Shutdn && !Chipset.SoftInt && !Chipset.bShutdnWake)
		{
			if (!bRest)
			{
				bRest = TRUE;
				dwRest = timeGetTime();
			}
			else if (timeGetTime() - dwRest >= 50)
			{
				BYTE byCtl = Chipset.dd[MASTER].IORam[DD1CTL & 0xFF];

				if (AtLine()) return TRUE;
				// DISP can leave KeyWait set while a program continues in WAIT.
				if (!bKey && !ProgramRuns() && (!(byCtl & DON) || (!(byCtl & WKE) && (Read2(DSPSTA+5) & KeyWait))))
				{
					KeyboardEvent(TRUE,0,0x8000);
					Sleep(dwWakeupDelay);
					KeyboardEvent(FALSE,0,0x8000);
					bKey = TRUE;
					bRest = FALSE;
					dwRefTime = timeGetTime();
				}
			}
		}
		else bRest = FALSE;
		Sleep(1);
	}
	return FALSE;
}

// Stop the CPU at a line with the cursor for Paste, Load Program or Export LIF.
// A key or an alarm may have started a command while the CPU was stopping.
BOOL SleepAtLine(VOID)
{
	if (!WaitForLine() || WaitForSleepState()) return FALSE;
	if (AtLine()) return TRUE;
	SwitchToState(SM_RUN);
	while (nState != nNextState) Sleep(0);
	return FALSE;
}

//
// ID_STACK_PASTE
//
LRESULT OnStackPaste(VOID)					// paste data to stack
{
	#if defined _UNICODE
		#define CF_TEXTFORMAT CF_UNICODETEXT
	#else
		#define CF_TEXTFORMAT CF_TEXT
	#endif

	HANDLE hClipObj;

	BOOL bSuccess = FALSE;

	// check if clipboard format is available
	if (!IsClipboardFormatAvailable(CF_TEXTFORMAT))
	{
		MessageBeep(MB_OK);					// error beep
		return 0;
	}

	SuspendDebugger();						// suspend debugger
	bDbgAutoStateCtrl = FALSE;				// disable automatic debugger state control

	_ASSERT(nState == SM_RUN);				// emulator must be in RUN state
	if (!SleepAtLine())
	{
		InfoMessage(_T("The calculator is busy: nothing was pasted. Paste again when the cursor blinks."));
		goto cancel;
	}

	_ASSERT(nState == SM_SLEEP);

	if (OpenClipboard(hWnd))
	{
		if ((hClipObj = GetClipboardData(CF_TEXTFORMAT)))
		{
			LPCTSTR lpstrClipdata;
			LPBYTE  lpbyData;

			if ((lpstrClipdata = (LPCTSTR) GlobalLock(hClipObj)))
			{
				DWORD dwCursor,dwStart;

				DWORD dwSize = lstrlen(lpstrClipdata);
				#if defined _UNICODE
					// the string has the size of the converted text, which a composed
					// character or a multibyte code page makes different from the source
					DWORD dwChars = dwSize;
					dwSize = WideCharToMultiByte(CP_ACP, WC_COMPOSITECHECK,
													 lpstrClipdata, dwChars, NULL, 0, NULL, NULL);
				#endif
				if ((lpbyData = (LPBYTE) malloc(dwSize * 2)))
				{
					BYTE   byDspSta[2];
					LPBYTE lpbySrc,lpbyDest;
					DWORD  dwLoop;

					#if defined _UNICODE
						// copy data UNICODE -> ASCII
						WideCharToMultiByte(CP_ACP, WC_COMPOSITECHECK,
											lpstrClipdata, dwChars,
											(LPSTR) lpbyData+dwSize, dwSize, NULL, NULL);
					#else
						// copy data
						memcpy(lpbyData+dwSize,lpstrClipdata,dwSize);
					#endif

					// unpack data
					lpbySrc = lpbyData+dwSize;
					lpbyDest = lpbyData;
					dwLoop = dwSize;
					while (dwLoop-- > 0)
					{
						BYTE byTwoNibs = *lpbySrc++;
						*lpbyDest++ = (BYTE) (byTwoNibs & 0xF);
						*lpbyDest++ = (BYTE) (byTwoNibs >> 4);
					}

					dwSize *= 2;			// size in nibbles

					// cursor position in display buffer
					dwCursor = Read2(CURSOR);

					// insert position in CMD mode
					dwStart = DSPBFS + 2 * dwCursor;

					// size until buffer end
					dwSize = MIN(dwSize,DSPBFE - dwStart);

					// fill display buffer with data
					Nwrite(lpbyData,dwStart,dwSize);

					// cursor position
					dwCursor = MIN(dwCursor + dwSize / 2,(DSPBFE - DSPBFS) / 2 - 1);
					Write2(CURSOR,(BYTE) dwCursor);

					// update display status to redraw display
					Npeek(byDspSta,DSPSTA+3,sizeof(byDspSta));
					byDspSta[0] &= ~(BitsOK);			// clear BitsOK bit
					byDspSta[1] &= ~(CurOff | UpdOff);	// clear CurOff and UpdOff bit
					Nwrite(byDspSta,DSPSTA+3,sizeof(byDspSta));

					free(lpbyData);
				}

				GlobalUnlock(hClipObj);
			}
		}
		CloseClipboard();
	}

	SwitchToState(SM_RUN);					// run state
	while (nState!=nNextState) Sleep(0);
	_ASSERT(nState == SM_RUN);

	if (bSuccess == FALSE)					// data not copied
		goto cancel;

cancel:
	bDbgAutoStateCtrl = TRUE;				// enable automatic debugger state control
	ResumeDebugger();
	return 0;
	#undef CF_TEXTFORMAT
}
