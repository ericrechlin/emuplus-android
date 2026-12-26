/*
 *   loadprog.c
 *
 *   This file is part of Emu71
 *
 *   File, Load Program, and files dropped on the window, for Emu71+
 *
 *   Free software, under the terms of the GNU General Public License as
 *   published by the Free Software Foundation: version 2 of the License, or
 *   (at your option) any later version.  It comes without any warranty.
 */
#include "pch.h"
#include "resource.h"
#include "Emu71.h"
#include "io.h"
#include "ops.h"								// rstkpush()
#include "OPCODES.H"							// PCHANGED, FASTPTR
#include "kml.h"								// KmlTrace()
#include "HPILDISK.H"
#include "debugger.h"						// DBG_OFF
#include "HP71FILE.H"
#include "IMGFILE.H"
#include "LOADPROG.H"
#ifdef EMUPLUS_PORT_WEB
#include "emu-web-loadprog.h"
#endif

//################
//#
//#    Where the operating system of the HP-71B keeps what this needs
//#
//################

#define A_DSPVARS		0x2F471				// the memory of the display driver: WINDST to DSPMSK
#define A_DSPSTA		0x2F475				// the display status
#define A_CURSOR		0x2F47E				// the cursor: where it stands in the display buffer
#define A_DSPBFS		0x2F480				// the display buffer: 96 characters of two nibbles
#define A_DSPBFE		0x2F540
#define A_MAINST		0x2F558				// the files in the main memory: the first one
#define A_MAINEN		0x2F571				// and what is behind the end marker after the last one
#define A_RAMEND		0x2F5B2
#define N_DSPVARS		(A_MAINST - A_DSPVARS)

#define flCALC			64					// system flag: CALC mode
#define BitsOK			(1 << (1 - 0))		// display status bits, as STACK.C has them
#define UpdOff			(1 << (4 - 4))
#define CurOff			(1 << (6 - 4))

#define ROM_CREATF		0x084C1				// the operating system makes a file in the main memory: C its nibbles
#define ROM_LEXBF		0x10DDF				// it takes a LEX file that came into the main memory
#define TYPE_LEX		0xE208				// a LEX file, as the calculator keeps its type in the RAM
#define CREATF_NOROOM	0x18				// what CREATF says in C with carry set when the memory is too small

// How the two routines begin in the ROM of the HP-71B: a nibble each, the low
// one of a byte first, as the memory of the calculator has them
static const BYTE aCreatf[16] = { 0xA,0xC,0x3,0x1,0x0,0x8,0xA,0xC,0xB,0xB,0x4,0x6,0x4,0xA,0x0,0xA };
static const BYTE aLexbf[10]  = { 0xA,0xF,0x2,0x1,0x0,0xC,0xD,0x1,0x2,0x0 };

#define ROW_ON			0					// the keys of the calculator: their row (out) and column (in)
#define COL_ON			0x8000				// ON: the ATTN key, when the calculator is off
#define ROW_ATTN		0					// ATTN: the ON line and the first column of the first row
#define COL_ATTN		0x8001
#define ROW_ENDLINE		1
#define COL_ENDLINE		0x0200

#define N_DSPCHARS		96					// characters of the display line
#define MAX_RAMFILES	256					// files the main memory may hold for this to touch it
#define MAX_WHY			512					// characters of why something did not work
#define REPORT_MAX		8192				// characters of what a load has to say
#define OPENFILES_MAX	65536				// characters of the buffer of the file dialog
#define LOAD_TIMEOUT	15000				// ms the calculator may work on a key

// How the messages name the menu items, as EMU71.C names File,New
#ifdef EMUPLUS_PORT_WEB
#ifdef EMUPLUS_PORT_WEB
#define MENU_OPEN		"Stack/Files tab"			// the page has no menus: its tabs and dialogs do
#define MENU_PORTCFG	"Ports dialog"
#define MENU_DRIVES		"HP-IL tab"
#define UI_ITEM		""
#else
#define MENU_OPEN		"File,Open"
#define MENU_PORTCFG	"Edit,Port Configuration"
#define MENU_DRIVES		"Edit,HP-IL Drives"
#define UI_ITEM		" menu item"
#endif
#else
#define MENU_OPEN		"File,Open"
#define MENU_PORTCFG	"Edit,Port Configuration"
#define MENU_DRIVES		"Edit,HP-IL Drives"
#endif
#define MENU_LOADPROG	"File,Load Program"
#define T_MENU_NEW		_T("File,New")
#define T_MENU_OPEN		_T("File,Open")

//################
//#
//#    The state of a load
//#
//################

typedef struct
{
	DWORD addr;								// in the memory of the calculator
	DWORD type;								// 0xE208, 0xE214, ...
	DWORD span;								// nibbles of the file, its header included
	BYTE  flags;							// 1 SECURE, 2 PRIVATE
	CHAR  name[HP71_NAME + 1];
} RAMFILE;

static BOOL bLoading = FALSE;				// a load is on its way: no second one
static BOOL bCancelLoad = FALSE;			// Cancel in the dialog of a text: stop behind the line on its way
#ifdef EMUPLUS_PORT_ANDROID
// Paste looks at the characters as they are
#define GetClipboardData(f) AndroidClipboardData(f)
// the Cancel of the dialog of a text on its way (Java side): the line on its way still goes in
VOID AndroidLoadCancel(VOID)
{
	bCancelLoad = TRUE;
}
// the window and the engine go away: nothing more is waited for
static volatile BOOL bAbandonLoad = FALSE;
VOID AndroidLoadAbandon(BOOL bAbandon)
{
	bAbandonLoad = bAbandon;
	if (bAbandon) bCancelLoad = TRUE;
}
#endif
static HWND hProgress = NULL;				// that dialog
static CHAR szProgressName[32];			// the file its lines go into, or "The pasted text"
static UINT nProgressLines = 0;				// how many it has
static UINT nTaken = 0;						// the files that went into the main memory
static BOOL bFault = FALSE;					// a file did not work out
static CHAR szReport[REPORT_MAX];			// what became of the files, as narrow text

// A load is on its way, or the lines of a Paste: the calculator must stay the one
// they began with
BOOL LoadOnItsWay(VOID)
{
	return bLoading;
}

//################
//#
//#    Text
//#
//################

// Narrow text into the text of the windows (TCHAR)
static VOID TextFromAnsi(LPCSTR szSrc,LPTSTR szDst,UINT nDst)
{
	#if defined _UNICODE
		MultiByteToWideChar(CP_ACP,0,szSrc,-1,szDst,(INT) nDst);
	#else
		lstrcpyn(szDst,szSrc,(INT) nDst);
	#endif
	szDst[nDst - 1] = 0;
	return;
}

// The text of the windows into narrow text, as the code page of Windows has it
static VOID AnsiFromText(LPCTSTR szSrc,LPSTR szDst,UINT nDst)
{
	#if defined _UNICODE
		WideCharToMultiByte(CP_ACP,0,szSrc,-1,szDst,(INT) nDst,NULL,NULL);
	#else
		lstrcpyn(szDst,szSrc,(INT) nDst);
	#endif
	szDst[nDst - 1] = 0;
	return;
}

// The name of a file without its path, as narrow text
static VOID BaseName(LPCTSTR szFile,LPSTR szName,UINT nName)
{
	LPCTSTR p, start = szFile;

	for (p = szFile; *p != 0; ++p)
	{
		if (*p == _T('\\') || *p == _T('/') || *p == _T(':')) start = p + 1;
	}
	AnsiFromText(start,szName,nName);
	return;
}

// A line of what became of the files
#ifdef _MSC_VER
static VOID __cdecl Report(
#else
static VOID Report(
#endif
	LPCSTR szFormat,...)
{
	UINT n = (UINT) strlen(szReport);
	va_list args;

	if (n + 1 >= sizeof(szReport)) return;
	va_start(args,szFormat);
	_vsnprintf(szReport + n,sizeof(szReport) - n - 1,szFormat,args);
	va_end(args);
	szReport[sizeof(szReport) - 1] = 0;
	return;
}

// The end of a plural in a message: "1 file", "2 files"
static LPCSTR Plural(size_t n)
{
	return n == 1 ? "" : "s";
}

// Why HP71FILE.H could not use a file, in the words of a user
static LPCSTR FaultText(const HP71FILE *pFile)
{
	static CHAR szText[128];

	switch (pFile->fault)
	{
	case HP71_FAULT_TYPE:
		return "its file type is not one the HP-71B uses";
	case HP71_FAULT_NAME:
		return "its name is not a valid HP-71B file name";
	case HP71_FAULT_LENGTH:
		return "it is shorter than the length its header gives";
	case HP71_FAULT_SIZE:
		return "it is larger than an HP-71B file can be";
	case HP71_FAULT_DUMP:
		if (pFile->row == 0) return "it is not a complete hex dump of a file";
		sprintf(szText,"row %lu of its hex dump has an error",(unsigned long) pFile->row);
		return szText;
	case HP71_FAULT_SOURCE:
		sprintf(szText,"line %lu does not begin with a line number",(unsigned long) pFile->line);
		return szText;
	case HP71_FAULT_LONG:
		sprintf(szText,"line %lu is longer than the %u characters the HP-71B allows in a line",
				(unsigned long) pFile->line,(unsigned) HP71_LINE);
		return szText;
	default:
		break;
	}
	return "it is not an HP-71B program, LEX file, hex dump or LIF disk";
}

//################
//#
//#    The CPU and the display of the calculator
//#
//################

static VOID PumpProgress(VOID);

// The calculator works on what it got and comes to rest: SHUTDN, and it
// stays there. A SHUTDN on the way, with an interrupt still pending, does not
// count: the CPU passes it without resting. SM_SLEEP at the end, FALSE when
// the calculator did not rest in LOAD_TIMEOUT
static BOOL WaitIdle(VOID)
{
	DWORD t = GetTickCount(), rest = 0;

	while (GetTickCount() - t < LOAD_TIMEOUT)
	{
#ifdef EMUPLUS_PORT_ANDROID
		if (bAbandonLoad) return FALSE;
#endif
		PumpProgress();
		if (Chipset.Shutdn && !Chipset.SoftInt && !Chipset.bShutdnWake)
		{
			if (rest == 0) rest = GetTickCount();
			else if (GetTickCount() - rest >= 50) return !WaitForSleepState();
		}
		else rest = 0;
		Sleep(5);
	}
	return FALSE;
}

// The calculator comes to rest in SHUTDN and the thread of the CPU waits in
// SM_SLEEP: from here its memory is read and written. FALSE when it does not.
// A calculator that is off is switched on first, as the Paste command does it.
static BOOL CpuSleep(VOID)
{
	if (nState == SM_SLEEP) return TRUE;
	if (nState != SM_RUN) return FALSE;
	if (!(Chipset.dd[MASTER].IORam[DD1CTL & 0xFF] & WKE))
	{
		KeyboardEvent(TRUE,ROW_ON,COL_ON);
		Sleep(dwWakeupDelay);
		KeyboardEvent(FALSE,ROW_ON,COL_ON);
		if (!(Chipset.dd[MASTER].IORam[DD1CTL & 0xFF] & WKE)) return FALSE;
	}
	return WaitIdle();
}

// The thread of the CPU runs again
static VOID CpuRun(VOID)
{
	if (nState == SM_SLEEP)
	{
		SwitchToState(SM_RUN);
		while (nState != nNextState) Sleep(0);
	}
	return;
}

// The calculator shows its empty command line
static BOOL AtCommandLine(VOID)
{
	return Read2(A_CURSOR) == 1 && Read2(A_DSPBFS) == '>';
}

// What stands in the command line, up to its last character that is not blank
static VOID CommandLine(LPSTR szText,UINT nText)
{
	DWORD i;
	BYTE byChar;

	for (i = 0; i < N_DSPCHARS - 1 && i + 1 < nText; ++i)
	{
		byChar = Read2(A_DSPBFS + 2 * i);
		szText[i] = (CHAR) (byChar >= 33 && byChar <= 126 ? byChar : ' ');
	}
	szText[i] = 0;
	for (; i > 0 && szText[i - 1] == ' '; --i) { }
	szText[i] = 0;
	return;
}

// A program of the calculator executes: it runs, or it waits in an INPUT, a
// WAIT, or a PAUSE. That is PgmRun, the status bit 13 of the operating system
static BOOL ProgramRuns(VOID)
{
	return (Chipset.ST[3] & 0x2) != 0;
}

// The files of the chain in the main memory, from the first one to the end
// marker behind the last. FALSE when that is not what the operating system
// makes of its files, or when there are more than nMax
static BOOL MainFiles(RAMFILE *aRam,UINT nMax,UINT *pnRam)
{
	DWORD addr = Read5(A_MAINST), end = Read5(A_MAINEN), ramEnd = Read5(A_RAMEND), total;
	UINT n = 0;

	// MAIN can extend into port RAM. The firmware supplies the actual upper limit.
	if (addr <= A_RAMEND || addr + 2 > end || end > ramEnd) return FALSE;
	while (Read2(addr) != 0)
	{
		BYTE aNib[HP71_HEADER];
		UINT i;

		if (n == nMax) return FALSE;
		Npeek(aNib,addr,ARRAYSIZEOF(aNib));
		total = 0x20 + Npack(aNib + 0x20,5);	// the header says at its +20h how far the next file is from there
		if (total < HP71_HEADER || addr + total + 2 > end) return FALSE;
		aRam[n].addr = addr;
		aRam[n].type = Npack(aNib + 0x10,4);
		aRam[n].span = total;
		aRam[n].flags = aNib[0x14];
		for (i = 0; i < HP71_NAME; ++i)
		{
			BYTE byChar = (BYTE) (aNib[2 * i] | (aNib[2 * i + 1] << 4));

			aRam[n].name[i] = (CHAR) (byChar >= 33 && byChar <= 126 ? byChar : 0);
		}
		aRam[n].name[HP71_NAME] = 0;
		for (i = HP71_NAME; i > 0 && aRam[n].name[i - 1] == 0; --i) { }
		aRam[n].name[i] = 0;					// the blanks at the end are no part of the name
		++n;
		addr += total;
	}
	// the end marker: two nibbles of zero right before what MAINEN says
	if (addr + 2 + 0x20 <= end) return FALSE;
	*pnRam = n;
	return TRUE;
}

// The file of the chain with this name, NULL when there is none
static const RAMFILE *FindRam(const RAMFILE *aRam,UINT nRam,LPCSTR szName)
{
	UINT i;

	for (i = 0; i < nRam; ++i)
	{
		if (strcmp(aRam[i].name,szName) == 0) return &aRam[i];
	}
	return NULL;
}

//################
//#
//#    The dialog of a text on its way
//#
//################

// The messages of the thread are handled while the calculator works on a line,
// so that the dialog repaints and takes Cancel. The keys are the dialog's:
// Esc is Cancel. The window of the calculator is disabled meanwhile: it takes
// no key and no click
static VOID PumpProgress(VOID)
{
#ifdef EMUPLUS_PORT_WEB
	return;								// the page takes Cancel with emuLoadCancel()
#else
	MSG msg;

	if (hProgress == NULL) return;
	while (PeekMessage(&msg,NULL,0,0,PM_REMOVE))
	{
		if (msg.message >= WM_KEYFIRST && msg.message <= WM_KEYLAST && IsDialogMessage(hProgress,&msg)) continue;
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}
	return;
#endif
}

#ifndef EMUPLUS_PORT_WEB
static INT_PTR CALLBACK ProgressProc(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam)
{
	(void) lParam;
	switch (uMsg)
	{
	case WM_COMMAND:
		if (LOWORD(wParam) == IDCANCEL)
		{
			bCancelLoad = TRUE;				// the line on its way still goes in
			KmlTrace("LoadProgram: Cancel in the dialog of the text");
			SetDlgItemTextA(hDlg,IDC_LOADPROGRAM_TEXT,"Stopping behind the line on its way.");
			EnableWindow((HWND) lParam,FALSE);
			return TRUE;
		}
		break;
	case WM_CLOSE:
		bCancelLoad = TRUE;					// the X of the title bar is Cancel
		return TRUE;
	default:
		break;
	}
	return FALSE;
}
#endif

static VOID ProgressStep(UINT nLine)
{
	CHAR szText[96];

	if (hProgress == NULL) return;
#ifdef EMUPLUS_PORT_WEB
	LoadHostStep(nLine);
#else
	sprintf(szText,"%s goes into the HP-71B.\nLine %lu of %lu.",szProgressName,
			(unsigned long) nLine,(unsigned long) nProgressLines);
	SetDlgItemTextA(hProgress,IDC_LOADPROGRAM_TEXT,szText);
#endif
	return;
}

// The lines of szName go into the calculator: the dialog says how far they are
static VOID ProgressBegin(LPCSTR szName,UINT nLines)
{
	bCancelLoad = FALSE;
	strcpy(szProgressName,szName);
	nProgressLines = nLines;
#ifdef EMUPLUS_PORT_WEB
	hProgress = (HWND) 1;						// the dialog of the page
	LoadHostBegin(szName,nLines);
#else
	hProgress = CreateDialog(hApp,MAKEINTRESOURCE(IDD_LOADPROGRAM),hWnd,ProgressProc);
	if (hProgress == NULL) return;			// without the dialog the lines go in all the same
	EnableWindow(hWnd,FALSE);				// the calculator takes no key of the PC meanwhile
	ProgressStep(0);
	ShowWindow(hProgress,SW_SHOW);
#endif
	return;
}

static VOID ProgressEnd(VOID)
{
	if (hProgress == NULL) return;
#ifdef EMUPLUS_PORT_WEB
	hProgress = NULL;
	LoadHostEnd();
#else
	EnableWindow(hWnd,TRUE);
	DestroyWindow(hProgress);
	hProgress = NULL;
#endif
	return;
}

// A question before anything is changed: No is the answer of a user who just
// presses Enter. The clock of the calculator goes on while the question is up.
static BOOL Ask(LPCSTR szQuestion)
{
	TCHAR szText[MAX_WHY];
	BOOL bAsleep = nState == SM_SLEEP, bYes;

	if (bAsleep) CpuRun();
#ifdef EMUPLUS_PORT_WEB
	bYes = LoadHostAsk(szQuestion);			// the page asks; No until it says Yes
#else
	TextFromAnsi(szQuestion,szText,ARRAYSIZEOF(szText));
	bYes = AppMessageBox(hWnd,szText,szTitle,MB_APPLMODAL|MB_YESNO|MB_DEFBUTTON2|MB_ICONQUESTION|MB_SETFOREGROUND) == IDYES;
#endif
	if (bAsleep) (VOID) CpuSleep();
	return bYes;
}

//################
//#
//#    Keys: lines and commands go into the calculator as a user types them
//#
//################

// A line goes into the display buffer at the cursor, as the Paste command of
// STACK.C puts one there: the calculator takes it from there as if it was
// keyed in. What stood behind it in the line is blanked: the calculator
// takes a line up to its last character, not up to the cursor
static VOID PasteLine(LPCSTR szLine)
{
	BYTE aNib[2 * N_DSPCHARS], aBlank[2 * (N_DSPCHARS - 1)], aSta[2];
	DWORD dwCursor, dwSize, dwStart;
	UINT i, n;

	n = (UINT) strlen(szLine);
	if (n > N_DSPCHARS - 1) n = N_DSPCHARS - 1;
	for (i = 0; i < n; ++i)
	{
		aNib[2 * i] = (BYTE) (szLine[i] & 15);
		aNib[2 * i + 1] = (BYTE) ((szLine[i] >> 4) & 15);
	}
	dwSize = 2 * n;
	dwCursor = Read2(A_CURSOR);
	dwStart = A_DSPBFS + 2 * dwCursor;
	if ((INT) (A_DSPBFE - dwStart) < (INT) dwSize) dwSize = A_DSPBFE - dwStart;
	Nwrite(aNib,dwStart,dwSize);
	for (i = 0; i < sizeof(aBlank); i += 2)
	{
		aBlank[i] = 0;						// a blank: 20h, the low nibble first
		aBlank[i + 1] = 2;
	}
	if (dwStart + dwSize < A_DSPBFE - 2) Nwrite(aBlank,dwStart + dwSize,A_DSPBFE - 2 - dwStart - dwSize);
	dwCursor = MIN(dwCursor + dwSize / 2,N_DSPCHARS - 1);
	Write2(A_CURSOR,(BYTE) dwCursor);

	// the display is built again from the buffer
	Npeek(aSta,A_DSPSTA + 3,sizeof(aSta));
	aSta[0] &= ~BitsOK;
	aSta[1] &= ~(CurOff | UpdOff);
	Nwrite(aSta,A_DSPSTA + 3,sizeof(aSta));
	return;
}

// Presses a key of the calculator until it wakes up on it, lets it go at
// once, and waits until the calculator came to rest again: SM_SLEEP at the
// end, or szWhy says what it shows instead. The key goes up before the wait:
// the operating system waits for a key to be up before it rests
static BOOL TapKey(UINT uRow,UINT uCol,LPSTR szWhy,UINT nWhy)
{
	CHAR szText[N_DSPCHARS + 1];
	DWORD t, dwCycles;
	UINT attempt;
	BOOL bWoke = FALSE;

	for (attempt = 0; attempt < 4 && !bWoke; ++attempt)
	{
		dwCycles = (DWORD) (Chipset.cycles & 0xFFFFFFFF);
		KeyboardEvent(TRUE,uRow,uCol);			// the key stays down for dwKeyMinDelay
		t = GetTickCount();
		// the calculator has to wake up on it: its cycle counter runs then
		while ((DWORD) (Chipset.cycles & 0xFFFFFFFF) == dwCycles && GetTickCount() - t < 250)
		{
			PumpProgress();
			Sleep(1);
		}
		bWoke = (DWORD) (Chipset.cycles & 0xFFFFFFFF) != dwCycles;
		KeyboardEvent(FALSE,uRow,uCol);			// up, whether it woke or not
		if (!bWoke) Sleep(20);					// it did not: down again
	}
	if (!bWoke)
	{
		lstrcpynA(szWhy,"the HP-71B did not wake up when a key was pressed",nWhy);
		return FALSE;
	}
	if (!WaitIdle())
	{
		CommandLine(szText,sizeof(szText));
		sprintf(szWhy,"the HP-71B did not become idle again: it shows \"%s\"",szText);
		return FALSE;
	}
	return TRUE;
}

// TRUE when the display shows szLine behind the prompt, as it was pasted
static BOOL LineShown(LPCSTR szLine)
{
	UINT i, n = (UINT) strlen(szLine);

	for (i = 0; i < n; ++i)
	{
		if (Read2(A_DSPBFS + 2 * (i + 1)) != (BYTE) szLine[i]) return FALSE;
	}
	return TRUE;
}

// The command line goes into the calculator with END LINE. TRUE when the
// calculator shows its empty command line again. FALSE with what it keeps on
// showing: a line it would not take, with the cursor where the error is.
// SM_SLEEP before and after.
static BOOL EndLine(LPCSTR szLine,LPSTR szWhy,UINT nWhy)
{
	CHAR szText[N_DSPCHARS + 1];
	UINT attempt, n = (UINT) strlen(szLine);

	for (attempt = 0; attempt < 3; ++attempt)
	{
		CpuRun();
		if (!TapKey(ROW_ENDLINE,COL_ENDLINE,szWhy,nWhy)) return FALSE;
		if (AtCommandLine()) return TRUE;
		// behind a line of 95 characters the cursor stands on the last place of the display
		if (Read2(A_CURSOR) != MIN(n + 1,N_DSPCHARS - 1) || !LineShown(szLine)) break;	// the calculator worked on the line: it shows where the error is
	}
	CommandLine(szText,sizeof(szText));
	sprintf(szWhy,"it shows \"%s\"",szText);
	return FALSE;
}

// A command keyed into the calculator as a user would, ATTN first: the
// calculator is at its command line, with nothing shifted, when it begins.
// SM_SLEEP before and after.
static BOOL KeyCommand(LPCSTR szCmd,LPSTR szWhy,UINT nWhy)
{
	CHAR szText[N_DSPCHARS + 1];

	CpuRun();
	if (!TapKey(ROW_ATTN,COL_ATTN,szWhy,nWhy)) return FALSE;
	if (!AtCommandLine())
	{
		CommandLine(szText,sizeof(szText));
		sprintf(szWhy,"its command line is not empty: \"%s\"",szText);
		return FALSE;
	}
	PasteLine(szCmd);
	return EndLine(szCmd,szWhy,nWhy);
}

// PURGE "NAME", keyed in: the file is gone from the main memory. FALSE with
// what the calculator shows when it is not.
static BOOL PurgeRam(LPCSTR szName,LPSTR szWhy,UINT nWhy)
{
	RAMFILE aRam[MAX_RAMFILES];
	CHAR szCmd[HP71_NAME + 16];
	UINT nRam;

	sprintf(szCmd,"PURGE \"%s\"",szName);
	if (!KeyCommand(szCmd,szWhy,nWhy)) return FALSE;
	if (!MainFiles(aRam,ARRAYSIZEOF(aRam),&nRam) || FindRam(aRam,nRam,szName) != NULL)
	{
		sprintf(szWhy,"the HP-71B did not purge %s",szName);
		return FALSE;
	}
	return TRUE;
}

// EDIT "NAME": the calculator makes the file NAME, a BASIC program, and shows
// it as the catalog would, waiting for a key. ATTN brings the command line
// back, with NAME as the file the calculator works on. FALSE with szWhy.
// SM_SLEEP before and after.
static BOOL EditFile(LPCSTR szName,LPSTR szWhy,UINT nWhy)
{
	RAMFILE aRam[MAX_RAMFILES];
	CHAR szCmd[HP71_NAME + 16], szText[N_DSPCHARS + 1];
	UINT nRam, attempt;

	if (!AtCommandLine())
	{
		CommandLine(szText,sizeof(szText));
		sprintf(szWhy,"its command line is not empty: \"%s\"",szText);
		return FALSE;
	}
	sprintf(szCmd,"EDIT \"%s\"",szName);
	PasteLine(szCmd);
	// END LINE here does not bring the empty command line back, but the line
	// of the new file as the catalog shows it, and a wait for a key
	CpuRun();
	if (!TapKey(ROW_ENDLINE,COL_ENDLINE,szWhy,nWhy)) return FALSE;
	for (attempt = 0; attempt < 3 && !AtCommandLine(); ++attempt)
	{
		CpuRun();
		if (!TapKey(ROW_ATTN,COL_ATTN,szWhy,nWhy)) return FALSE;
	}
	if (!AtCommandLine())
	{
		CommandLine(szText,sizeof(szText));
		sprintf(szWhy,"it shows \"%s\"",szText);
		return FALSE;
	}
	if (!MainFiles(aRam,ARRAYSIZEOF(aRam),&nRam) || FindRam(aRam,nRam,szName) == NULL)
	{
		sprintf(szWhy,"the HP-71B did not create the file %s",szName);
		return FALSE;
	}
	return TRUE;
}

//################
//#
//#    Routines of the operating system, called from here
//#
//################

// One tick of the hardware timers (1/512 s), as TimeProc() in TIMER.C makes them go
static VOID TimerTick(VOID)
{
	UINT i;
	DWORD dwAddr;

	for (i = 0; i < ARRAYSIZEOF(Chipset.dd); ++i)
	{
		BYTE byDecr = 1;

		for (dwAddr = TIMER1 & 0xFF; dwAddr < (DCONTR & 0xFF); ++dwAddr)
		{
			Chipset.dd[i].IORam[dwAddr] -= byDecr;
			if (Chipset.dd[i].IORam[dwAddr] <= 0x0F) byDecr = 0;
			else Chipset.dd[i].IORam[dwAddr] &= 0x0F;
		}
	}
	return;
}

// Calls a routine of the operating system from the thread of the window, while
// the thread of the CPU waits in SM_SLEEP. The routine runs with the return
// stack to itself and the interrupts off, the hardware timers go as TimeProc()
// makes them go, and it ends in the SHUTDN the CPU waits in. What the routine
// wrote in the RAM stays, everything else is as it was; after a failure so is
// the RAM. FALSE with szWhy when it did not return.
static BOOL RomCall(DWORD entry,DWORD *pdwR1,BOOL *pbCarry,DWORD *pdwCode,LPSTR szWhy,UINT nWhy)
{
	CHIPSET *pSave = (CHIPSET *) malloc(sizeof(*pSave));
	DWORD idlePc, lastTick, period = 32 * T2CYCLES, n = 0;
	BYTE aOp[3];
	BOOL bOK = TRUE, bCarry;
	UINT i;

	if (pSave == NULL)
	{
		lstrcpynA(szWhy,"out of memory",nWhy);
		return FALSE;
	}
	*pSave = Chipset;
	idlePc = Chipset.pc;						// the CPU waits in SHUTDN, three nibbles back
	Npeek(aOp,idlePc - 3,ARRAYSIZEOF(aOp));
	if (!Chipset.Shutdn || aOp[0] != 8 || aOp[1] != 0 || aOp[2] != 7)
	{
		sprintf(szWhy,"the HP-71B CPU is not waiting for a key (pc %05lX, %X%X%X before it)",
				(unsigned long) idlePc,aOp[0],aOp[1],aOp[2]);
		free(pSave);
		return FALSE;
	}
	ZeroMemory(Chipset.rstk,sizeof(Chipset.rstk));
	Chipset.rstkp = 0;
	rstkpush(idlePc - 3);						// where it returns to
	Chipset.pc = entry;
	Chipset.P = 0;
	Chipset.mode_dec = FALSE;
	Chipset.carry = FALSE;
	Chipset.inte = FALSE;
	Chipset.intd = FALSE;
	Chipset.SoftInt = FALSE;
	Chipset.Shutdn = FALSE;
	Chipset.bShutdnWake = FALSE;
	lastTick = (DWORD) Chipset.cycles;
	while (Chipset.pc != idlePc - 3 && Chipset.pc != idlePc)
	{
		if (Chipset.Shutdn)
		{
			sprintf(szWhy,"an HP-71B operating system routine went to sleep at %05lX",
					(unsigned long) Chipset.pc);
			bOK = FALSE;
			break;
		}
		if (++n > 50000000)
		{
			lstrcpynA(szWhy,"an HP-71B operating system routine did not return",nWhy);
			bOK = FALSE;
			break;
		}
		PCHANGED;
		EvalOpcode(FASTPTR(Chipset.pc));
		if ((DWORD) Chipset.cycles - lastTick >= period)
		{
			lastTick += period;
			TimerTick();
		}
	}
	bCarry = Chipset.carry;
	if (pdwR1 != NULL) *pdwR1 = Npack(Chipset.R1,5);
	if (pdwCode != NULL) *pdwCode = Npack(Chipset.C,4);
	if (bOK)
	{
		// the RAM as the routine left it
		for (i = 0; i < ARRAYSIZEOF(Chipset.dd); ++i) CopyMemory(pSave->dd[i].Ram,Chipset.dd[i].Ram,sizeof(Chipset.dd[0].Ram));
		for (i = 0; i < ARRAYSIZEOF(Chipset.ir); ++i) CopyMemory(pSave->ir[i].Ram,Chipset.ir[i].Ram,sizeof(Chipset.ir[0].Ram));
	}
	Chipset = *pSave;
	free(pSave);
	if (pbCarry != NULL) *pbCarry = bCarry;
	return bOK;
}

//################
//#
//#    A file goes into the main memory
//#
//################

// The calculator as it is before a file is purged or made, to put it back
// when that does not work out: the chipset with the built-in RAM, and behind
// it the RAM of the modules, which is main memory as well when it is
// configured so
typedef struct
{
	CHIPSET sChipset;
	BYTE    abyRam[1];						// the RAM modules, one after another
} SNAPSHOT;

static SNAPSHOT *TakeSnapshot(VOID)
{
	SNAPSHOT *pSnap;
	PPORTDATA psData;
	DWORD dwSize = 0;
	UINT i;

	for (i = 0; i < ARRAYSIZEOF(psExtPortData); ++i)
		for (psData = psExtPortData[i]; psData != NULL; psData = psData->pNext)
			if (psData->sInfo.nType == TYPE_RAM && psData->pbyData != NULL)
				dwSize += psData->sInfo.dwSize;
	if ((pSnap = (SNAPSHOT *) malloc(sizeof(*pSnap) + dwSize)) == NULL) return NULL;
	pSnap->sChipset = Chipset;
	dwSize = 0;
	for (i = 0; i < ARRAYSIZEOF(psExtPortData); ++i)
		for (psData = psExtPortData[i]; psData != NULL; psData = psData->pNext)
			if (psData->sInfo.nType == TYPE_RAM && psData->pbyData != NULL)
			{
				CopyMemory(pSnap->abyRam + dwSize,psData->pbyData,psData->sInfo.dwSize);
				dwSize += psData->sInfo.dwSize;
			}
	return pSnap;
}

static VOID PutBack(const SNAPSHOT *pSnap)
{
	PPORTDATA psData;
	DWORD dwSize = 0;
	UINT i;

	Chipset = pSnap->sChipset;
	for (i = 0; i < ARRAYSIZEOF(psExtPortData); ++i)
		for (psData = psExtPortData[i]; psData != NULL; psData = psData->pNext)
			if (psData->sInfo.nType == TYPE_RAM && psData->pbyData != NULL)
			{
				CopyMemory(psData->pbyData,pSnap->abyRam + dwSize,psData->sInfo.dwSize);
				dwSize += psData->sInfo.dwSize;
			}
	return;
}

// The file as HP71FILE.H describes it, with its nibbles, goes into the main
// memory. CREATF makes room for it as the operating system does for a COPY: it
// moves what is in the way and keeps its pointers right. FALSE with szWhy: then
// the memory is as it was. *pbNoRoom: there was not enough memory for it.
// *pdwStart: where the file is.
static BOOL PutInMemory(const HP71FILE *pFile,BOOL *pbNoRoom,DWORD *pdwStart,LPSTR szWhy,UINT nWhy)
{
	SNAPSHOT *pBefore = TakeSnapshot();
	RAMFILE aRam[MAX_RAMFILES];
	BYTE aHdr[HP71_HEADER], aDsp[N_DSPVARS];
	DWORD dwStart, dwCode;
	BOOL bCarry, bOK = FALSE;
	UINT i, nRam;

	*pbNoRoom = FALSE;
	if (pBefore == NULL)
	{
		lstrcpynA(szWhy,"out of memory",nWhy);
		return FALSE;
	}
	// CREATF takes the size in five nibbles. A larger file would get the room
	// of what is left of its size, and its body would then be written over
	// everything else in the memory, the RAM modules included
	if (pFile->body > 0xFFFFFu - HP71_HEADER)
	{
		lstrcpynA(szWhy,"it is larger than a file of the HP-71B can be",nWhy);
		free(pBefore);
		return FALSE;
	}

	// the header of 37 nibbles as a file has it in the RAM. CREATF stamps the
	// time and the date and closes the chain: the name, the type, the flags and
	// the copy code are written here, as the operating system writes them
	ZeroMemory(aHdr,sizeof(aHdr));
	for (i = 0; i < HP71_NAME; ++i)
	{
		BYTE byChar = pFile->name[i] != 0 ? (BYTE) pFile->name[i] : ' ';

		aHdr[2 * i] = (BYTE) (byChar & 15);	// the low nibble of a character first
		aHdr[2 * i + 1] = (BYTE) (byChar >> 4);
	}
	Nunpack(aHdr + 0x10,pFile->baseType,4);
	aHdr[0x14] = (BYTE) pFile->flags;
	aHdr[0x15] = (BYTE) pFile->copyCode;

	Nunpack(Chipset.C,HP71_HEADER + pFile->body,5);
	if (!RomCall(ROM_CREATF,&dwStart,&bCarry,&dwCode,szWhy,nWhy)) goto fail;
	if (bCarry)
	{
		*pbNoRoom = dwCode == CREATF_NOROOM;
		if (*pbNoRoom) lstrcpynA(szWhy,"there is not enough memory left in the HP-71B for it",nWhy);
		else sprintf(szWhy,"the HP-71B could not make room for it (error %02lX)",(unsigned long) dwCode);
		goto fail;
	}
	Nwrite(aHdr,dwStart,0x16);
	Nwrite(pFile->nibbles,dwStart + HP71_HEADER,pFile->body);
	if (pFile->baseType == TYPE_LEX)
	{
		// a LEX file: the operating system puts it into its table of the LEX
		// files and runs the configuration poll. That builds the display line
		// again from nothing: the line is kept as the user left it
		Nread(aDsp,A_DSPVARS,N_DSPVARS);
		if (!RomCall(ROM_LEXBF,NULL,NULL,NULL,szWhy,nWhy)) goto fail;
		Nwrite(aDsp,A_DSPVARS,N_DSPVARS);
	}
	// the file is in the chain, with its type
	if (!MainFiles(aRam,ARRAYSIZEOF(aRam),&nRam))
	{
		lstrcpynA(szWhy,"the file chain in HP-71B main memory is damaged",nWhy);
		goto fail;
	}
	for (i = 0; i < nRam && (aRam[i].addr != dwStart || aRam[i].type != pFile->baseType); ++i) { }
	if (i == nRam)
	{
		lstrcpynA(szWhy,"the HP-71B did not create the file",nWhy);
		goto fail;
	}
	*pdwStart = dwStart;
	bOK = TRUE;

fail:
	if (!bOK) PutBack(pBefore);					// nothing changed
	free(pBefore);
	return bOK;
}

// A file as it sits in the RAM of the HP-71B, a program, a LEX file, a binary
// file, a key file: into the main memory. Returns 1 when it is there, 2 when
// the HP-71B has no room for the one file of a LIF disk and nothing is said
// yet, 0 when it did not work out. The calculator is in SM_SLEEP before and
// after. Nothing in the HP-71B changes when it is not 1.
static UINT LoadBinary(HP71FILE *pFile,LPCSTR szBase)
{
	RAMFILE aRam[MAX_RAMFILES];
	const RAMFILE *pThere = NULL;
	CHAR szWhy[MAX_WHY], szAsk[512], szTrace[MAX_PATH + 128];
	BYTE aId[2];
	BOOL bNoRoom;
	SNAPSHOT *pBefore = NULL;
	UINT i, nRam;
	DWORD dwLen, dwStart;
	int nId;

	if (!Hp71FileUnpack(pFile))
	{
		Report("%s was not loaded: %s.\n",szBase,FaultText(pFile));
		bFault = TRUE;
		return 0;
	}
	if (!MainFiles(aRam,ARRAYSIZEOF(aRam),&nRam))
	{
		Report("Nothing was loaded: the file chain in HP-71B main memory is damaged.\n");
		bFault = TRUE;
		return 0;
	}
	for (i = 0; i < nRam; ++i)
	{
		if (strcmp(aRam[i].name,pFile->name) == 0) pThere = &aRam[i];
	}
	// two LEX files with one ID: only the one the calculator finds first works
	nId = Hp71FileLexId(pFile);
	for (i = 0; nId >= 0 && i < nRam; ++i)
	{
		if (aRam[i].type != TYPE_LEX || strcmp(aRam[i].name,pFile->name) == 0) continue;
		Npeek(aId,aRam[i].addr + HP71_HEADER,ARRAYSIZEOF(aId));
		if (Npack(aId,ARRAYSIZEOF(aId)) != (DWORD) nId) continue;
		sprintf(szAsk,"%s is a LEX file with ID %02X, and the HP-71B already has a LEX file with this ID: %s.\n"
					  "Only one of the two will work. Load %s anyway?",pFile->name,nId,aRam[i].name,pFile->name);
		if (!Ask(szAsk))
		{
			Report("%s was not loaded: the LEX file %s has the same ID.\n",szBase,aRam[i].name);
			bFault = TRUE;
			return 0;
		}
	}
	if (pThere != NULL)
	{
		// two files with one name: the calculator finds only one of them. The
		// old file goes first; should the new one not go in, the RAM as it is
		// now brings it back
		sprintf(szAsk,"The HP-71B already has a file named %s (%s). Replace it?",pFile->name,Hp71FileTypeName(pThere->type));
		if (!Ask(szAsk))
		{
			Report("%s was not loaded: the HP-71B already has a file named %s.\n",szBase,pFile->name);
			bFault = TRUE;
			return 0;
		}
		pBefore = TakeSnapshot();
		if (pBefore == NULL)
		{
			Report("%s was not loaded: out of memory.\n",szBase);
			bFault = TRUE;
			return 0;
		}
		if (!PurgeRam(pFile->name,szWhy,sizeof(szWhy)))
		{
			PutBack(pBefore);					// nothing changed
			free(pBefore);
			Report("%s was not loaded: %s.\n",szBase,szWhy);
			bFault = TRUE;
			return 0;
		}
	}
	if (!PutInMemory(pFile,&bNoRoom,&dwStart,szWhy,sizeof(szWhy)))
	{
		if (pBefore != NULL) PutBack(pBefore);		// the old file is back
		free(pBefore);
		if (bNoRoom && pFile->kind == HP71_LIF) return 2;	// the disk goes into a drive
		Report("%s was not loaded: %s. Nothing was changed.\n",szBase,szWhy);
		bFault = TRUE;
		return 0;
	}
	free(pBefore);
	dwLen = Hp71FileCatalogLength(pFile);
	if (dwLen != 0) Report("%-8s %s, %lu bytes\n",pFile->name,Hp71FileTypeName(pFile->type),(unsigned long) dwLen);
	else Report("%-8s %s\n",pFile->name,Hp71FileTypeName(pFile->type));
	++nTaken;
	sprintf(szTrace,"LoadProgram: %s, %s, type %04lX, %lu nibbles at %05lX",szBase,Hp71FileTypeName(pFile->type),
			(unsigned long) pFile->type,(unsigned long) pFile->body,(unsigned long) dwStart);
	KmlTrace(szTrace);
	return 1;
}

//################
//#
//#    The text of a program, keyed in
//#
//################

// The lines of the text go into the calculator one by one: with EDIT it makes
// the file, and its own parser makes the lines of the program. The calculator
// is in SM_SLEEP before and after.
static VOID LoadText(HP71FILE *pFile,LPCSTR szBase)
{
	RAMFILE aRam[MAX_RAMFILES];
	const RAMFILE *pThere = NULL;
	const uint8_t *pLine;
	CHAR szWhy[MAX_WHY], szAsk[512], szLine[HP71_LINE + 1], szTrace[MAX_PATH + 128];
	SNAPSHOT *pBefore = NULL;
	BOOL bWhole = TRUE, bNoRoom = FALSE;
	size_t k, n;
	UINT i, nRam;
	DWORD dwBegin;

	if (!MainFiles(aRam,ARRAYSIZEOF(aRam),&nRam))
	{
		Report("Nothing was loaded: the file chain in HP-71B main memory is damaged.\n");
		bFault = TRUE;
		return;
	}
	for (i = 0; i < nRam; ++i)
	{
		if (strcmp(aRam[i].name,pFile->name) == 0) pThere = &aRam[i];
	}
	// the calculator would merge the lines into the file it has: the program
	// of the PC is the one the user wants, so the old file goes
	if (pThere != NULL)
	{
		sprintf(szAsk,"The HP-71B already has a file named %s (%s). Replace it?",pFile->name,Hp71FileTypeName(pThere->type));
		if (!Ask(szAsk))
		{
			Report("%s was not loaded: the HP-71B already has a file named %s.\n",szBase,pFile->name);
			bFault = TRUE;
			return;
		}
	}
	ProgressBegin(pFile->name,(UINT) pFile->textLines);
	dwBegin = GetTickCount();
	// an old file goes first; should the calculator not make the new one, or have no
	// room for all of its lines, the RAM as it is now brings back what was there
	pBefore = TakeSnapshot();
	if (pBefore == NULL)
	{
		Report("%s was not loaded: out of memory.\n",szBase);
		bWhole = FALSE;
	}
	else if (pThere != NULL && !PurgeRam(pFile->name,szWhy,sizeof(szWhy)))
	{
		PutBack(pBefore);					// nothing changed
		Report("%s was not loaded: %s.\n",szBase,szWhy);
		bWhole = FALSE;
	}
	else if (!EditFile(pFile->name,szWhy,sizeof(szWhy)))
	{
		PutBack(pBefore);					// nothing changed, the old file is back
		Report("%s was not loaded: %s. Nothing was changed.\n",szBase,szWhy);
		bWhole = FALSE;
	}
	for (k = 0; bWhole && k < pFile->textLines; ++k)
	{
		PumpProgress();						// the dialog repaints, and takes Cancel
		if (bCancelLoad) break;				// the line on its way went in still
		ProgressStep((UINT) k);
		pLine = pFile->text + pFile->textStart[k];
		n = pFile->textStart[k + 1] - pFile->textStart[k];
		if (n > 0 && pLine[n - 1] == '\n') --n;
		memcpy(szLine,pLine,n);
		szLine[n] = 0;
		PasteLine(szLine);
		if (!EndLine(szLine,szWhy,sizeof(szWhy)))
		{
			bWhole = FALSE;
			bNoRoom = nState == SM_SLEEP && strstr(szWhy,"Insufficient Memory") != NULL;
			if (bNoRoom)
			{
				PutBack(pBefore);			// the memory as it was, an old file of this name with it
				Report("%s was not loaded: there is not enough memory left in the HP-71B for it. "
					   "Nothing was changed.\n",szBase);
				break;
			}
			Report("%s was only partly loaded: the HP-71B rejected line %lu, and %s.\n"
				   "%s has the lines before it.\n",szBase,(unsigned long) k + 1,szWhy,pFile->name);
		}
	}
	free(pBefore);
	ProgressEnd();
	sprintf(szTrace,"LoadProgram: %s, %s, %lu of %lu lines in %lu ms",szBase,pFile->name,(unsigned long) k,
			(unsigned long) pFile->textLines,(unsigned long) (GetTickCount() - dwBegin));
	KmlTrace(szTrace);
	if (bCancelLoad && !bNoRoom && k < pFile->textLines)
	{
		Report("%s stopped after line %lu: %s has the lines up to there.\n",szBase,(unsigned long) k,pFile->name);
		bFault = TRUE;
	}
	else if (bWhole)
	{
		Report("%-8s BASIC program, %lu line%s\n",pFile->name,(unsigned long) pFile->textLines,Plural(pFile->textLines));
		++nTaken;
	}
	else bFault = TRUE;
	return;
}

//################
//#
//#    A LIF disk goes into a drive on the HP-IL loop
//#
//################

static CONST LPCSTR aszDrive[HPIL_DISK_DRIVES] = { ":HDRIVE1", ":HDRIVE2" };

// The calculator has its HP-IL interface: then a drive can be on its loop
static BOOL HpilLoop(VOID)
{
	PPORTDATA psData;
	UINT i;

	for (i = 0; i < ARRAYSIZEOF(psExtPortData); ++i)
	{
		for (psData = psExtPortData[i]; psData != NULL; psData = psData->pNext)
			if (psData->sInfo.nType == TYPE_HPIL) return TRUE;
	}
	return FALSE;
}

// The disk of a LIF image goes into a drive on the HP-IL loop that has none,
// read-only: the image is a file of the PC, and stays as it is. The calculator
// keeps running meanwhile.
static VOID MountVolume(LPCTSTR szFile,const HP71FILE *pFile,LPCSTR szBase)
{
	TCHAR szErr[256];
	CHAR szWhy[MAX_WHY], szAsk[512], szTrace[MAX_PATH + 128];
	BOOL bAgain = FALSE;
	UINT i, nDrive = HPIL_DISK_DRIVES;

	if (!HpilLoop())
	{
		Report("%s is a LIF disk with %lu file%s. A disk must go into a drive on the HP-IL loop, "
			   "and this calculator has no HP-IL interface.\n"
			   "Choose a skin with the HP-IL interface, or add the interface with the " MENU_PORTCFG
#ifdef EMUPLUS_PORT_WEB
			   UI_ITEM ", "
#else
			   " menu item, "
#endif
			   "then load the disk again.\n",szBase,(unsigned long) pFile->files,Plural(pFile->files));
		bFault = TRUE;
		return;
	}
	for (i = 0; i < HPIL_DISK_DRIVES; ++i)
	{
		if (HpilDiskHasFile(i,szFile))
		{
			Report("%s is already in drive %s.\n",szBase,aszDrive[i]);
			return;
		}
		if (!HpilDiskHasMedium(i) && nDrive == HPIL_DISK_DRIVES) nDrive = i;
	}
	// both drives have a disk: the first gives its place when the user says so
	if (nDrive == HPIL_DISK_DRIVES)
	{
		sprintf(szAsk,"Both drives on the HP-IL loop have a disk. Replace the disk in drive %s?",aszDrive[0]);
		if (!Ask(szAsk))
		{
			Report("%s was not loaded: both drives on the HP-IL loop have a disk. Take one out with the "
#ifdef EMUPLUS_PORT_WEB
				   MENU_DRIVES UI_ITEM ", then load it again.\n",szBase);
#else
				   MENU_DRIVES " menu item, then load it again.\n",szBase);
#endif
			bFault = TRUE;
			return;
		}
		nDrive = 0;
		bAgain = TRUE;
	}
	if (!HpilDiskAttach(nDrive,szFile,TRUE,HpilDiskDefaultSize(nDrive),szErr,ARRAYSIZEOF(szErr)))
	{
		AnsiFromText(szErr,szWhy,sizeof(szWhy));
		Report("%s was not loaded: %s.\n",szBase,szWhy);
		bFault = TRUE;
		return;
	}
	Report("%s is a LIF disk with %lu file%s. It is in drive %s now, read-only.\n\n"
		   "    CAT %s          shows its files\n"
		   "    COPY name%s    copies a file into main memory\n"
		   "    RUN name%s     runs a program from the disk\n\n"
#ifdef EMUPLUS_PORT_WEB
		   "The " MENU_DRIVES UI_ITEM " removes the disk, or makes it writable.\n",
#else
		   "The " MENU_DRIVES " menu item removes the disk, or makes it writable.\n",
#endif
		   szBase,(unsigned long) pFile->files,Plural(pFile->files),aszDrive[nDrive],aszDrive[nDrive],aszDrive[nDrive],aszDrive[nDrive]);
	sprintf(szTrace,"LoadProgram: %s, LIF disk with %lu files, in %s%s",szBase,(unsigned long) pFile->files,
			aszDrive[nDrive],bAgain ? " again" : "");
	KmlTrace(szTrace);
	return;
}

//################
//#
//#    The calculator is ready for a file
//#
//################

// The calculator can take a file into its main memory now: it is on, no
// program executes, it waits at its empty command line, and its memory and
// its ROM are as this knows them. SM_SLEEP at the end. FALSE with szWhy: then
// nothing was touched, and the calculator runs on.
static BOOL BeginLoad(LPSTR szWhy,UINT nWhy)
{
	RAMFILE aRam[MAX_RAMFILES];
	BYTE aNib[ARRAYSIZEOF(aCreatf) + ARRAYSIZEOF(aLexbf)];
	UINT nRam;

	if (cCurrentRomType != 'T' || Chipset.bOD)
	{
		lstrcpynA(szWhy,"the HP-71B system ROM is not mapped where the operating system expects it",nWhy);
		return FALSE;
	}
	if (nMacroState != MACRO_OFF)
	{
		lstrcpynA(szWhy,"a keyboard macro is being recorded or played",nWhy);
		return FALSE;
	}
	if (nDbgState != DBG_OFF)
	{
		lstrcpynA(szWhy,"the Debugger is open",nWhy);
		return FALSE;
	}
	if (!CpuSleep())
	{
		lstrcpynA(szWhy,"the HP-71B is busy",nWhy);
		return FALSE;
	}
	if (ProgramRuns())
	{
		CpuRun();
		lstrcpynA(szWhy,"an HP-71B program is running or waiting for input: let it finish, "
					   "or press ATTN, then load again",nWhy);
		return FALSE;
	}
	if (!AtCommandLine() || GetSystemFlag(flCALC))
	{
		// no program executes: what the display shows is left over from a command, an error, or a keystroke.
		// ATTN empties the command line, and ends CALC mode
		CpuRun();
		if (!TapKey(ROW_ATTN,COL_ATTN,szWhy,nWhy)) return FALSE;
	}
	if (!AtCommandLine() || GetSystemFlag(flCALC) || ProgramRuns())
	{
		CpuRun();
		lstrcpynA(szWhy,"the HP-71B is not at its command line: press ATTN, then load again",nWhy);
		return FALSE;
	}
	// the routines this calls are where they are in the ROM of the HP-71B
	Npeek(aNib,ROM_CREATF,ARRAYSIZEOF(aCreatf));
	Npeek(aNib + ARRAYSIZEOF(aCreatf),ROM_LEXBF,ARRAYSIZEOF(aLexbf));
	if (memcmp(aNib,aCreatf,ARRAYSIZEOF(aCreatf)) != 0 || memcmp(aNib + ARRAYSIZEOF(aCreatf),aLexbf,ARRAYSIZEOF(aLexbf)) != 0)
	{
		CpuRun();
		lstrcpynA(szWhy,"this calculator's ROM is not an HP-71B ROM version that Load Program supports",nWhy);
		return FALSE;
	}
	if (!MainFiles(aRam,ARRAYSIZEOF(aRam),&nRam))
	{
		CpuRun();
		lstrcpynA(szWhy,"the file chain in HP-71B main memory is damaged",nWhy);
		return FALSE;
	}
	return TRUE;
}

//################
//#
//#    File, Load Program, and the files dropped on the window
//#
//################

// The bytes of a file, and a zero behind them: the caller frees them. NULL with
// szWhy when there are none
static uint8_t *ReadFileBytes(LPCTSTR szFile,size_t *pnSize,LPSTR szWhy,UINT nWhy)
{
	HANDLE hFile;
	uint8_t *pbData = NULL;
	DWORD dwSize, dwRead;

	hFile = CreateFile(szFile,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
	if (hFile == INVALID_HANDLE_VALUE)
	{
		lstrcpynA(szWhy,"it does not exist, or another program has it open",nWhy);
		return NULL;
	}
	dwSize = GetFileSize(hFile,NULL);
	if (dwSize == INVALID_FILE_SIZE || dwSize > LIF_MAX_SECTORS * LIF_SECTOR)
	{
		lstrcpynA(szWhy,"it is larger than an HP-71B file can be",nWhy);
	}
	else if ((pbData = (uint8_t *) malloc(dwSize + 1)) != NULL)
	{
		if (!ReadFile(hFile,pbData,dwSize,&dwRead,NULL) || dwRead != dwSize)
		{
			free(pbData);
			pbData = NULL;
			lstrcpynA(szWhy,"it could not be read",nWhy);
		}
		else
		{
			pbData[dwSize] = 0;
			*pnSize = dwSize;
		}
	}
	else lstrcpynA(szWhy,"out of memory",nWhy);
	CloseHandle(hFile);
	return pbData;
}

// A disk image with the journal of a drive beside it, as after a crash: its newest
// sectors are in the journal still. The disk is taken with them, as a drive takes
// it, and both files stay as they are. FALSE with szWhy when that cannot be done.
static BOOL WithJournal(LPCTSTR szFile,const uint8_t **ppbData,size_t *pnSize,HP71FILE *pFile,LPSTR szWhy,UINT nWhy)
{
	TCHAR szFull[MAX_PATH], szJournal[MAX_PATH + 16];
	LPTSTR szPart;
	IMGFILE *pImg;
	uint8_t *pbNew;
	DWORD n;
	size_t nNew;
	int nError = IMGFILE_OK;

	n = GetFullPathName(szFile,ARRAYSIZEOF(szFull),szFull,&szPart);
	if (n == 0 || n >= ARRAYSIZEOF(szFull)) return TRUE;	// too long for a drive too
	wsprintf(szJournal,_T("%s.journal"),szFull);
	if (GetFileAttributes(szJournal) == 0xFFFFFFFF) return TRUE;
	if (pFile->kind != HP71_LIF && pFile->kind != HP71_NONE) return TRUE;
	pImg = ImgFileOpen(&ImgFileWin32,szFull,szJournal,IMGFILE_RO,&nError);
	if (pImg == NULL)
	{
		if (pFile->kind == HP71_NONE) return TRUE;			// no disk: it is told so
		sprintf(szWhy,"a recovery journal is beside it, and the two cannot be read together (%s)",ImgFileError(nError));
		return FALSE;
	}
	if (ImgFileReplayed(pImg) == 0)			// nothing in it, or it is of another disk
	{
		ImgFileClose(pImg);
		return TRUE;
	}
	nNew = (size_t) ImgFileSectors(pImg) * LIF_SECTOR;
	if ((pbNew = (uint8_t *) malloc(nNew + 1)) == NULL)
	{
		ImgFileClose(pImg);
		lstrcpynA(szWhy,"out of memory",nWhy);
		return FALSE;
	}
	CopyMemory(pbNew,ImgFileData(pImg),nNew);
	pbNew[nNew] = 0;
	ImgFileClose(pImg);
	Hp71FileClear(pFile);
	free((void *) *ppbData);
	*ppbData = pbNew;
	*pnSize = nNew;
	ZeroMemory(pFile,sizeof(*pFile));
	(void) Hp71FileLook(pbNew,nNew,pFile);
	return TRUE;
}

#ifdef EMUPLUS_PORT_WEB
VOID LoadProgramCancel(VOID) { bCancelLoad = TRUE; }
#endif
#ifdef EMUPLUS_PORT_WEB

#endif
// What became of the files, in one message box
static VOID ShowReport(VOID)
{
	TCHAR szText[REPORT_MAX];
	UINT n;

	if (szReport[0] == 0) return;
#ifdef EMUPLUS_PORT_WEB
	LoadHostReport(szReport,nTaken,bFault);
#else
	szText[0] = 0;
	if (nTaken != 0) TextFromAnsi("In the HP-71B now:\n\n",szText,ARRAYSIZEOF(szText));
	n = (UINT) lstrlen(szText);
	TextFromAnsi(szReport,szText + n,ARRAYSIZEOF(szText) - n);
	(void) AppMessageBox(hWnd,szText,szTitle,MB_APPLMODAL|MB_OK|(bFault ? MB_ICONEXCLAMATION : MB_ICONINFORMATION)|MB_SETFOREGROUND);
#endif
	return;
}

UINT LoadProgramFiles(const LPCTSTR *apszFile,UINT nFiles)
{
	HP71FILE file;
	CHAR szBase[MAX_PATH], szWhy[MAX_WHY];
	const uint8_t *pbData;
	size_t nSize = 0;
	BOOL bToMemory;
	UINT i;

	if (apszFile == NULL || nFiles == 0 || bLoading) return 0;
	bLoading = TRUE;
	szReport[0] = 0;
	nTaken = 0;
	bFault = FALSE;
	for (i = 0; i < nFiles; ++i)
	{
		ZeroMemory(&file,sizeof(file));
		BaseName(apszFile[i],szBase,sizeof(szBase));
		pbData = ReadFileBytes(apszFile[i],&nSize,szWhy,sizeof(szWhy));
		if (pbData == NULL)
		{
			Report("%s cannot be read: %s.\n",szBase,szWhy);
			bFault = TRUE;
			continue;
		}
		(void) Hp71FileLook(pbData,nSize,&file);
		if (!WithJournal(apszFile[i],&pbData,&nSize,&file,szWhy,sizeof(szWhy)))
		{
			Report("%s was not loaded: %s.\n",szBase,szWhy);
			bFault = TRUE;
			Hp71FileClear(&file);
			free((void *) pbData);
			continue;
		}
		bToMemory = TRUE;
		switch (file.kind)
		{
		case HP71_MODULE:
			// a plug-in module: J-F Garnier's module images have the extension .BIN
			Report("%s is the image of a plug-in module, %lu KB. That file cannot be loaded into main memory.\n"
#ifdef EMUPLUS_PORT_WEB
				   "To plug it into the calculator, use the " MENU_PORTCFG UI_ITEM ".\n",szBase,(unsigned long) nSize / 1024);
#else
				   "To plug it into the calculator, use the " MENU_PORTCFG " menu item.\n",szBase,(unsigned long) nSize / 1024);
#endif
			bFault = TRUE;
			bToMemory = FALSE;
			break;
		case HP71_DOCUMENT:
#ifdef EMUPLUS_PORT_WEB
			Report("%s is a calculator file saved by Emu71+. Open it with the " MENU_OPEN UI_ITEM ".\n",szBase);
#else
			Report("%s is a calculator file saved by Emu71+. Open it with the " MENU_OPEN " menu item.\n",szBase);
#endif
			bFault = TRUE;
			bToMemory = FALSE;
			break;
		case HP71_LIF:
			// a disk with one file is there to bring that file into the calculator
			if (file.files == 1 && Hp71FileVolumeEntry(&file,file.firstFile)) break;
			MountVolume(apszFile[i],&file,szBase);
			bToMemory = FALSE;
			break;
		case HP71_NONE:
			Report("%s is not a file the HP-71B can use: %s.\n",szBase,FaultText(&file));
			bFault = TRUE;
			bToMemory = FALSE;
			break;
		default:
			break;
		}
		if (bToMemory)
		{
			if (nState != SM_SLEEP && !BeginLoad(szWhy,sizeof(szWhy)))
			{
				Report("Nothing was loaded: %s.\n",szWhy);
				bFault = TRUE;
				Hp71FileClear(&file);
				free((void *) pbData);
				break;
			}
			(void) Hp71FileNamed(&file,szBase);
			if (file.kind == HP71_TEXT) LoadText(&file,szBase);
			else if (LoadBinary(&file,szBase) == 2)
			{
				// no room for the one file of the disk: the disk goes into a drive
				CpuRun();
				MountVolume(apszFile[i],&file,szBase);
			}
		}
		Hp71FileClear(&file);
		free((void *) pbData);
	}
	CpuRun();								// the clock of the calculator goes on
	bLoading = FALSE;
	ShowReport();
	return nTaken;
}

#ifndef EMUPLUS_PORT_WEB
// The files of the dialog as their whole paths: one file is its path, several
// are a directory and then the names in it, each ended by a 0
static VOID LoadDialogFiles(LPCTSTR szList)
{
	LPCTSTR p;
	LPTSTR *apszFile;
	UINT i, j, n, nDir = (UINT) lstrlen(szList) + 1;

	for (n = 0, p = szList + nDir; *p != 0; ++n) p += lstrlen(p) + 1;
	if (n == 0) n = 1;						// one file: the list is its path
	apszFile = (LPTSTR *) malloc(n * sizeof(LPTSTR));
	for (i = 0; apszFile != NULL && i < n; ++i)
	{
		p = szList + nDir;
		for (j = 0; j < i; ++j) p += lstrlen(p) + 1;
		apszFile[i] = (LPTSTR) malloc((nDir + lstrlen(p) + 1) * sizeof(TCHAR));
		if (apszFile[i] == NULL) break;
		if (n == 1 && *p == 0) lstrcpyn(apszFile[i],szList,(INT) (nDir + 1));
		else wsprintf(apszFile[i],_T("%s\\%s"),szList,p);
	}
	if (i == n) (void) LoadProgramFiles((const LPCTSTR *) apszFile,n);
	while (i-- > 0) free(apszFile[i]);
	free((void *) apszFile);
	return;
}

//
// File, Load Program
//
LRESULT OnFileLoadProgram(VOID)
{
	OPENFILENAME ofn;
	LPTSTR szNames;

	if (bLoading) return 0;
	if (!bDocumentAvail)
	{
		InfoMessage(_T("Open a calculator first with the ") T_MENU_NEW _T(" or ") T_MENU_OPEN
					_T(" menu item. Then you can load HP-71B files into it."));
		return 0;
	}
	szNames = (LPTSTR) malloc(OPENFILES_MAX * sizeof(TCHAR));
	if (szNames == NULL) return 0;
	ZeroMemory(&ofn,sizeof(ofn));
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = hWnd;
	ofn.lpstrFilter =
		_T("HP-71B Files (*.dat;*.lif;*.bin;*.b71;*.lex;*.txt)\0*.dat;*.lif;*.bin;*.b71;*.lex;*.txt\0")
		_T("All Files (*.*)\0*.*\0");
	ofn.nFilterIndex = 1;
	ofn.lpstrFile = szNames;
	szNames[0] = 0;
	ofn.nMaxFile = OPENFILES_MAX;
	ofn.lpstrTitle = _T("Load Program");
	ofn.Flags = OFN_EXPLORER|OFN_HIDEREADONLY|OFN_ALLOWMULTISELECT|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST;
	if (GetOpenFileName(&ofn)) LoadDialogFiles(szNames);
	free(szNames);
	return 0;
}

LRESULT OnDropFiles(HDROP hDrop)
{
	LPCTSTR *apszFile;
	UINT i, n, nLength;

	n = DragQueryFile(hDrop,0xFFFFFFFF,NULL,0);
	if (bLoading || !bDocumentAvail)
	{
		DragFinish(hDrop);
		if (!bLoading) InfoMessage(_T("Open a calculator first with the ") T_MENU_NEW _T(" or ") T_MENU_OPEN
								   _T(" menu item. Then you can load HP-71B files into it."));
		return 0;
	}
	apszFile = (LPCTSTR *) malloc(n * sizeof(LPCTSTR));
	for (i = 0; apszFile != NULL && i < n; ++i)
	{
		nLength = DragQueryFile(hDrop,i,NULL,0) + 1;
		apszFile[i] = (LPCTSTR) malloc(nLength * sizeof(TCHAR));
		if (apszFile[i] == NULL) break;
		DragQueryFile(hDrop,i,(LPTSTR) apszFile[i],nLength);
	}
	DragFinish(hDrop);
	if (i == n) (void) LoadProgramFiles(apszFile,n);
	while (i-- > 0) free((void *) apszFile[i]);
	free((void *) apszFile);
	return 0;
}

#ifndef EMUPLUS_PORT_ANDROID							// the Export LIF dialog of the Windows program: Android has its own
//################
//#
//#    File, Export LIF
//#
//################

// The files of the main memory go onto a LIF disk image on the PC, as the
// Export LIF button of the browser version and the Android app makes them:
// BASIC programs, LEX, binary, keyboard and FORTH files, a directory entry
// with the length of the body in nibbles each. Other files (DATA, SDATA, TEXT)
// keep records on a disk that the calculator writes itself: COPY them to a
// drive of the HP-IL loop instead.

#define TYPE_BIN		0xE204
#define TYPE_KEY		0xE20C
#define TYPE_BASIC		0xE214
#define TYPE_FORTH		0xE218

typedef struct
{
	CHAR     name[HP71_NAME + 1];
	DWORD    type;							// as the disk has it: SECURE adds 1, PRIVATE 2
	DWORD    body;							// nibbles after the header
	uint8_t *nibbles;						// the body, a nibble to a byte
} EXPORTFILE;

static EXPORTFILE aExport[MAX_RAMFILES];
static UINT nExport = 0;
static CHAR szNotExported[1024];			// the files of the main memory that cannot go onto the disk

static VOID ExportClear(VOID)
{
	UINT i;

	for (i = 0; i < nExport; ++i) free(aExport[i].nibbles);
	ZeroMemory(aExport,sizeof(aExport));
	nExport = 0;
	szNotExported[0] = 0;
	return;
}

static BOOL Exportable(DWORD type)
{
	return type == TYPE_BASIC || type == TYPE_LEX || type == TYPE_BIN || type == TYPE_KEY || type == TYPE_FORTH;
}

static LPCSTR ExportTypeName(DWORD type)
{
	switch (type & ~3)
	{
	case TYPE_FORTH: return "FORTH file";
	default: return Hp71FileTypeName(type);
	}
}

// The files of the main memory, read while the calculator rests. FALSE with
// the reason in szWhy
static BOOL ExportSnapshot(LPSTR szWhy,UINT nWhy)
{
	RAMFILE aRam[MAX_RAMFILES];
	UINT i, nRam;
	BOOL bOk = TRUE;

	ExportClear();
	if (cCurrentRomType != 'T' || Chipset.bOD)
	{
		lstrcpynA(szWhy,"the HP-71B system ROM is not mapped where the operating system expects it",nWhy);
		return FALSE;
	}
	if (nMacroState != MACRO_OFF || nDbgState != DBG_OFF)
	{
		lstrcpynA(szWhy,nDbgState != DBG_OFF ? "the Debugger is open" : "a keyboard macro is being recorded or played",nWhy);
		return FALSE;
	}
	if (!CpuSleep())
	{
		lstrcpynA(szWhy,"the HP-71B is busy: wait for its prompt, then try again",nWhy);
		return FALSE;
	}
	if (!MainFiles(aRam,ARRAYSIZEOF(aRam),&nRam))
	{
		CpuRun();
		lstrcpynA(szWhy,"the file chain of the main memory is not as the operating system keeps it",nWhy);
		return FALSE;
	}
	for (i = 0; i < nRam && bOk; ++i)
	{
		EXPORTFILE *f = &aExport[nExport];
		DWORD body = aRam[i].span - HP71_HEADER;

		if (!Exportable(aRam[i].type) || aRam[i].name[0] == 0 ||
			(aRam[i].type == TYPE_BASIC && body < 12))
		{
			size_t n = strlen(szNotExported);

			if (n + HP71_NAME + 3 < sizeof(szNotExported))
				wsprintfA(szNotExported + n,"%s%s",n ? ", " : "",aRam[i].name[0] ? aRam[i].name : "?");
			continue;
		}
		lstrcpynA(f->name,aRam[i].name,sizeof(f->name));
		f->type = aRam[i].type + (aRam[i].type != TYPE_FORTH ? (aRam[i].flags & 3) : 0);
		f->body = body;
		f->nibbles = (uint8_t *) malloc(body ? body : 1);
		if (f->nibbles == NULL) { bOk = FALSE; break; }
		Npeek(f->nibbles,aRam[i].addr + HP71_HEADER,body);
		// the pointers of a program into the memory mean nothing on a disk:
		// the operating system marks them so (BASIC subheader, as COPY does)
		if (aRam[i].type == TYPE_BASIC) memset(f->nibbles,15,10);
		++nExport;
	}
	CpuRun();
	if (!bOk)
	{
		ExportClear();
		lstrcpynA(szWhy,"out of memory",nWhy);
	}
	return bOk;
}

// The LIF volume of the chosen files: its bytes (free() them) and their
// number, NULL with the reason in szWhy
static uint8_t *ExportVolume(const BOOL *abChosen,size_t *pnSize,LPSTR szWhy,UINT nWhy)
{
	uint32_t nFiles = 0, nDir, nSectors, nPhys;
	uint8_t *pbyVolume, aDate[6], aImpl[6];
	uint8_t *pbyData;
	SYSTEMTIME st;
	UINT i;
	int rc;

	for (i = 0, nSectors = 0; i < nExport; ++i)
	{
		if (!abChosen[i]) continue;
		++nFiles;
		nSectors += ((aExport[i].body + 1) / 2 + LIF_SECTOR - 1) / LIF_SECTOR + ((aExport[i].body + 1) / 2 == 0);
	}
	nDir = (nFiles + 1 + LIF_ENTRIES - 1) / LIF_ENTRIES;	// the files and the end marker
	nSectors += 2 + nDir;
	pbyVolume = (uint8_t *) calloc(nSectors,LIF_SECTOR);
	if (pbyVolume == NULL) { lstrcpynA(szWhy,"out of memory",nWhy); return NULL; }
	GetLocalTime(&st);
	aDate[0] = (uint8_t) (((st.wYear % 100) / 10) << 4 | (st.wYear % 10));
	aDate[1] = (uint8_t) ((st.wMonth / 10) << 4 | (st.wMonth % 10));
	aDate[2] = (uint8_t) ((st.wDay / 10) << 4 | (st.wDay % 10));
	aDate[3] = (uint8_t) ((st.wHour / 10) << 4 | (st.wHour % 10));
	aDate[4] = (uint8_t) ((st.wMinute / 10) << 4 | (st.wMinute % 10));
	aDate[5] = (uint8_t) ((st.wSecond / 10) << 4 | (st.wSecond % 10));
	rc = LifCreate(pbyVolume,nSectors,nSectors,nDir,"EMU71",aDate);
	nPhys = nSectors;
	for (i = 0; i < nExport && rc == LIF_OK; ++i)
	{
		const EXPORTFILE *f = &aExport[i];
		uint32_t nBytes = (f->body + 1) / 2, j;

		if (!abChosen[i]) continue;
		pbyData = (uint8_t *) calloc(nBytes ? nBytes : 1,1);
		if (pbyData == NULL) { rc = LIF_FULL_SPACE; break; }
		for (j = 0; j < f->body; ++j)			// two nibbles to a byte, the low one first
			pbyData[j / 2] |= (uint8_t) ((f->nibbles[j] & 15) << (4 * (j % 2)));
		aImpl[0] = 0x80; aImpl[1] = 0x01;		// as the HP-71B writes it: the length of the body in nibbles
		aImpl[2] = (uint8_t) f->body; aImpl[3] = (uint8_t) (f->body >> 8);
		aImpl[4] = (uint8_t) (f->body >> 16); aImpl[5] = 0;
		rc = LifAddFile(pbyVolume,nSectors,&nPhys,f->name,(uint16_t) f->type,aImpl,aDate,pbyData,nBytes);
		free(pbyData);
		if (rc == LIF_EXISTS) wsprintfA(szWhy,"two files are named %s on a LIF disk",f->name);
	}
	if (rc != LIF_OK)
	{
		if (rc != LIF_EXISTS) wsprintfA(szWhy,"the LIF disk could not be made (%s)",LifErrorText(rc,0));
		free(pbyVolume);
		return NULL;
	}
	*pnSize = (size_t) nSectors * LIF_SECTOR;
	return pbyVolume;
}

static BOOL *pbExportChosen = NULL;

static INT_PTR CALLBACK ExportProc(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam)
{
	HWND hList = GetDlgItem(hDlg,IDC_EXPORTLIF_LIST);
	TCHAR szText[1200];
	CHAR szLine[96];
	UINT i;

	switch (uMsg)
	{
	case WM_INITDIALOG:
		for (i = 0; i < nExport; ++i)
		{
			wsprintfA(szLine,"%-8s  %s, %lu bytes",aExport[i].name,ExportTypeName(aExport[i].type),
					  (unsigned long) ((aExport[i].body + HP71_HEADER + 1) / 2));
			TextFromAnsi(szLine,szText,ARRAYSIZEOF(szText));
			SendMessage(hList,LB_ADDSTRING,0,(LPARAM) szText);
		}
		for (i = 0; i < nExport; ++i)			// all of them but the workfile, the scratch program of the BASIC
			SendMessage(hList,LB_SETSEL,lstrcmpA(aExport[i].name,"workfile") != 0,(LPARAM) i);
		EnableWindow(GetDlgItem(hDlg,IDOK),SendMessage(hList,LB_GETSELCOUNT,0,0) > 0);
		if (szNotExported[0] != 0)
		{
			CHAR szNote[sizeof(szNotExported) + 160];

			wsprintfA(szNote,"Not listed: %s. Data and text files go onto a disk with COPY to a drive "
					  "(Edit, HP-IL Drives).",szNotExported);
			TextFromAnsi(szNote,szText,ARRAYSIZEOF(szText));
			SetDlgItemText(hDlg,IDC_EXPORTLIF_NOTE,szText);
		}
		return TRUE;
	case WM_COMMAND:
		if (LOWORD(wParam) == IDC_EXPORTLIF_LIST && HIWORD(wParam) == LBN_SELCHANGE)
			EnableWindow(GetDlgItem(hDlg,IDOK),SendMessage(hList,LB_GETSELCOUNT,0,0) > 0);
		if (LOWORD(wParam) == IDOK)
		{
			for (i = 0; i < nExport; ++i) pbExportChosen[i] = SendMessage(hList,LB_GETSEL,i,0) > 0;
			EndDialog(hDlg,IDOK);
			return TRUE;
		}
		if (LOWORD(wParam) == IDCANCEL) { EndDialog(hDlg,IDCANCEL); return TRUE; }
		break;
	}
	(void) lParam;
	return FALSE;
}

//
// File, Export LIF
//
#include "SAVEFILE.H"

static BOOL SaveLifImage(LPCTSTR szFile,const uint8_t *pbyVolume,size_t nSize)
{
	OUTPUTFILE out;
	HANDLE hFile;
	DWORD dwWritten = 0;
	BOOL bOk;

	hFile = BeginOutput(&out,szFile);
	bOk = hFile != INVALID_HANDLE_VALUE;
	if (bOk)
	{
		bOk = WriteFile(hFile,pbyVolume,(DWORD) nSize,&dwWritten,NULL) && dwWritten == nSize;
		bOk = FinishOutput(&out,hFile,bOk);
	}
	return bOk;
}

LRESULT OnFileExportLif(VOID)
{
	BOOL abChosen[MAX_RAMFILES];
	static CHAR szMsg[MAX_RAMFILES * (HP71_NAME + 2) + 1024];
	static TCHAR szText[ARRAYSIZEOF(szMsg)];
	CHAR szWhy[MAX_WHY];
	TCHAR szFile[MAX_PATH];
	OPENFILENAME ofn;
	uint8_t *pbyVolume;
	size_t nSize = 0;
	UINT i, nChosen = 0, nFirst = 0;
	BOOL bOk;

	if (bLoading) return 0;
	if (!bDocumentAvail)
	{
		InfoMessage(_T("Open a calculator first with the ") T_MENU_NEW _T(" or ") T_MENU_OPEN
					_T(" menu item. Then you can export its files to a LIF disk image."));
		return 0;
	}
	if (!ExportSnapshot(szWhy,sizeof(szWhy)))
	{
		snprintf(szMsg,sizeof(szMsg),"Nothing was exported: %s.",szWhy);
		TextFromAnsi(szMsg,szText,ARRAYSIZEOF(szText));
		InfoMessage(szText);
		return 0;
	}
	if (nExport == 0)
	{
		snprintf(szMsg,sizeof(szMsg),"The main memory of the HP-71B has no BASIC, LEX, binary, keyboard or FORTH file to export%s%s%s.",
				  szNotExported[0] ? " (" : "",szNotExported,szNotExported[0] ? " cannot go onto a LIF disk this way)" : "");
		TextFromAnsi(szMsg,szText,ARRAYSIZEOF(szText));
		InfoMessage(szText);
		return 0;
	}
	ZeroMemory(abChosen,sizeof(abChosen));
	pbExportChosen = abChosen;
	if (DialogBox(hApp,MAKEINTRESOURCE(IDD_EXPORTLIF),hWnd,ExportProc) != IDOK)
	{
		ExportClear();
		return 0;
	}
	for (i = 0; i < nExport; ++i) if (abChosen[i]) { if (nChosen++ == 0) nFirst = i; }
	if (nChosen == 0) { ExportClear(); return 0; }
	if (nChosen == 1) TextFromAnsi(aExport[nFirst].name,szFile,ARRAYSIZEOF(szFile) - 4);
	else lstrcpy(szFile,_T("EMU71"));
	lstrcat(szFile,_T(".lif"));
	ZeroMemory(&ofn,sizeof(ofn));
	ofn.lStructSize = sizeof(ofn);
	ofn.hwndOwner = hWnd;
	ofn.lpstrFilter = _T("LIF Disk Images (*.lif;*.dat)\0*.lif;*.dat\0All Files (*.*)\0*.*\0");
	ofn.nFilterIndex = 1;
	ofn.lpstrDefExt = _T("lif");
	ofn.lpstrFile = szFile;
	ofn.nMaxFile = ARRAYSIZEOF(szFile);
	ofn.lpstrTitle = _T("Export LIF");
	ofn.Flags = OFN_EXPLORER|OFN_HIDEREADONLY|OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST;
	if (!GetSaveFileName(&ofn)) { ExportClear(); return 0; }
	pbyVolume = ExportVolume(abChosen,&nSize,szWhy,sizeof(szWhy));
	if (pbyVolume == NULL)
	{
		snprintf(szMsg,sizeof(szMsg),"Nothing was exported: %s.",szWhy);
		TextFromAnsi(szMsg,szText,ARRAYSIZEOF(szText));
		AbortMessage(szText);
		ExportClear();
		return 0;
	}
	bOk = SaveLifImage(szFile,pbyVolume,nSize);
	free(pbyVolume);
	if (bOk)
	{
		CHAR szNames[MAX_RAMFILES * (HP71_NAME + 2)];

		szNames[0] = 0;
		for (i = 0; i < nExport; ++i)
		{
			if (!abChosen[i]) continue;
			if (szNames[0]) lstrcatA(szNames,", ");
			lstrcatA(szNames,aExport[i].name);
		}
		snprintf(szMsg,sizeof(szMsg),"The LIF disk image has %u file%s: %s.\n\nLoad it with " MENU_LOADPROG ", or put it "
				  "into a drive with " MENU_DRIVES ".",nChosen,nChosen == 1 ? "" : "s",szNames);
		TextFromAnsi(szMsg,szText,ARRAYSIZEOF(szText));
		InfoMessage(szText);
	}
	else
	{
		lstrcpy(szText,_T("The LIF disk image could not be written: check the folder and the name."));
		AbortMessage(szText);
	}
	ExportClear();
	return 0;
}
#endif // EMUPLUS_PORT_ANDROID
#endif

#ifndef EMUPLUS_PORT_WEB
//################
//#
//#    Edit, Paste
//#
//################

// A text of one line goes into the display as ever: END LINE stays the user's
// key. Several lines are keyed in one by one, each with END LINE, the next when
// the calculator is back at its command line. Empty lines are left out. What
// cannot go in is told.

#define PASTE_REST		1500				// ms to come to rest before anything is typed

static const CHAR szPasteBusy[] = "The calculator is busy: nothing was pasted. Paste again when the cursor blinks.";

static VOID PasteTell(LPCSTR szText)
{
	TCHAR szWide[MAX_WHY];

	TextFromAnsi(szText,szWide,ARRAYSIZEOF(szWide));
	InfoMessage(szWide);
	return;
}

// The text of the clipboard, NULL when there is none. To be freed. The HP-71B
// takes the characters from blank to '~': a tab and a non-breaking space become
// a blank. Any other character is not guessed at: szBad says which it is and
// where, and is empty when all can go in
static LPSTR ClipboardText(LPTSTR szBad)
{
	HANDLE hClip;
	LPSTR szText = NULL;
	LPCWSTR szWide, p;
#ifdef EMUPLUS_PORT_ANDROID
	TCHAR szChar[7];						// its text is narrow
#else
	TCHAR szChar[3];
#endif
	DWORD dwCode = 0;
	UINT n = 0, nRow = 1, nBadRow = 0, nLines = 0;
	BOOL bInLine = FALSE;
	WCHAR c;

	szBad[0] = 0;
	if (!IsClipboardFormatAvailable(CF_UNICODETEXT) || !OpenClipboard(hWnd)) return NULL;
	if ((hClip = GetClipboardData(CF_UNICODETEXT)) != NULL && (szWide = (LPCWSTR) GlobalLock(hClip)) != NULL)
	{
		for (p = szWide; *p != 0; ++p) { }
		if ((szText = (LPSTR) malloc((size_t) (p - szWide) + 1)) != NULL)
		{
			p = szWide;
			if (*p == 0xFEFF) ++p;				// a byte order mark
			for (; (c = *p) != 0; ++p)
			{
				if (c == L'\t' || c == 0xA0) c = L' ';
				if (c == L'\r' || c == L'\n')
				{
					if (c == L'\n' || p[1] != L'\n') ++nRow;
					bInLine = FALSE;
				}
				else if (c != L' ' && !bInLine)
				{
					bInLine = TRUE;
					++nLines;				// lines with something in them
				}
				if ((c < 32 || c > 126) && c != L'\r' && c != L'\n' && nBadRow == 0)
				{
					nBadRow = nRow;
					szChar[0] = (TCHAR) c;
					szChar[1] = 0;
					dwCode = c;
					if (c >= 0xD800 && c < 0xDC00 && p[1] >= 0xDC00 && p[1] < 0xE000)
					{
						szChar[1] = (TCHAR) p[1];
						szChar[2] = 0;
						dwCode = 0x10000 + ((DWORD) (c - 0xD800) << 10) + (p[1] - 0xDC00);
					}
				}
				szText[n++] = (CHAR) c;
			}
			szText[n] = 0;
			if (nBadRow != 0)
			{
#ifdef EMUPLUS_PORT_ANDROID
				AndroidCharText(dwCode,szChar);
#endif
				if (nLines > 1)
					wsprintf(szBad,_T("Line %u of the text has a character that the HP-71B does not take: \"%s\" (U+%04X). Nothing was pasted."),
							 nBadRow,szChar,(UINT) dwCode);
				else
					wsprintf(szBad,_T("The text has a character that the HP-71B does not take: \"%s\" (U+%04X). Nothing was pasted."),
							 szChar,(UINT) dwCode);
			}
		}
		GlobalUnlock(hClip);
	}
	CloseClipboard();
	return szText;
}

// The next line of the text, *ps behind its end: CR, LF or both. FALSE behind
// the last one. *pn is its length, 0 for a line of blanks only
static BOOL NextLine(LPCSTR *ps,LPCSTR *pszLine,size_t *pn)
{
	LPCSTR p = *ps, q;

	if (*p == 0) return FALSE;
	*pszLine = p;
	while (*p != 0 && *p != '\r' && *p != '\n') ++p;
	*pn = (size_t) (p - *pszLine);
	for (q = *pszLine; q < p && (*q == ' ' || *q == '\t'); ++q) { }
	if (q == p) *pn = 0;
	if (*p == '\r') ++p;
	if (*p == '\n') ++p;
	*ps = p;
	return TRUE;
}

// The calculator is on and rests with the cursor in a line; SM_SLEEP then.
// An off calculator is switched on, as Paste always did
static BOOL PasteRest(VOID)
{
	DWORD t = GetTickCount(), rest = 0;

	if (!(Chipset.dd[MASTER].IORam[DD1CTL & 0xFF] & WKE))
	{
		KeyboardEvent(TRUE,ROW_ON,COL_ON);
		Sleep(dwWakeupDelay);
		KeyboardEvent(FALSE,ROW_ON,COL_ON);
	}
	while (GetTickCount() - t < PASTE_REST)
	{
		if (Chipset.Shutdn && !Chipset.SoftInt && !Chipset.bShutdnWake)
		{
			if (rest == 0) rest = GetTickCount();
			else if (GetTickCount() - rest >= 50)
			{
				if (WaitForSleepState()) return FALSE;
				if ((Chipset.dd[MASTER].IORam[DD1CTL & 0xFF] & DON) && !(Read2(A_DSPSTA + 4) & CurOff)) return TRUE;
				CpuRun();
				rest = 0;
			}
		}
		else rest = 0;
		Sleep(1);
	}
	return FALSE;
}

// One line at the cursor, as OnStackPaste() writes a text: what stands behind
// it stays
static VOID WriteAtCursor(LPCSTR szLine,UINT n)
{
	BYTE aNib[2 * N_DSPCHARS], aSta[2];
	DWORD dwCursor = Read2(A_CURSOR);
	UINT i;

	for (i = 0; i < n; ++i)
	{
		aNib[2 * i] = (BYTE) (szLine[i] & 15);
		aNib[2 * i + 1] = (BYTE) ((szLine[i] >> 4) & 15);
	}
	Nwrite(aNib,A_DSPBFS + 2 * dwCursor,2 * n);
	Write2(A_CURSOR,(BYTE) MIN(dwCursor + n,N_DSPCHARS - 1));
	Npeek(aSta,A_DSPSTA + 3,sizeof(aSta));
	aSta[0] &= ~BitsOK;
	aSta[1] &= ~(CurOff | UpdOff);
	Nwrite(aSta,A_DSPSTA + 3,sizeof(aSta));
	return;
}

// Several lines, the calculator at its empty command line in SM_SLEEP. szWhy,
// MAX_WHY characters, stays empty when all went in, else it says where it stopped
static VOID TypeLines(LPCSTR szText,UINT nLines,LPSTR szWhy)
{
	CHAR szLine[HP71_LINE + 1], szShown[N_DSPCHARS + 1], szTap[MAX_WHY];	// TapKey says more than the display holds
	LPCSTR p = szText, pLine;
	size_t n;
	UINT nRow = 0, nDone = 0;

	bLoading = TRUE;
	ProgressBegin("The pasted text",nLines);
	if (hProgress != NULL) SetWindowTextA(hProgress,"Paste");
	while (NextLine(&p,&pLine,&n))
	{
		++nRow;
		if (n == 0) continue;
		PumpProgress();						// the dialog repaints, and takes Cancel
		if (bCancelLoad)
		{
			sprintf(szWhy,"Pasting was stopped before line %u of the text. That line and the ones after it were not typed.",nRow);
			break;
		}
		ProgressStep(nDone);
		memcpy(szLine,pLine,n);
		szLine[n] = 0;
		PasteLine(szLine);
		szWhy[0] = 0;
		szTap[0] = 0;
		// END LINE as Load Program presses it: again when the line still stands there untouched
		(VOID) EndLine(szLine,szTap,sizeof(szTap));
		// the key woke it and it did not come to rest (TapKey says which): it is
		// still working, and nobody has refused the line
		if (strncmp(szTap,"the HP-71B did not become idle",30) == 0)
		{
			if (++nDone < nLines)
				sprintf(szWhy,"Pasting stopped at line %u of the text: the HP-71B is still busy with it. The lines after it were not typed.",nRow);
			break;
		}
		CommandLine(szShown,sizeof(szShown));
		if (AtCommandLine() && !ProgramRuns()) { ++nDone; continue; }
		// the last line may leave something in the display: an error is told,
		// and so is a line the calculator did not take
		if (++nDone == nLines && strncmp(szShown,"ERR:",4) != 0 && !LineShown(szLine)) break;
		sprintf(szWhy,"Pasting stopped at line %u of the text: the HP-71B shows \"%s\".%s",nRow,szShown,
				nDone < nLines ? " The lines after it were not typed." : "");
		break;
	}
	ProgressEnd();
	CpuRun();								// the clock of the calculator goes on
	bLoading = FALSE;
	return;
}

//
// ID_STACK_PASTE
//
LRESULT OnEditPaste(VOID)
{
	CHAR szWhy[MAX_WHY], szShown[N_DSPCHARS + 1];
	LPSTR szText;
	LPCSTR p, pLine, pOne = NULL;
	size_t n, nOne = 0, nLong = 0;
	UINT nRow = 0, nLongRow = 0, nLines = 0;
	DWORD dwRoom;
	TCHAR szBad[256];

	if (bLoading) return 0;
	if ((szText = ClipboardText(szBad)) == NULL)
	{
		MessageBeep(MB_OK);
		return 0;
	}
	if (szBad[0] != 0)
	{
		free(szText);
		InfoMessage(szBad);
		return 0;
	}
	for (p = szText; NextLine(&p,&pLine,&n); )
	{
		++nRow;
		if (n == 0) continue;
		++nLines;
		pOne = pLine;
		nOne = n;
		if (n > HP71_LINE && nLongRow == 0) { nLongRow = nRow; nLong = n; }
	}
	if (nLines == 0)
	{
		MessageBeep(MB_OK);
		free(szText);
		return 0;
	}

	// one message at the most, and it comes last: the calculator runs again then
	szWhy[0] = 0;
	if (nLines > 1 && nLongRow != 0)
	{
		sprintf(szWhy,"Line %u of the text has %u characters, a line of the HP-71B takes %u. Nothing was pasted.",
				nLongRow,(UINT) nLong,(UINT) HP71_LINE);
	}
	else
	{
		SuspendDebugger();						// suspend debugger
		bDbgAutoStateCtrl = FALSE;				// disable automatic debugger state control

		if (nState != SM_RUN || !PasteRest())
			strcpy(szWhy,szPasteBusy);
		else if (nLines == 1)
		{
			dwRoom = N_DSPCHARS - Read2(A_CURSOR);
			if (nOne > HP71_LINE || nOne > dwRoom)
				sprintf(szWhy,"The text has %u characters, the line of the HP-71B takes %u more. Nothing was pasted.",
						(UINT) nOne,(UINT) MIN(dwRoom,HP71_LINE));
			else
				WriteAtCursor(pOne,(UINT) nOne);
		}
		else
		{
			CommandLine(szShown,sizeof(szShown));
			if (!AtCommandLine() || ProgramRuns() || strcmp(szShown,">") != 0)
				sprintf(szWhy,"Several lines go into an empty command line only, and the HP-71B shows \"%s\". "
						"Nothing was pasted.",szShown);
			else TypeLines(szText,nLines,szWhy);
		}

		CpuRun();
		while (nState != nNextState) Sleep(0);
		bDbgAutoStateCtrl = TRUE;				// enable automatic debugger state control
		ResumeDebugger();
	}

	free(szText);
	if (szWhy[0] != 0) PasteTell(szWhy);
	return 0;
}
#endif
