/*
 *   Emu42.c
 *
 *   This file is part of Emu42
 *
 *   Copyright (C) 2004 Christoph Gieﬂelink
 *
 */
#include "pch.h"
#include "resource.h"
#include "Emu42.h"
#include "io.h"
#include "kml.h"
#include "debugger.h"
#include "registers.h"
#include "REGWIN.H"
#include "scalewin.h"
#include "DARKMODE.H"

#ifndef ENDSESSION_CRITICAL
#define ENDSESSION_CRITICAL 0x40000000L  // older Windows SDKs
#endif

#include "PLUSVER.H"

#ifdef _DEBUG
static LPCTSTR szAboutVersion = PLUS_TITLE_T _T(" Debug");
#else
static LPCTSTR szAboutVersion = PLUS_TITLE_T;
#endif
LPTSTR szAppName = _T("Emu42");				// application name for DDE server
LPTSTR szTopic   = _T("Stack");				// topic for DDE server
LPTSTR szTitle   = NULL;

static const LPCTSTR szLicence =
	_T("This program is free software; you can redistribute it and/or modify\r\n")
	_T("it under the terms of the GNU General Public License as published by\r\n")
	_T("the Free Software Foundation; either version 2 of the License, or\r\n")
	_T("(at your option) any later version.\r\n")
	_T("\r\n")
	_T("This program is distributed in the hope that it will be useful,\r\n")
	_T("but WITHOUT ANY WARRANTY; without even the implied warranty of\r\n")
	_T("MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.\r\n")
	_T("See the GNU General Public License for more details.\r\n")
	_T("\r\n")
	_T("You should have received a copy of the GNU General Public License along\r\n")
	_T("with this program; if not, write to the Free Software Foundation, Inc.,\r\n")
	_T("51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.\r\n")
	_T("\r\n")
	_T("Emu42+ is a modified version of Emu42. It includes the face renderer,\r\n")
	_T("which is licensed under the same terms. The source code is published\r\n")
	_T("with each release.");

static BOOL bOwnCursor = FALSE;
static BOOL bTitleBar = TRUE;
static BOOL bMouseButton = FALSE;


CRITICAL_SECTION csGDILock;					// critical section for hWindowDC
CRITICAL_SECTION csLcdLock;					// critical section for display update
CRITICAL_SECTION csKeyLock;					// critical section for key scan
CRITICAL_SECTION csIOLock;					// critical section for I/O access
CRITICAL_SECTION csT1Lock;					// critical section for timer1 access
CRITICAL_SECTION csT2Lock;					// critical section for timer2 access
CRITICAL_SECTION csSlowLock;				// critical section for speed slow down
CRITICAL_SECTION csDbgLock;					// critical section for	debugger purpose
INT              nArgc;						// no. of command line arguments
LPCTSTR          *ppArgv;					// command line arguments
LARGE_INTEGER    lFreq;						// high performance counter frequency
DWORD            idDdeInst;					// DDE server id
UINT             uCF_HpObj;					// DDE clipboard format
HANDLE           hThread;
HANDLE           hEventShutdn;				// event handle to stop cpu thread

HINSTANCE        hApp = NULL;
HWND             hWnd = NULL;
HWND             hDlgDebug = NULL;			// handle for debugger dialog
HWND             hDlgFind = NULL;			// handle for debugger find dialog
HWND             hDlgProfile = NULL;		// handle for debugger profile dialog
HWND             hDlgRplObjView = NULL;		// handle for debugger rpl object viewer
HDC              hWindowDC = NULL;
HPALETTE         hPalette = NULL;
HPALETTE         hOldPalette = NULL;		// old palette of hWindowDC
DWORD            dwTColor = (DWORD) -1;		// transparency color
DWORD            dwTColorTol = 0;			// transparency color tolerance
HRGN             hRgn = NULL;
HCURSOR          hCursorArrow = NULL;
HCURSOR          hCursorHand = NULL;
UINT             uWaveDevId = WAVE_MAPPER;	// default audio device
DWORD            dwWakeupDelay = 200;		// ON key hold time to switch on calculator
BOOL             bAutoSave = FALSE;
BOOL             bAutoSaveOnExit = TRUE;
BOOL             bSaveDefConfirm = TRUE;	// yes
BOOL             bStartupBackup = FALSE;
BOOL             bAlwaysDisplayLog = TRUE;
BOOL             bLoadObjectWarning = TRUE;
BOOL             bShowTitle = TRUE;			// show main window title bar
BOOL             bShowMenu = TRUE;			// show main window menu bar
BOOL             bAlwaysOnTop = FALSE;		// emulator window always on top
BOOL             bActFollowsMouse = FALSE;	// emulator window activation follows mouse
BOOL             bClientWinMove = FALSE;	// emulator window can be moved over client area
BOOL             bSingleInstance = FALSE;	// multiple emulator instances allowed


//################
//#
//#    Window Status
//#
//################

VOID SetWindowTitle(LPCTSTR szString)
{
	TCHAR caption[MAX_PATH + 32];
	free(szTitle);
	szTitle = szString ? DuplicateString(szString) : NULL;
	_sntprintf(caption, ARRAYSIZEOF(caption)-1, _T("%s - ") PLUS_PRODUCT_T,
	           szString && *szString ? szString : _T("Untitled"));
	caption[ARRAYSIZEOF(caption)-1] = 0;
	SetWindowText(hWnd, caption);
}

VOID ForceForegroundWindow(HWND hWnd)
{
	// force window to foreground
	DWORD dwEmuThreadID = GetCurrentThreadId();
	DWORD dwActThreadID = GetWindowThreadProcessId(GetForegroundWindow(),NULL);

	AttachThreadInput(dwEmuThreadID,dwActThreadID,TRUE);
	SetForegroundWindow(hWnd);
	AttachThreadInput(dwEmuThreadID,dwActThreadID,FALSE);
	return;
}

static __inline VOID UpdateWindowBars(VOID)
{
	DWORD dwStyle;
	HMENU hMenu;

	BOOL bUpdate = FALSE;					// no update

	// get current title bar style
	dwStyle = (DWORD) GetWindowLongPtr(hWnd,GWL_STYLE);
	if ((bTitleBar = (bShowTitle || bDocumentAvail == FALSE)))
	{
		// title bar off
		if ((dwStyle & STYLE_TITLE) != STYLE_TITLE)
		{
			SetWindowLongPtr(hWnd,GWL_STYLE,(dwStyle & ~STYLE_NOTITLE) | STYLE_TITLE);
			bUpdate = TRUE;
		}
	}
	else
	{
		// title bar on
		if ((dwStyle & STYLE_NOTITLE) != STYLE_NOTITLE)
		{
			SetWindowLongPtr(hWnd,GWL_STYLE,(dwStyle & ~STYLE_TITLE) | STYLE_NOTITLE);
			bUpdate = TRUE;
		}
	}

	hMenu = GetMenu(hWnd);					// get system menu
	if (bShowMenu || bDocumentAvail == FALSE)
	{
		if (hMenu == NULL)					// menu off
		{
			// restore menu bar
			SetMenu(hWnd,LoadMenu(hApp,MAKEINTRESOURCE(IDR_MENU)));
			bUpdate = TRUE;
		}
	}
	else
	{
		if (hMenu != NULL)					// menu on
		{
			// close menu bar
			SetMenu(hWnd,NULL);
			VERIFY(DestroyMenu(hMenu));
			bUpdate = TRUE;
		}
	}

	if (dwTColor != (DWORD) -1)				// prepare background bitmap with transparency
	{
		if (!bTitleBar && GetMenu(hWnd) == NULL && !IsZoomed(hWnd))
		{
			if (hRgn == NULL)
			{
				EnterCriticalSection(&csGDILock); // solving NT GDI problems
				{
					// enable background bitmap transparency
					hRgn = ScaleIsActive()			// resizable window: the region of the scaled skin
							 ? ScaleCreateRegion()
							 : CreateRgnFromBitmap((HBITMAP) GetCurrentObject(hMainDC,OBJ_BITMAP),
												   dwTColor,
												   dwTColorTol);
					if (hRgn != NULL)		// region definition successful
					{
						if (!ScaleIsActive())	// that region is in pixels of the skin
						{
							OffsetRgn(hRgn,-(INT) nBackgroundX,-(INT) nBackgroundY);
						}
						SetWindowRgn(hWnd,hRgn,TRUE);
					}
					else					// region definition failed
					{
						// disable transparency
						dwTColor = (DWORD) -1;
					}
					GdiFlush();
				}
				LeaveCriticalSection(&csGDILock);
			}
		}
		else
		{
			if (hRgn != NULL)				// region active
			{
				EnterCriticalSection(&csGDILock); // solving NT GDI problems
				{
					// disable background bitmap transparency
					SetWindowRgn(hWnd,NULL,TRUE);
					hRgn = NULL;

					GdiFlush();
				}
				LeaveCriticalSection(&csGDILock);
			}
		}
	}

	if (bUpdate)							// changed state of title or menu bar
	{
		ResizeWindow();						// resize & redraw window
	}
	return;
}



//################
//#
//#    Clipboard Tool
//#
//################

VOID CopyItemsToClipboard(HWND hWnd)		// save selected Listbox Items to Clipboard
{
	LONG  i;
	LPINT lpnCount;

	// get number of selections
	if ((i = (LONG) SendMessage(hWnd,LB_GETSELCOUNT,0,0)) == 0)
		return;								// no items selected

	if ((lpnCount = (LPINT) malloc(i * sizeof(INT))) != NULL)
	{
		LPTSTR lpszData;
		HANDLE hClipObj;
		LONG j,lMem = 0;

		// get indexes of selected items
		i = (LONG) SendMessage(hWnd,LB_GETSELITEMS,i,(LPARAM) lpnCount);
		for (j = 0;j < i;++j)				// scan all selected items
		{
			// calculate total amount of characters
			lMem += (LONG) SendMessage(hWnd,LB_GETTEXTLEN,lpnCount[j],0) + 2;
		}
		// allocate clipboard data
		if ((hClipObj = GlobalAlloc(GMEM_MOVEABLE,(lMem + 1) * sizeof(*lpszData))) != NULL)
		{
			if ((lpszData = (LPTSTR) GlobalLock(hClipObj)))
			{
				for (j = 0;j < i;++j)		// scan all selected items
				{
					lpszData += SendMessage(hWnd,LB_GETTEXT,lpnCount[j],(LPARAM) lpszData);
					*lpszData++ = _T('\r');
					*lpszData++ = _T('\n');
				}
				*lpszData = 0;				// set EOS
				GlobalUnlock(hClipObj);		// unlock memory
			}

			if (OpenClipboard(hWnd))
			{
				if (EmptyClipboard())
					#if defined _UNICODE
						SetClipboardData(CF_UNICODETEXT,hClipObj);
					#else
						SetClipboardData(CF_TEXT,hClipObj);
					#endif
				else
					GlobalFree(hClipObj);
				CloseClipboard();
			}
			else							// clipboard open failed
			{
				GlobalFree(hClipObj);
			}
		}
		free(lpnCount);						// free item table
	}
	return;
}



//################
//#
//#    Settings
//#
//################

// The scaling options follow Allow Scaling.
static VOID EnableScaleSettings(HWND hDlg)
{
	BOOL bEnable = IsDlgButtonChecked(hDlg,IDC_ALLOWSCALING) == BST_CHECKED;

	EnableWindow(GetDlgItem(hDlg,IDC_LOCKPROPORTIONS),bEnable);
	EnableWindow(GetDlgItem(hDlg,IDC_SCALESCREENSMOOTHLY),bEnable);
	EnableWindow(GetDlgItem(hDlg,IDC_SNAPTOINTEGER),bEnable);
	EnableWindow(GetDlgItem(hDlg,IDC_ALLOWSCREENPIXELSTRETCHING),bEnable);
	EnableWindow(GetDlgItem(hDlg,IDC_ALLOWDIGITSPACINGSTRETCHING),bEnable);
	return;
}

static INT_PTR CALLBACK SettingsProc(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
	TCHAR cPort[8];
	LONG  i;
	UINT  uDevId;
	HWND  hWndInsertAfter;

	switch (message)
	{
	case WM_INITDIALOG:
		// init speed checkbox
		CheckDlgButton(hDlg,IDC_REALSPEED,bRealSpeed);
		CheckDlgButton(hDlg,IDC_SHOWTITLE,bShowTitle);
		CheckDlgButton(hDlg,IDC_SHOWMENU,bShowMenu);
		CheckDlgButton(hDlg,IDC_ALWAYSONTOP,bAlwaysOnTop);
		CheckDlgButton(hDlg,IDC_ACTFOLLOWSMOUSE,bActFollowsMouse);
		CheckDlgButton(hDlg,IDC_SINGLEINSTANCE,bSingleInstance);
		CheckDlgButton(hDlg,IDC_AUTOSAVE,bAutoSave);
		CheckDlgButton(hDlg,IDC_AUTOSAVEONEXIT,bAutoSaveOnExit);
		CheckDlgButton(hDlg,IDC_OBJECTLOADWARNING,bLoadObjectWarning);
		CheckDlgButton(hDlg,IDC_ALWAYSDISPLOG,bAlwaysDisplayLog);
		// Style
		CheckDlgButton(hDlg,IDC_ALLOWSCALING,bAllowScaling);
		CheckDlgButton(hDlg,IDC_LOCKPROPORTIONS,bLockProportions);
		CheckDlgButton(hDlg,IDC_SCALESCREENSMOOTHLY,bScaleScreenSmoothly);
		CheckDlgButton(hDlg,IDC_SNAPTOINTEGER,bSnapToInteger);
		CheckDlgButton(hDlg,IDC_ALLOWSCREENPIXELSTRETCHING,bAllowScreenPixelStretching);
		CheckDlgButton(hDlg,IDC_ALLOWDIGITSPACINGSTRETCHING,bAllowDigitSpacingStretching);
		EnableScaleSettings(hDlg);
		// set disassembler mode
		CheckDlgButton(hDlg,(disassembler_mode == HP_MNEMONICS) ? IDC_DISASM_HP : IDC_DISASM_CLASS,BST_CHECKED);
		// set sound slider
		SendDlgItemMessage(hDlg,IDC_SOUND_SLIDER,TBM_SETRANGE,FALSE,MAKELONG(0,255));
		SendDlgItemMessage(hDlg,IDC_SOUND_SLIDER,TBM_SETTICFREQ,256/8,0);
		SendDlgItemMessage(hDlg,IDC_SOUND_SLIDER,TBM_SETPOS,TRUE,dwWaveVol);
		// set sound device
		SetSoundDeviceList(GetDlgItem(hDlg,IDC_SOUND_DEVICE),uWaveDevId);
		// UDP infrared printer settings
		SetDlgItemText(hDlg,IDC_IR_ADDR,szUdpServer);
		wsprintf(cPort,_T("%u"),wUdpPort);
		SetDlgItemText(hDlg,IDC_IR_PORT,cPort);
		return TRUE;
	case WM_COMMAND:
		if (LOWORD(wParam) == IDC_ALLOWSCALING && HIWORD(wParam) == BN_CLICKED)
		{
			EnableScaleSettings(hDlg);		// the other Style settings follow it
		}
		switch (LOWORD(wParam))
		{
		case IDOK:
			// get speed checkbox value
			bRealSpeed = IsDlgButtonChecked(hDlg,IDC_REALSPEED);
			bShowTitle = IsDlgButtonChecked(hDlg,IDC_SHOWTITLE);
			bShowMenu = IsDlgButtonChecked(hDlg,IDC_SHOWMENU);
			bAlwaysOnTop = IsDlgButtonChecked(hDlg,IDC_ALWAYSONTOP);
			bActFollowsMouse = IsDlgButtonChecked(hDlg,IDC_ACTFOLLOWSMOUSE);
			bSingleInstance = IsDlgButtonChecked(hDlg,IDC_SINGLEINSTANCE);
			bAutoSave = IsDlgButtonChecked(hDlg,IDC_AUTOSAVE);
			bAutoSaveOnExit = IsDlgButtonChecked(hDlg,IDC_AUTOSAVEONEXIT);
			bLoadObjectWarning = IsDlgButtonChecked(hDlg,IDC_OBJECTLOADWARNING);
			bAlwaysDisplayLog = IsDlgButtonChecked(hDlg,IDC_ALWAYSDISPLOG);
			// Style
			bAllowScaling = IsDlgButtonChecked(hDlg,IDC_ALLOWSCALING);
			bLockProportions = IsDlgButtonChecked(hDlg,IDC_LOCKPROPORTIONS);
			bScaleScreenSmoothly = IsDlgButtonChecked(hDlg,IDC_SCALESCREENSMOOTHLY);
			bSnapToInteger = IsDlgButtonChecked(hDlg,IDC_SNAPTOINTEGER);
			bAllowScreenPixelStretching = IsDlgButtonChecked(hDlg,IDC_ALLOWSCREENPIXELSTRETCHING);
			bAllowDigitSpacingStretching = IsDlgButtonChecked(hDlg,IDC_ALLOWDIGITSPACINGSTRETCHING);
			SetSpeed(bRealSpeed);			// set speed
			// set disassembler mode
			disassembler_mode = IsDlgButtonChecked(hDlg,IDC_DISASM_HP) ? HP_MNEMONICS : CLASS_MNEMONICS;
			// set sound data
			dwWaveVol = (DWORD) SendDlgItemMessage(hDlg,IDC_SOUND_SLIDER,TBM_GETPOS,0,0);
			i = (LONG) SendDlgItemMessage(hDlg,IDC_SOUND_DEVICE,CB_GETCURSEL,0,0);
			uDevId = (UINT) SendDlgItemMessage(hDlg,IDC_SOUND_DEVICE,CB_GETITEMDATA,i,0);
			if (uWaveDevId != uDevId)		// sound device id changed
			{
				UINT nActState;

				uWaveDevId = uDevId;		// set new sound device id

				nActState = SwitchToState(SM_SLEEP);

				// restart sound engine with new device id
				SoundClose();				// close waveform-audio output device
				SoundOpen(uWaveDevId);		// open waveform-audio output device

				SwitchToState(nActState);
			}
			// UDP infrared printer settings
			GetDlgItemText(hDlg,IDC_IR_ADDR,szUdpServer,ARRAYSIZEOF(szUdpServer));
			GetDlgItemText(hDlg,IDC_IR_PORT,cPort,ARRAYSIZEOF(cPort));
			wUdpPort = (WORD) _ttoi(cPort);
			ResetUdp();						// invalidate saved UDP address
			// set window Z order
			hWndInsertAfter = bAlwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST;
			SetWindowPos(hWnd,hWndInsertAfter,0,0,0,0,SWP_NOMOVE | SWP_NOSIZE);
			if (hDlgDebug != NULL)
			{
				SetWindowPos(GetLastActivePopup(hDlgDebug),hWndInsertAfter,0,0,0,0,SWP_NOMOVE | SWP_NOSIZE);
			}
			InvalidateRect(hWnd,NULL,TRUE);
			// no break
		case IDCANCEL:
			EndDialog(hDlg, LOWORD(wParam));
		}
		break;
	}
	return FALSE;
	UNREFERENCED_PARAMETER(lParam);
}


//################
//#
//#    Save Helper
//#
//################

//
// UINT SaveChanges(BOOL bAuto);
// Return code :
// IDYES    File successfuly saved
// IDNO     File not saved
// IDCANCEL Cancel command
//
static UINT SaveChanges(BOOL bAuto)
{
	UINT uReply;

	if (bDocumentAvail == FALSE) return IDNO;

	if (bAuto)
		uReply = IDYES;
	else
	{
		UINT uStyle = bSaveDefConfirm ? 0 : MB_DEFBUTTON2;
		uReply = YesNoCancelMessage(_T("Do you want to save changes?"),uStyle);
	}

	if (uReply != IDYES) return uReply;

	if (szCurrentFilename[0] && SaveDocument())
	{
		MruAdd(szCurrentFilename);
		return IDYES;
	}
	// Offer Save As also when the current file could not be replaced.
	if (!GetSaveAsFilename() || !SaveDocumentAs(szBufferFilename)) return IDCANCEL;
	MruAdd(szBufferFilename);
	return IDYES;
}



//################
//#
//#    Message Handlers
//#
//################

//
// WM_CREATE
//
static LRESULT OnCreate(HWND hWindow)
{
	InitializeCriticalSection(&csGDILock);
	InitializeCriticalSection(&csLcdLock);
	InitializeCriticalSection(&csKeyLock);
	InitializeCriticalSection(&csIOLock);
	InitializeCriticalSection(&csT1Lock);
	InitializeCriticalSection(&csT2Lock);
	InitializeCriticalSection(&csSlowLock);
	InitializeCriticalSection(&csDbgLock);

	// load cursors
	hCursorArrow = LoadCursor(NULL,IDC_ARROW);
	hCursorHand  = LoadCursor(NULL,IDC_HAND);
	if (hCursorHand == NULL)
	{
		// for Win95, NT4.0
		bOwnCursor = ((hCursorHand = CreateHandCursor()) != NULL);
	}

	hWnd = hWindow;
	hWindowDC = GetDC(hWnd);
	return 0;
}

//
// WM_DESTROY
//
static LRESULT OnDestroy(HWND hWindow)
{
	DragAcceptFiles(hWnd,FALSE);			// no WM_DROPFILES message any more
	SwitchToState(SM_RETURN);				// exit emulation thread
	SetWindowTitle(NULL);					// free memory of title
	ReleaseDC(hWnd, hWindowDC);
	hWindowDC = NULL;						// hWindowDC isn't valid any more
	hWnd = NULL;

	if (bOwnCursor)							// destroy hand cursor
	{
		DestroyCursor(hCursorHand);
		bOwnCursor = FALSE;
	}

	DeleteCriticalSection(&csGDILock);
	DeleteCriticalSection(&csLcdLock);
	DeleteCriticalSection(&csKeyLock);
	DeleteCriticalSection(&csIOLock);
	DeleteCriticalSection(&csT1Lock);
	DeleteCriticalSection(&csT2Lock);
	DeleteCriticalSection(&csSlowLock);
	DeleteCriticalSection(&csDbgLock);

	#if defined _USRDLL						// DLL version
		DLLDestroyWnd();					// cleanup system
	#else									// EXE version
		PostQuitMessage(0);					// exit message loop
	#endif
	return 0;
	UNREFERENCED_PARAMETER(hWindow);
}

//
// WM_PAINT
//
static LRESULT OnPaint(HWND hWindow)
{
	PAINTSTRUCT Paint;
	HDC hPaintDC;

	UpdateWindowBars();						// update visibility of title and menu bar

	hPaintDC = BeginPaint(hWindow, &Paint);
	if (IsZoomed(hWindow) && hMainDC)
	{
		RECT content;
		int saved = SaveDC(hPaintDC);
		ScaleContentRect(&content);
		ExcludeClipRect(hPaintDC,content.left,content.top,content.right,content.bottom);
		FillRect(hPaintDC,&Paint.rcPaint,(HBRUSH)GetStockObject(BLACK_BRUSH));
		RestoreDC(hPaintDC,saved);
		OffsetRect(&Paint.rcPaint,-nFaceLeft,-nFaceTop);
	}
	if (ScaleIsActive())
	{
		ScalePaintRect(&Paint.rcPaint);
		EndPaint(hWindow,&Paint);
		return 0;
	}
	if (hMainDC != NULL)
	{
		INT nxSize,nySize;

		RECT face = {0,0,(LONG)nBackgroundW,(LONG)nBackgroundH};
		RECT rcMainPaint;
		IntersectRect(&Paint.rcPaint,&Paint.rcPaint,&face);
		rcMainPaint = Paint.rcPaint;
		rcMainPaint.left   += nBackgroundX;	// coordinates in source bitmap
		rcMainPaint.top    += nBackgroundY;
		rcMainPaint.right  += nBackgroundX;
		rcMainPaint.bottom += nBackgroundY;

		GetSizeLcdBitmap(&nxSize,&nySize);	// get LCD size

		EnterCriticalSection(&csGDILock);	// solving NT GDI problems
		{
			// redraw background bitmap
			BitBlt(hPaintDC, nFaceLeft + Paint.rcPaint.left, nFaceTop + Paint.rcPaint.top,
				   Paint.rcPaint.right-Paint.rcPaint.left, Paint.rcPaint.bottom-Paint.rcPaint.top,
				   hMainDC, rcMainPaint.left, rcMainPaint.top, SRCCOPY);
			// redraw display area
			BitBlt(hPaintDC, nFaceLeft + nLcdX - nBackgroundX, nFaceTop + nLcdY - nBackgroundY, nxSize, nySize,
				   hLcdDC, 0, 0, SRCCOPY);
			GdiFlush();
		}
		LeaveCriticalSection(&csGDILock);
		UpdateAnnunciators(0x7F);
		RefreshButtons(&rcMainPaint);
	}
	EndPaint(hWindow, &Paint);
	return 0;
}

// "Stack and Registers" is not there for the HP-28S; put it back behind "Debugger"
// for another calculator
static VOID RegistersMenu(HMENU hMenu,BOOL bShown)
{
	INT i,n = GetMenuItemCount(hMenu);

	if (!bShown)
	{
		DeleteMenu(hMenu,ID_TOOL_REGISTERS,MF_BYCOMMAND);
		return;
	}
	if (GetMenuState(hMenu,ID_TOOL_REGISTERS,MF_BYCOMMAND) != (UINT) -1) return;
	for (i = 0; i < n; ++i)
	{
		HMENU hSub = GetSubMenu(hMenu,i);

		if (GetMenuItemID(hMenu,i) == ID_TOOL_DEBUG)
			InsertMenu(hMenu,i + 1,MF_BYPOSITION | MF_STRING,ID_TOOL_REGISTERS,_T("Stack and &Registers..."));
		else if (hSub)
			RegistersMenu(hSub,TRUE);
	}
}

//
// WM_INITMENU
//
static LRESULT OnInitMenu(HMENU hMenu)
{
	// enable stack loading on HP28S and User Code loading on HP32SII and HP42S
	BOOL bObjectEnable = isObjectEn(cCurrentRomType);
	BOOL bStackCEnable = isStackCEn(cCurrentRomType);
	BOOL bStackPEnable = isStackPEn(cCurrentRomType);
	BOOL bRun          = nState == SM_RUN || nState == SM_SLEEP;

	UINT uObjectEnable = (bRun && bObjectEnable) ? MF_ENABLED : MF_GRAYED;
	UINT uStackCEnable = (bRun && bStackCEnable) ? MF_ENABLED : MF_GRAYED;
	UINT uStackPEnable = (bRun && bStackPEnable) ? MF_ENABLED : MF_GRAYED;
	UINT uRun          = bRun                    ? MF_ENABLED : MF_GRAYED;
	UINT uBackup       = bBackup                 ? MF_ENABLED : MF_GRAYED;

	EnableMenuItem(hMenu,ID_FILE_NEW,MF_ENABLED);
	EnableMenuItem(hMenu,ID_FILE_OPEN,MF_ENABLED);
	EnableMenuItem(hMenu,ID_FILE_SAVE,(bRun && szCurrentFilename[0]) ? MF_ENABLED : MF_GRAYED);
	EnableMenuItem(hMenu,ID_FILE_SAVEAS,uRun);
	EnableMenuItem(hMenu,ID_FILE_CLOSE,uRun);
	EnableMenuItem(hMenu,ID_OBJECT_LOAD,uObjectEnable);
	EnableMenuItem(hMenu,ID_OBJECT_SAVE,uObjectEnable);
	EnableMenuItem(hMenu,ID_VIEW_COPY,uRun);
	EnableMenuItem(hMenu,ID_STACK_COPY,uStackCEnable);
	EnableMenuItem(hMenu,ID_STACK_PASTE,uStackPEnable);
	EnableMenuItem(hMenu,ID_VIEW_RESET,uRun);
	EnableMenuItem(hMenu,ID_BACKUP_SAVE,uRun);
	EnableMenuItem(hMenu,ID_BACKUP_RESTORE,uBackup);
	EnableMenuItem(hMenu,ID_BACKUP_DELETE,uBackup);
	EnableMenuItem(hMenu,ID_VIEW_SCRIPT,uRun);
	EnableMenuItem(hMenu,ID_TOOL_DISASM,uRun);
	EnableMenuItem(hMenu,ID_TOOL_DEBUG,(bRun && nDbgState == DBG_OFF) ? MF_ENABLED : MF_GRAYED);
	RegistersMenu(hMenu,RegistersShown(cCurrentRomType));
	EnableMenuItem(hMenu,ID_TOOL_REGISTERS,uRun);
	EnableMenuItem(hMenu,ID_TOOL_MACRO_RECORD,(bRun && nMacroState == MACRO_OFF) ? MF_ENABLED : MF_GRAYED);
	EnableMenuItem(hMenu,ID_TOOL_MACRO_PLAY,(bRun && nMacroState == MACRO_OFF) ? MF_ENABLED : MF_GRAYED);
	EnableMenuItem(hMenu,ID_TOOL_MACRO_STOP,(bRun && nMacroState != MACRO_OFF) ? MF_ENABLED : MF_GRAYED);

	MruUpdateMenu(hMenu);					// update MRU list
	ScaleUpdateZoomMenu(hMenu);				// the Zoom submenu: the preferred zoom levels of the script
	return 0;
}

//
// WM_DROPFILES
//
static LRESULT OnDropFiles(HDROP hFilesInfo)
{
	TCHAR szFileName[MAX_PATH];
	WORD  wNumFiles,wIndex;
	BOOL  bSuccess = FALSE;

	// get number of files dropped
	wNumFiles = DragQueryFile(hFilesInfo,(UINT)-1,NULL,0);

	SuspendDebugger();						// suspend debugger
	bDbgAutoStateCtrl = FALSE;				// disable automatic debugger state control

	if (!(Chipset.IORam[DSPCTL]&DON))		// calculator off, turn on
	{
		// turn on HP
		KeyboardEvent(TRUE,0,0x8000);
		Sleep(dwWakeupDelay);
		KeyboardEvent(FALSE,0,0x8000);
	}

	_ASSERT(nState == SM_RUN);				// emulator must be in RUN state
	if (WaitForSleepState())				// wait for cpu SHUTDN then sleep state
	{
		DragFinish(hFilesInfo);
		InfoMessage(_T("The emulator is busy."));
		goto cancel;
	}

	_ASSERT(nState == SM_SLEEP);

	// get each name and load it into the emulator
	for (wIndex = 0;wIndex < wNumFiles;++wIndex)
	{
		DragQueryFile(hFilesInfo,wIndex,szFileName,ARRAYSIZEOF(szFileName));

		// szFileName has file name, now try loading it
		if (   cCurrentRomType == 'N'			// HP32SII
			|| cCurrentRomType == 'D')			// HP42S
		{
			if (cCurrentRomType == 'N')
			{
				bSuccess = GetUserCode32(szFileName);
			}
			else
			{
				bSuccess = GetUserCode42(szFileName);
			}

			if (bSuccess == FALSE) break;		// loading failed

			bSuccess = FALSE;					// never press ON after loading
		}
		else
		{
			if ((bSuccess = LoadObject(szFileName)) == FALSE)
				break;
		}
	}

	DragFinish(hFilesInfo);
	SwitchToState(SM_RUN);					// run state
	while (nState!=nNextState) Sleep(0);
	_ASSERT(nState == SM_RUN);

	if (bSuccess == FALSE)					// data not copied
		goto cancel;

	KeyboardEvent(TRUE,0,0x8000);
	Sleep(dwWakeupDelay);
	KeyboardEvent(FALSE,0,0x8000);
	// wait for sleep mode
	while (Chipset.Shutdn == FALSE) Sleep(0);

cancel:
	bDbgAutoStateCtrl = TRUE;				// enable automatic debugger state control
	ResumeDebugger();
	return 0;
}

// Both menus start their View popup with Change KML Script.
static VOID UpdateRotateItem(HMENU popup)
{
	TCHAR label[64];
	UINT i;
	const UINT commands[] = { ID_VIEW_ROTATE, ID_VIEW_LOCKORIENTATION };
	if (GetMenuItemID(popup,0) != ID_VIEW_SCRIPT) return;
	for (i = 0; i < ARRAYSIZEOF(commands); ++i)
	{
		UINT command = commands[i];
		BOOL present = GetMenuState(popup,command,MF_BYCOMMAND) != (UINT)-1;
		if (ScaleCanRotate())
		{
			if (!present && LoadString(hApp,command,label,ARRAYSIZEOF(label)))
				InsertMenu(popup,i+1,MF_BYPOSITION | MF_STRING,command,label);
		}
		else if (present)
			DeleteMenu(popup,command,MF_BYCOMMAND);
	}
	CheckMenuItem(popup,ID_VIEW_LOCKORIENTATION,MF_BYCOMMAND | (bLockOrientation ? MF_CHECKED : MF_UNCHECKED));
}

//
// ID_FILE_NEW
//
static LRESULT OnFileNew(VOID)
{
	if (bDocumentAvail)
	{
		SwitchToState(SM_INVALID);
		if (IDCANCEL == SaveChanges(bAutoSave))
			goto cancel;
	}
	if (NewDocument()) SetWindowTitle(_T("Untitled"));
cancel:
	if (pbyRom) SwitchToState(SM_RUN);
	return 0;
}

//
// ID_FILE_OPEN
//
static LRESULT OnFileOpen(VOID)
{
	if (bDocumentAvail)
	{
		SwitchToState(SM_INVALID);
		if (IDCANCEL == SaveChanges(bAutoSave))
			goto cancel;
	}
	if (GetOpenFilename())
	{
		if (OpenDocument(szBufferFilename))
			MruAdd(szBufferFilename);
	}
cancel:
	if (pbyRom) SwitchToState(SM_RUN);
	return 0;
}

//
// ID_FILE_MRU_FILE1
//
static LRESULT OnFileMruOpen(UINT wID)
{
	TCHAR szFilename[MAX_PATH];

	wID -= ID_FILE_MRU_FILE1;				// zero based MRU index

	// full filename from MRU list
	MruFilename(wID,szFilename,ARRAYSIZEOF(szFilename));
	if (*szFilename == 0) return 0;			// MRU slot not filled

	if (bDocumentAvail)
	{
		SwitchToState(SM_INVALID);
		// saving may change MRU index and destroy lpszFilename pointer content
		if (IDCANCEL == SaveChanges(bAutoSave))
			goto cancel;
	}
	if (!OpenDocument(szFilename))			// document loading failed
	{
		wID = MruID(szFilename);			// get actual MRU ID after saving
		if (wID != (UINT) -1)				// entry still in MRU list
		{
			MruRemove(wID);					// entry not valid any more
		}
	}
	else
	{
		MruAdd(szFilename);					// add entry to top of MRU list
	}
cancel:
	if (pbyRom) SwitchToState(SM_RUN);
	return 0;
}

//
// ID_FILE_SAVE
//
static LRESULT OnFileSave(VOID)
{
	if (bDocumentAvail)
	{
		SwitchToState(SM_INVALID);
		SaveChanges(TRUE);
		SwitchToState(SM_RUN);
	}
	return 0;
}

//
// ID_FILE_SAVEAS
//
static LRESULT OnFileSaveAs(VOID)
{
	if (bDocumentAvail)
	{
		SwitchToState(SM_INVALID);
		if (GetSaveAsFilename())
		{
			if (SaveDocumentAs(szBufferFilename))
				MruAdd(szCurrentFilename);
		}
		SwitchToState(SM_RUN);
	}
	return 0;
}

static BOOL bSessionAnswered = FALSE;		// the save decision was made during WM_QUERYENDSESSION
static BOOL bClosedByUser = FALSE;			// File, Close

//
// ID_FILE_CLOSE
//
static LRESULT OnFileClose(VOID)
{
	if (bDocumentAvail)
	{
		SwitchToState(SM_INVALID);
		if (SaveChanges(bAutoSave) != IDCANCEL)
		{
			ResetDocument();
			bClosedByUser = TRUE;
		}
		else
		{
			SwitchToState(SM_RUN);
		}
	}
	return 0;
}

//
// ID_FILE_EXIT
//
// WM_CLOSE and SC_CLOSE
//
static LRESULT OnFileExit(VOID)
{
	UINT previous = SwitchToState(SM_INVALID);
	// A new document needs an explicit save or discard decision.
	UINT reply = SaveChanges(bAutoSaveOnExit && szCurrentFilename[0] != 0);
	if (reply == IDYES || reply == IDNO)
		DestroyWindow(hWnd);
	else
		SwitchToState(previous);
	return 0;
}

//
// ID_VIEW_COPY
//
static LRESULT OnViewCopy(VOID)
{
	if (OpenClipboard(hWnd))
	{
		if (EmptyClipboard())
		{
			// DIB bitmap
			#define WIDTHBYTES(bits) (((bits) + 31) / 32 * 4)
			#define PALVERSION       0x300

			TCHAR cBuffer[256];				// temp. buffer for text
			HDC hSrcDC;
			BITMAP bm;
			LPBITMAPINFOHEADER lpbi;
			PLOGPALETTE ppal;
			HBITMAP hBmp;
			HDC hBmpDC;
			HANDLE hClipObj;
			WORD wBits;
			DWORD dwLen, dwSizeImage;
			INT nxO, nyO, nxSize, nySize, padX = 0, padY = 0;
			BOOL nativeSkin = FALSE;

			// get text display string
			GetLcdNumber(cBuffer);
			dwLen = (lstrlen(cBuffer) + 1) * sizeof(cBuffer[0]);
			// memory allocation for clipboard data
			if ((hClipObj = GlobalAlloc(GMEM_MOVEABLE, dwLen)) != NULL)
			{
				LPTSTR szText = (LPTSTR) GlobalLock(hClipObj);
				lstrcpy(szText, cBuffer);
				#if defined _UNICODE
					SetClipboardData(CF_UNICODETEXT, hClipObj);
				#else
					SetClipboardData(CF_TEXT, hClipObj);
				#endif
				GlobalUnlock(hClipObj);
			}

			GetSizeLcdBitmap(&nxSize,&nySize); // get LCD size

			nxO = nyO = 0;					// origin in HDC
			hSrcDC = hLcdDC;				// use display HDC as source

			if (nCurrentHardware == HDW_SACA || nCurrentHardware == HDW_BERT)
			{
				nativeSkin = ScaleIsActive();
				if (nativeSkin)
					hSrcDC = hMainDC;
				else
				{
					MSG msg;
					// Let the menu close before reading the fixed window.
					while (PeekMessage(&msg,hWnd,WM_PAINT,WM_PAINT,PM_REMOVE))
						DispatchMessage(&msg);
					hSrcDC = hWindowDC;
				}
				padX = nLcdX > 1 ? 2 : 0;
				padY = nLcdY > 1 ? 2 : 0;
				nxO = nLcdX - padX; nxSize += 2 * padX;
				nyO = nLcdY - padY; nySize += 2 * padY;
			}

			hBmp = CreateCompatibleBitmap(hSrcDC,nxSize,nySize);
			hBmpDC = CreateCompatibleDC(hSrcDC);
			hBmp = (HBITMAP) SelectObject(hBmpDC,hBmp);
			EnterCriticalSection(&csGDILock); // solving NT GDI problems
			{
				// copy display area
				BitBlt(hBmpDC,0,0,nxSize,nySize,hSrcDC,nxO,nyO,SRCCOPY);
				if (nativeSkin)
				{
					// The atlas supplies the border, the composed native LCD its contents.
					BitBlt(hBmpDC,padX,padY,nxSize-2*padX,nySize-2*padY,hLcdDC,0,0,SRCCOPY);
				}
				GdiFlush();
			}
			LeaveCriticalSection(&csGDILock);
			hBmp = (HBITMAP) SelectObject(hBmpDC,hBmp);

			// fill BITMAP structure for size information
			GetObject(hBmp, sizeof(bm), &bm);

			wBits = bm.bmPlanes * bm.bmBitsPixel;
			// make sure bits per pixel is valid
			if (wBits <= 1)
				wBits = 1;
			else if (wBits <= 4)
				wBits = 4;
			else if (wBits <= 8)
				wBits = 8;
			else // if greater than 8-bit, force to 24-bit
				wBits = 24;

			dwSizeImage = WIDTHBYTES((DWORD)bm.bmWidth * wBits) * bm.bmHeight;

			// calculate memory size to store CF_DIB data
			dwLen = sizeof(BITMAPINFOHEADER) + dwSizeImage;
			if (wBits != 24)				// a 24 bitcount DIB has no color table
			{
				// add size for color table
				dwLen += (DWORD) (1 << wBits) * sizeof(RGBQUAD);
			}

			// memory allocation for clipboard data
			if ((hClipObj = GlobalAlloc(GMEM_MOVEABLE, dwLen)) != NULL)
			{
				lpbi = (LPBITMAPINFOHEADER) GlobalLock(hClipObj);
				// initialize BITMAPINFOHEADER
				lpbi->biSize = sizeof(BITMAPINFOHEADER);
				lpbi->biWidth = bm.bmWidth;
				lpbi->biHeight = bm.bmHeight;
				lpbi->biPlanes = 1;
				lpbi->biBitCount = wBits;
				lpbi->biCompression = BI_RGB;
				lpbi->biSizeImage = dwSizeImage;
				lpbi->biXPelsPerMeter = 0;
				lpbi->biYPelsPerMeter = 0;
				lpbi->biClrUsed = 0;
				lpbi->biClrImportant = 0;
				// get bitmap color table and bitmap data
				GetDIBits(hBmpDC, hBmp, 0, lpbi->biHeight, (LPBYTE)lpbi + dwLen - dwSizeImage,
						  (LPBITMAPINFO)lpbi, DIB_RGB_COLORS);
				GlobalUnlock(hClipObj);
				SetClipboardData(CF_DIB, hClipObj);

				// get number of entries in the logical palette
				GetObject(hPalette,sizeof(WORD),&wBits);

				// memory allocation for temporary palette data
				if ((ppal = (PLOGPALETTE) calloc(sizeof(LOGPALETTE) + wBits * sizeof(PALETTEENTRY),1)) != NULL)
				{
					ppal->palVersion    = PALVERSION;
					ppal->palNumEntries = wBits;
					GetPaletteEntries(hPalette, 0, wBits, ppal->palPalEntry);
					SetClipboardData(CF_PALETTE, CreatePalette(ppal));
					free(ppal);
				}
			}
			DeleteDC(hBmpDC);
			DeleteObject(hBmp);
			#undef WIDTHBYTES
			#undef PALVERSION
		}
		CloseClipboard();
	}
	return 0;
}

//
// ID_VIEW_RESET
//
static LRESULT OnViewReset(VOID)
{
	if (nState != SM_RUN) return 0;
	if (YesNoMessage(_T("Are you sure you want to press the Reset Button?"))==IDYES)
	{
		SwitchToState(SM_SLEEP);
		CpuReset();							// register setting after Cpu Reset
		SwitchToState(SM_RUN);
	}
	return 0;
}

//
// ID_VIEW_SETTINGS
//
static LRESULT OnViewScript(BOOL recovering);

static LRESULT OnViewSettings(VOID)
{
	if (DialogBox(hApp, MAKEINTRESOURCE(IDD_SETTINGS), hWnd, (DLGPROC)SettingsProc) == -1)
		AbortMessage(_T("Settings Dialog Creation Error !"));

	if (!ScaleSettingsChanged() && bDocumentAvail)
	{
		InfoMessage(_T("Your calculator session is paused. Choose another skin to continue, ")
					_T("or cancel the chooser to save or close the session."));
		OnViewScript(TRUE);
	}
	WriteSettings();
	return 0;
}

//
// ID_VIEW_ZOOMIN, ID_VIEW_ZOOMOUT: the next preferred zoom level
//
static LRESULT OnViewZoom(INT nDirection)
{
	ScaleZoomBy(nDirection);
	return 0;
}

//
// a level of the Zoom submenu of the View menu
//
static LRESULT OnViewZoomLevel(INT i)
{
	ScaleZoomTo(i);
	return 0;
}

//
// ID_VIEW_SCRIPT
//
static LRESULT OnViewScript(BOOL recovering)
{
	TCHAR szKmlFile[MAX_PATH];
	BOOL  bKMLChanged,bSucc;

	BYTE cType = recovering ? Chipset.type : cCurrentRomType;
	if (!recovering && nState != SM_RUN)
	{
		InfoMessage(_T("You cannot change the KML script when Emu42+ is not running.\n")
					_T("Use the File,New menu item to create a new calculator."));
		return 0;
	}
	SwitchToState(SM_INVALID);

	// make a copy of the current KML script file name
	_ASSERT(sizeof(szKmlFile) == sizeof(szCurrentKml));
	lstrcpyn(szKmlFile,szCurrentKml,ARRAYSIZEOF(szKmlFile));

	bKMLChanged = recovering;
	bSucc = !recovering;

	do
	{
		if (!DisplayChooseKml(cType,szCurrentKml))		// quit with Cancel
		{
			if (!bKMLChanged)				// KML script not changed
				break;						// exit loop with current loaded KML script

			// restore KML script file name
			lstrcpyn(szCurrentKml,szKmlFile,ARRAYSIZEOF(szCurrentKml));

			// try to restore old KML script
			if (!recovering && (bSucc = InitKML(szCurrentKml,FALSE)))
				break;						// exit loop with success

			// restoring failed, save document
			if (IDCANCEL != SaveChanges(recovering ? FALSE : bAutoSave))
				break;						// exit loop with no success

			_ASSERT(bSucc == FALSE);		// for continuing loop
		}
		else								// quit with Ok
		{
			bKMLChanged = TRUE;				// KML script changed
			bSucc = InitKML(szCurrentKml,FALSE);
		}
	}
	while (!bSucc);							// retry if KML script is invalid

	if (bSucc)
	{
		if (Chipset.wRomCrc != wRomCrc)		// ROM changed
		{
			Chipset.pc = 0;					// continue from a safe PC address
			Chipset.Shutdn = FALSE;			// automatic restart

			Chipset.wRomCrc = wRomCrc;		// update current ROM fingerprint
		}
		if (pbyRom) SwitchToState(SM_RUN);	// continue emulation
	}
	else
	{
		ResetDocument();					// close document
	}
	return 0;
}

//
// ID_BACKUP_SAVE
//
static LRESULT OnBackupSave(VOID)
{
	UINT nOldState;
	if (pbyRom == NULL) return 0;
	nOldState = SwitchToState(SM_INVALID);
	SaveBackup();
	SwitchToState(nOldState);
	return 0;
}

//
// ID_BACKUP_RESTORE
//
static LRESULT OnBackupRestore(VOID)
{
	SwitchToState(SM_INVALID);
	RestoreBackup();
	if (pbyRom) SwitchToState(SM_RUN);
	return 0;
}

//
// ID_BACKUP_DELETE
//
static LRESULT OnBackupDelete(VOID)
{
	ResetBackup();
	return 0;
}

//
// ID_OBJECT_LOAD
//
static LRESULT OnObjectLoad(VOID)
{
	SuspendDebugger();						// suspend debugger
	bDbgAutoStateCtrl = FALSE;				// disable automatic debugger state control

	if (!(Chipset.IORam[DSPCTL]&DON))		// calculator off, turn on
	{
		KeyboardEvent(TRUE,0,0x8000);
		Sleep(dwWakeupDelay);
		KeyboardEvent(FALSE,0,0x8000);

		// wait for sleep mode
		while (Chipset.Shutdn == FALSE) Sleep(0);
	}

	if (nState != SM_RUN)
	{
		InfoMessage(_T("The emulator must be running to load an object."));
		goto cancel;
	}

	if (WaitForSleepState())				// wait for cpu SHUTDN then sleep state
	{
		InfoMessage(_T("The emulator is busy."));
		goto cancel;
	}

	_ASSERT(nState == SM_SLEEP);

	if (bLoadObjectWarning)
	{
		UINT uReply = YesNoCancelMessage(
			_T("Warning: Trying to load an object while the emulator is busy\n")
			_T("will certainly result in a memory lost. Before loading an object\n")
			_T("you should be sure that the calculator is in idle state.\n")
			_T("Do you want to see this warning next time you try to load an object?"),0);
		switch (uReply)
		{
		case IDYES:
			break;
		case IDNO:
			bLoadObjectWarning = FALSE;
			break;
		case IDCANCEL:
			SwitchToState(SM_RUN);
			goto cancel;
		}
	}
	if (   cCurrentRomType == 'L'			// HP32S
		|| cCurrentRomType == 'N'			// HP23SII
		|| cCurrentRomType == 'D')			// HP42S
	{
		if (!GetLoadObjectFilename(_T(RAW_FILTER),_T("RAW")))
		{
			SwitchToState(SM_RUN);
			goto cancel;
		}
		if (cCurrentRomType == 'D')
			GetUserCode42(szBufferFilename);
		else
			GetUserCode32(szBufferFilename);
		SwitchToState(SM_RUN);
	}
	else									// HP28S
	{
		if (!GetLoadObjectFilename(_T(HP_FILTER),_T("HP")))
		{
			SwitchToState(SM_RUN);
			goto cancel;
		}
		if (!LoadObject(szBufferFilename))
		{
			SwitchToState(SM_RUN);
			goto cancel;
		}

		SwitchToState(SM_RUN);				// run state
		while (nState!=nNextState) Sleep(0);
		_ASSERT(nState == SM_RUN);
		KeyboardEvent(TRUE,0,0x8000);
		Sleep(dwWakeupDelay);
		KeyboardEvent(FALSE,0,0x8000);
		while (Chipset.Shutdn == FALSE) Sleep(0);
	}

cancel:
	bDbgAutoStateCtrl = TRUE;				// enable automatic debugger state control
	ResumeDebugger();
	return 0;
}

//
// ID_OBJECT_SAVE
//
static LRESULT OnObjectSave(VOID)
{
	if (nState != SM_RUN)
	{
		InfoMessage(_T("The emulator must be running to save an object."));
		return 0;
	}

	if (WaitForSleepState())				// wait for cpu SHUTDN then sleep state
	{
		InfoMessage(_T("The emulator is busy."));
		return 0;
	}
	_ASSERT(nState == SM_SLEEP);

	if (   cCurrentRomType == 'L'			// HP32S
		|| cCurrentRomType == 'N'			// HP32SII
		|| cCurrentRomType == 'D')			// HP42S
	{
		if (cCurrentRomType == 'D')
			OnSelectProgram42();
		else
			OnSelectProgram32();
	}
	else									// HP28S
	{
		_ASSERT(cCurrentRomType == 'O');
		if (GetSaveObjectFilename(_T(HP_FILTER),_T("HP")))
		{
			SaveObject(szBufferFilename);
		}
	}

	SwitchToState(SM_RUN);
	return 0;
}

//
// ID_TOOL_DISASM
//
static INT_PTR CALLBACK Disasm(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
	static DWORD dwAddress, dwAddressMax;

	LONG  i;
	DWORD dwNxtAddr;
	TCHAR szAddress[256] = _T("0");

	switch (message)
	{
	case WM_INITDIALOG:
		// set fonts & cursor
		SendDlgItemMessage(hDlg,IDC_ADDRESS,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),MAKELPARAM(FALSE,0));
		SendDlgItemMessage(hDlg,IDC_DISASM_ADR,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),MAKELPARAM(FALSE,0));
		SendDlgItemMessage(hDlg,IDC_DISASM_NEXT,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),MAKELPARAM(FALSE,0));
		SendDlgItemMessage(hDlg,IDC_DISASM_COPY,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),MAKELPARAM(FALSE,0));
		SendDlgItemMessage(hDlg,IDCANCEL,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),MAKELPARAM(FALSE,0));

		if (hDlgDebug == NULL)				// debugger not open
		{
			VERIFY(SetMemMapType(MEM_MMU));	// disassemble with mapped modules
		}

		SetDlgItemText(hDlg,IDC_DISASM_ADR,szAddress);
		dwAddressMax = GetMemDataSize();
		dwAddress = _tcstoul(szAddress,NULL,16);
		return TRUE;
	case WM_COMMAND:
		switch(LOWORD(wParam))
		{
		case IDOK:
			SendDlgItemMessage(hDlg,IDC_DISASM_ADR,EM_SETSEL,0,-1);
			GetDlgItemText(hDlg,IDC_DISASM_ADR,szAddress,ARRAYSIZEOF(szAddress));
			// test if valid hex address
			for (i = 0; i < (LONG) lstrlen(szAddress); ++i)
			{
				if (_istxdigit((_TUCHAR) szAddress[i]) == FALSE)
					return FALSE;
			}
			dwAddress = _tcstoul(szAddress,NULL,16);
			// no break
		case IDC_DISASM_NEXT:
			if (dwAddress >= dwAddressMax)
				return FALSE;
			i = wsprintf(szAddress,(dwAddress <= 0xFFFFF) ? _T("%05lX   ") : _T("%06lX  "),dwAddress);
			// check if address content is a PCO (Primitive Code Object)
			dwNxtAddr = (dwAddress + 5) & 0xFFFFF;
			if (Read5(dwAddress) == dwNxtAddr)
			{
				if (disassembler_mode == HP_MNEMONICS)
				{
					_tcscat(&szAddress[i],_T("CON(5)  (*)+5"));
				}
				else
				{
					wsprintf(&szAddress[i],_T("dcr.5   $%05x"),dwNxtAddr);
				}
				dwAddress = dwNxtAddr;
			}
			else
			{
				dwAddress = disassemble(dwAddress,&szAddress[i]);
			}
			i = (LONG) SendDlgItemMessage(hDlg,IDC_DISASM_WIN,LB_ADDSTRING,0,(LPARAM) szAddress);
			SendDlgItemMessage(hDlg,IDC_DISASM_WIN,LB_SELITEMRANGE,FALSE,MAKELPARAM(0,i));
			SendDlgItemMessage(hDlg,IDC_DISASM_WIN,LB_SETSEL,TRUE,i);
			SendDlgItemMessage(hDlg,IDC_DISASM_WIN,LB_SETTOPINDEX,i,0);
			return TRUE;
		case IDC_DISASM_COPY:
			// copy selected items to clipboard
			CopyItemsToClipboard(GetDlgItem(hDlg,IDC_DISASM_WIN));
			return TRUE;
		case IDCANCEL:
			EndDialog(hDlg,IDCANCEL);
			return TRUE;
		}
		break;
	}
	return FALSE;
	UNREFERENCED_PARAMETER(lParam);
}

//
// ID_ABOUT
//
// The license text is as large as its font makes it: size the About window to
// it, whatever the DPI. Only a screen too small for all of it gets a scroll bar.
static VOID FitAboutText(HWND hDlg)
{
	MONITORINFO sMonitor;
	RECT  rcText, rcFormat, rcEdit, rcButton, rcDlg;
	HWND  hEdit = GetDlgItem(hDlg,IDC_LICENSE);
	HWND  hButton = GetDlgItem(hDlg,IDOK);
	HFONT hFont = (HFONT) SendMessage(hEdit,WM_GETFONT,0,0);
	HFONT hFontOld;
	HDC   hDC;
	DWORD dwScroll = 0;
	INT   dx, dy, nOver, w, h;

	// the text against the part of the box that shows text
	SetRect(&rcText,0,0,0,0);
	hDC = GetDC(hEdit);
	hFontOld = (HFONT) SelectObject(hDC,hFont);
	DrawText(hDC,szLicence,-1,&rcText,DT_CALCRECT | DT_EDITCONTROL | DT_NOPREFIX);
	SelectObject(hDC,hFontOld);
	ReleaseDC(hEdit,hDC);
	SendMessage(hEdit,EM_GETRECT,0,(LPARAM) &rcFormat);
	dx = rcText.right + 2 - (rcFormat.right - rcFormat.left);
	dy = rcText.bottom + 2 - (rcFormat.bottom - rcFormat.top);
	if (dx < 0) dx = 0;						// the lines above the text need the width

	GetWindowRect(hDlg,&rcDlg);
	sMonitor.cbSize = sizeof(sMonitor);
	if (GetMonitorInfo(MonitorFromWindow(hDlg,MONITOR_DEFAULTTONEAREST),&sMonitor))
	{
		nOver = rcDlg.bottom - rcDlg.top + dy - (sMonitor.rcWork.bottom - sMonitor.rcWork.top);
		if (nOver > 0)						// too high for the screen
		{
			dy -= nOver;
			dx += GetSystemMetrics(SM_CXVSCROLL);
			dwScroll = WS_VSCROLL;
		}
		nOver = rcDlg.right - rcDlg.left + dx - (sMonitor.rcWork.right - sMonitor.rcWork.left);
		if (nOver > 0)						// too wide for the screen
		{
			dx -= nOver;
			dwScroll = WS_VSCROLL | WS_HSCROLL;
		}
		w = rcDlg.right - rcDlg.left + dx;
		h = rcDlg.bottom - rcDlg.top + dy;
		if (rcDlg.left + w > sMonitor.rcWork.right) rcDlg.left = sMonitor.rcWork.right - w;
		if (rcDlg.top + h > sMonitor.rcWork.bottom) rcDlg.top = sMonitor.rcWork.bottom - h;
		if (rcDlg.left < sMonitor.rcWork.left) rcDlg.left = sMonitor.rcWork.left;
		if (rcDlg.top < sMonitor.rcWork.top) rcDlg.top = sMonitor.rcWork.top;
	}
	else
	{
		w = rcDlg.right - rcDlg.left + dx;
		h = rcDlg.bottom - rcDlg.top + dy;
	}

	GetWindowRect(hEdit,&rcEdit);
	MapWindowPoints(NULL,hDlg,(LPPOINT) &rcEdit,2);
	GetWindowRect(hButton,&rcButton);
	MapWindowPoints(NULL,hDlg,(LPPOINT) &rcButton,2);
	if (dwScroll)							// an edit box takes scroll bars only when it is made
	{
		DWORD dwStyle = (DWORD) GetWindowLongPtr(hEdit,GWL_STYLE);
		DWORD dwExStyle = (DWORD) GetWindowLongPtr(hEdit,GWL_EXSTYLE);

		DestroyWindow(hEdit);
		hEdit = CreateWindowEx(dwExStyle,_T("EDIT"),szLicence,dwStyle | dwScroll,
							   rcEdit.left,rcEdit.top,rcEdit.right - rcEdit.left,rcEdit.bottom - rcEdit.top,
							   hDlg,(HMENU) IDC_LICENSE,hApp,NULL);
		SendMessage(hEdit,WM_SETFONT,(WPARAM) hFont,FALSE);
	}
	SetWindowPos(hEdit,NULL,0,0,rcEdit.right - rcEdit.left + dx,rcEdit.bottom - rcEdit.top + dy,
				 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
	SetWindowPos(hButton,NULL,rcButton.left + dx,rcButton.top,0,0,
				 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
	SetWindowPos(hDlg,NULL,rcDlg.left,rcDlg.top,w,h,SWP_NOZORDER | SWP_NOACTIVATE);
	return;
}

static INT_PTR CALLBACK About(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
	switch (message)
	{
	case WM_INITDIALOG:
		SetDlgItemText(hDlg,IDC_VERSION,szAboutVersion);
		SetDlgItemText(hDlg,IDC_LICENSE,szLicence);
		FitAboutText(hDlg);
		return TRUE;
	case WM_COMMAND:
		wParam = LOWORD(wParam);
		if ((wParam==IDOK)||(wParam==IDCANCEL))
		{
			EndDialog(hDlg, wParam);
			return TRUE;
		}
		break;
	}
	return FALSE;
	UNREFERENCED_PARAMETER(lParam);
}

static LRESULT OnToolDisasm(VOID)			// disasm dialogbox call
{
	if (pbyRom) SwitchToState(SM_SLEEP);
	if (DialogBox(hApp, MAKEINTRESOURCE(IDD_DISASM), hWnd, (DLGPROC)Disasm) == -1)
		AbortMessage(_T("Disassembler Dialog Box Creation Error !"));
	if (pbyRom) SwitchToState(SM_RUN);
	return 0;
}

static LRESULT OnTopics(VOID)
{
	TCHAR  szName[MAX_PATH+32];
	LPTSTR pszFile;

	// the help file beside the program
	DWORD length = GetModuleFileName(NULL,szName,MAX_PATH);
	if (!length || length >= MAX_PATH)
	{
		InfoMessage(_T("Could not locate the help file Emu42Plus.htm."));
		return 0;
	}
	pszFile = _tcsrchr(szName,_T('\\'));
	pszFile = (pszFile != NULL) ? pszFile + 1 : szName;
	lstrcpy(pszFile,_T("Emu42Plus.htm"));
	if (GetFileAttributes(szName) != 0xFFFFFFFF)
	{
		if ((INT_PTR) ShellExecute(hWnd,_T("open"),szName,NULL,NULL,SW_SHOWNORMAL) <= 32)
			InfoMessage(_T("Could not open Emu42Plus.htm. Try opening it in a web browser."));
	}
	// Keep support for the original manual beside an older faceplate.
	else if ((INT_PTR) ShellExecute(hWnd,_T("open"),_T("Emu42.htm"),NULL,szEmuDirectory,SW_SHOWNORMAL) <= 32)
	{
		InfoMessage(_T("The help file Emu42Plus.htm is missing. Extract it from the Windows ZIP beside Emu42Plus.exe."));
	}
	return 0;
}

static LRESULT OnAbout(VOID)
{
	if (DialogBox(hApp, MAKEINTRESOURCE(IDD_ABOUT), hWnd, (DLGPROC)About) == -1)
		AbortMessage(_T("About Dialog Box Creation Error !"));
	return 0;
}

static VOID OnContextMenu(LPARAM lParam)
{
	if (GetMenu(hWnd) == NULL)				// no main window menu
	{
		BOOL  bContextMenu = TRUE;			// call context menu
		POINT pt;

		POINTSTOPOINT(pt,MAKEPOINTS(lParam)); // mouse position

		if (pt.x == -1 && pt.y == -1)		// VK_APPS
		{
			RECT rc;

			GetCursorPos(&pt);				// get current mouse position
			GetWindowRect(hWnd,&rc);		// get position of active window
			if (PtInRect(&rc,pt)==FALSE)	// mouse position outside active window
			{
				pt.x = 15;					// open context help at client position 15,15
				pt.y = 15;
				VERIFY(ClientToScreen(hWnd,&pt));
			}
		}
		else								// got a mouse position
		{
			POINT ptc = pt;
			// convert mouse into client position
			VERIFY(ScreenToClient(hWnd,&ptc));

			// in client area not over a button
			bContextMenu = (ptc.y >= 0 && !MouseIsButton(ptc.x,ptc.y));
		}

		if (bContextMenu)					// call the context menu
		{
			HMENU hMenu;

			// load the popup menu resource
			if ((hMenu = LoadMenu(hApp,MAKEINTRESOURCE(IDM_MENU))) != NULL)
			{
				// display the popup menu
				TrackPopupMenu(GetSubMenu(hMenu,0),
					TPM_LEFTALIGN | TPM_LEFTBUTTON,
					pt.x, pt.y, 0, hWnd, NULL);

				DestroyMenu(hMenu);			// destroy the menu
			}
		}
	}
	return;
}

static LRESULT OnLButtonDown(UINT nFlags, WORD x, WORD y)
{
	if (nMacroState == MACRO_PLAY) return 0; // playing macro

	// a scaled window without title bar and menu bar is sized from the resize
	// zone at its lower right corner: the drag of the mouse sizes the window,
	// as Windows does not size a window without a sizing frame.  Over a key of
	// the skin in the zone the click is the key's, pressed when the button
	// comes up without a drag (OnLButtonUp), and a drag from there sizes the
	// window too (OnMouseMove).  A key elsewhere is pressed at once
	if (nFlags == MK_LBUTTON && ScaleZonePress((INT) x,(INT) y))
	{
		SetCapture(hWnd);
		return 0;
	}
	if (nFlags == MK_LBUTTON && !MouseIsButton(x,y) && ScaleGripDown((INT) x,(INT) y))
	{
		SetCapture(hWnd);					// the mouse stays with the window while the drag goes on
		return 0;
	}
	if (nState == SM_RUN) MouseButtonDownAt(nFlags, x,y);

	bMouseButton = MouseIsButton(x,y);		// mouse is over button hit area

	// no title bar or window movement over client enabled and hit area not over a button
	if ((!bTitleBar || bClientWinMove) && nFlags == MK_LBUTTON && !bMouseButton)
	{
		// move window while holding the left mouse button
		PostMessage(hWnd,WM_NCLBUTTONDOWN,HTCAPTION,MAKELPARAM(x,y));
	}
	return 0;
}

static LRESULT OnLButtonUp(UINT nFlags, WORD x, WORD y)
{
	POINT ptZone;

	if (ScaleGripDrag())						// the drag of the resize zone ends: no key was pressed
	{
		ScaleGripUp();
		ReleaseCapture();
		return 0;
	}
	if (nMacroState == MACRO_PLAY) return 0; // playing macro
	if (ScaleZoneClick(&ptZone))				// a click on a key of the skin in the resize zone: pressed and released now
	{
		ReleaseCapture();
		if (nState == SM_RUN)
		{
			MouseButtonDownAt(MK_LBUTTON,(DWORD) ptZone.x,(DWORD) ptZone.y);
			MouseButtonUpAt(nFlags,(DWORD) ptZone.x,(DWORD) ptZone.y);
		}
	}
	else
	{
		if (nState == SM_RUN) MouseButtonUpAt(nFlags, x,y);
	}
	bMouseButton = FALSE;
	return 0;
}

static LRESULT OnMouseMove(UINT nFlags, WORD x, WORD y)
{
	// emulator not active but cursor is over emulator window
	if (bActFollowsMouse && GetActiveWindow() != hWnd)
	{
		ForceForegroundWindow(hWnd);		// force emulator window to foreground
	}

	if (nMacroState == MACRO_PLAY) return 0; // playing macro
	if (ScaleGripDrag() || ((nFlags & MK_LBUTTON) && ScaleZoneDrag((INT) x,(INT) y)))
	{
		ScaleGripMove();
		return 0;
	}
	if (nState == SM_RUN) MouseMovesTo(nFlags, x,y);
	return 0;
}

static LRESULT OnNcMouseMove(UINT nFlags, WORD x, WORD y)
{
	// emulator not active but cursor is over emulator window
	if (bActFollowsMouse && GetActiveWindow() != hWnd)
	{
		ForceForegroundWindow(hWnd);		// force emulator window to foreground
	}
	return 0;
	UNREFERENCED_PARAMETER(nFlags);
	UNREFERENCED_PARAMETER(x);
	UNREFERENCED_PARAMETER(y);
}

// Remember the KMI scancode chosen on keydown. A modifier can be
// released before the character it helped type, including with AltGr.
static UINT pcKeyMap[256];

static BOOL IsAltGr(VOID)
{
	return (GetKeyState(VK_RMENU) & 0x8000) && (GetKeyState(VK_CONTROL) & 0x8000);
}

static BYTE CalculatorKey(int nVirtKey, LPARAM lKeyData)
{
	static CONST WCHAR characters[] = L"()%=~;[\\`<>?^'\"{}]";
	static CONST BYTE codes[] = {154, 155, 156, 157, 158, 159, 184, 185, 232,
	                           200, 201, 202, 203, 204, 205, 206, 207, 208};
	BYTE state[256];
	WCHAR text[4];
	UINT i;

	if ((GetKeyState(VK_CONTROL) & 0x8000) && !IsAltGr())
		return (BYTE)nVirtKey;
	if (!GetKeyboardState(state)) return (BYTE)nVirtKey;
	// Flag 4 leaves the OS dead-key state alone (Windows 10 1607+).
	if (ToUnicodeEx(nVirtKey, (lKeyData >> 16) & 0xFF, state, text, ARRAYSIZEOF(text),
	                4, GetKeyboardLayout(0)) != 1)
		return (BYTE)nVirtKey;
	for (i = 0; i < ARRAYSIZEOF(codes); ++i)
		if (characters[i] == text[0] && IsKeyMapped(codes[i])) return codes[i];
	return (BYTE)nVirtKey;
}

static BOOL PcCodeHeld(UINT code)
{
	UINT i;
	for (i = 0; i < ARRAYSIZEOF(pcKeyMap); ++i)
		if (pcKeyMap[i] == code) return TRUE;
	return FALSE;
}

static LRESULT OnKeyDown(int nVirtKey, LPARAM lKeyData)
{
	UINT code;
	BOOL alreadyDown;

	if (nMacroState == MACRO_PLAY) return 0;
	if (nState == SM_RUN && (UINT)nVirtKey < ARRAYSIZEOF(pcKeyMap) &&
	    (lKeyData & 0x40000000) == 0 && !pcKeyMap[nVirtKey])
	{
		code = CalculatorKey(nVirtKey, lKeyData) + 1;
		alreadyDown = PcCodeHeld(code);
		pcKeyMap[nVirtKey] = code;
		if (!alreadyDown) RunKey((BYTE)(code - 1), TRUE);
	}
	bMouseButton = FALSE;
	return 0;
}

static LRESULT OnKeyUp(int nVirtKey, LPARAM lKeyData)
{
	UINT code;
	if ((UINT)nVirtKey >= ARRAYSIZEOF(pcKeyMap)) return 0;
	code = pcKeyMap[nVirtKey];
	pcKeyMap[nVirtKey] = 0;
	if (code && nMacroState != MACRO_PLAY && nState == SM_RUN && !PcCodeHeld(code))
		RunKey((BYTE)(code - 1), FALSE);
	return 0;
	UNREFERENCED_PARAMETER(lKeyData);
}

static VOID ReleasePcKeys(VOID)
{
	UINT i;
	for (i = 0; i < ARRAYSIZEOF(pcKeyMap); ++i)
		if (pcKeyMap[i]) OnKeyUp(i, 0);
}

static LRESULT OnCopyData(PCOPYDATASTRUCT psCDS)
{
	TCHAR requested[MAX_PATH], current[MAX_PATH];
	LPCWSTR name = (LPCWSTR) psCDS->lpData;
	DWORD length;
	UINT previous = SM_RUN;
#if !defined _UNICODE
	CHAR converted[MAX_PATH];
#endif

	if (psCDS->dwData != CDID_FILENAME) return FALSE;
	if (!psCDS->cbData) return TRUE;			// second instance launched without a file
	if (!name || psCDS->cbData % sizeof(WCHAR) ||
		name[psCDS->cbData / sizeof(WCHAR) - 1] != 0 || !name[0]) return FALSE;

	// SaveChanges can run Save As, which reuses szBufferFilename.
#if defined _UNICODE
	length = GetFullPathName(name,ARRAYSIZEOF(requested),requested,NULL);
#else
	if (!WideCharToMultiByte(CP_ACP,0,name,-1,converted,ARRAYSIZEOF(converted),NULL,NULL))
		return FALSE;
	length = GetFullPathName(converted,ARRAYSIZEOF(requested),requested,NULL);
#endif
	if (!length || length >= ARRAYSIZEOF(requested)) return FALSE;

	if (bDocumentAvail)
	{
		if (szCurrentFilename[0])
		{
			length = GetFullPathName(szCurrentFilename,ARRAYSIZEOF(current),current,NULL);
			if (length && length < ARRAYSIZEOF(current) && !lstrcmpi(requested,current))
				return TRUE;
		}
		previous = SwitchToState(SM_INVALID);
		if (SaveChanges(bAutoSave) == IDCANCEL) goto cancel;
	}
	if (OpenDocument(requested)) MruAdd(requested);
cancel:
	if (pbyRom) SwitchToState(previous);
	return TRUE;
}

#ifndef WM_GETDPISCALEDSIZE
#define WM_GETDPISCALEDSIZE 0x02E4
#endif
#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

// The stored name of the last calculator stays when no calculator is open and
// the user has not closed one: a start that could not open it, or a second
// program which was refused it, must not make the next one forget it.
static VOID WriteLastDocumentName(VOID)
{
	TCHAR  szName[MAX_PATH];
	LPTSTR lpFilePart;

	if (!bDocumentAvail && !bClosedByUser) return;
	if (GetFullPathName(szCurrentFilename,ARRAYSIZEOF(szName),szName,&lpFilePart) == 0)
		szName[0] = 0;						// no last document name
	WriteLastDocument(szName);
	return;
}

// What a normal exit writes besides the document: without it the next start
// would not know which calculator was in use.
static VOID WriteSessionSettings(VOID)
{
	WriteLastDocumentName();
	WriteSettings();
	MruWriteList();
	return;
}

LRESULT CALLBACK MainWndProc(HWND hWindow, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
	switch (uMsg)
	{
	case WM_CREATE:          return OnCreate(hWindow);
	case WM_DESTROY:         return OnDestroy(hWindow);
	case WM_PAINT:           return OnPaint(hWindow);
	case WM_GETMINMAXINFO:   ScaleOnGetMinMaxInfo((LPMINMAXINFO) lParam); break;
	case WM_ENTERSIZEMOVE:   ScaleOnEnterSizeMove(); break;
	case WM_EXITSIZEMOVE:    ScaleOnExitSizeMove(); break;
	case WM_SIZING:          if (ScaleOnSizing((UINT) wParam,(LPRECT) lParam)) return TRUE; break;
	case WM_SETTINGCHANGE:   DarkModeSettings(wParam, lParam); break;
	case WM_GETDPISCALEDSIZE: if (ScaleDpiSize((UINT) wParam,(SIZE *) lParam)) return TRUE; break;
	case WM_DPICHANGED:      if (ScaleOnDpiChanged(LOWORD(wParam),(const RECT *) lParam)) return 0; break;
	case WM_SIZE:            ScaleOnSize((INT) LOWORD(lParam),(INT) HIWORD(lParam)); break;
	case WM_INITMENU:        return OnInitMenu((HMENU) wParam);
	case WM_DROPFILES:       return OnDropFiles((HDROP) wParam);
	case WM_INITMENUPOPUP:   UpdateRotateItem((HMENU) wParam); break;
	case WM_ACTIVATE:
		if (LOWORD(wParam)==WA_INACTIVE) break;
	case WM_QUERYNEWPALETTE:
		if (hPalette)
		{
			SelectPalette(hWindowDC, hPalette, FALSE);
			if (RealizePalette(hWindowDC))
			{
				InvalidateRect(hWindow,NULL,TRUE);
				return TRUE;
			}
		}
		return FALSE;
	case WM_PALETTECHANGED:
		if ((HWND)wParam == hWindow) break;
		if (hPalette)
		{
			SelectPalette(hWindowDC, hPalette, FALSE);
			if (RealizePalette(hWindowDC))
			{
				// UpdateColors(hWindowDC);
				InvalidateRect(hWindow,NULL,TRUE);
			}
		}
		return FALSE;
	case WM_COMMAND:
		switch (LOWORD(wParam))
		{
		case ID_FILE_NEW:            return OnFileNew();
		case ID_FILE_OPEN:           return OnFileOpen();
		case ID_FILE_SAVE:           return OnFileSave();
		case ID_FILE_SAVEAS:         return OnFileSaveAs();
		case ID_FILE_CLOSE:          return OnFileClose();
		case ID_FILE_EXIT:           return OnFileExit();
		case ID_STACK_COPY:          return OnStackCopy();
		case ID_STACK_PASTE:         return OnStackPaste();
		case ID_VIEW_COPY:           return OnViewCopy();
		case ID_VIEW_RESET:          return OnViewReset();
		case ID_VIEW_SETTINGS:       return OnViewSettings();
		case ID_VIEW_SCRIPT:         return OnViewScript(FALSE);
		case ID_VIEW_LOCKORIENTATION:
			if (ScaleCanRotate()) bLockOrientation = !bLockOrientation;
			return 0;
		case ID_VIEW_ROTATE:
			if (ScaleRotateCalculator() && !ScaleIsActive())
			{
				if (hRgn != NULL)
				{
					SetWindowRgn(hWnd,NULL,FALSE);
					hRgn = NULL;
					UpdateWindowBars();
				}
				// the fixed window draws the annunciators from tiles copied out
				// of the face it showed: copy those of the face it shows now
				EnterCriticalSection(&csGDILock);
				if (hAnnunDC != NULL)
				{
					DestroyAnnunBitmap();
					CreateAnnunBitmapFromMain();
				}
				LeaveCriticalSection(&csGDILock);
				UpdateContrast();
				ResizeWindow();
			}
			return 0;
		case ID_VIEW_ZOOMDEFAULT:    ScaleZoomDefault(); return 0;
		case ID_VIEW_ZOOMIN:         return OnViewZoom(1);
		case ID_VIEW_ZOOMOUT:        return OnViewZoom(-1);
		case ID_BACKUP_SAVE:         return OnBackupSave();
		case ID_BACKUP_RESTORE:      return OnBackupRestore();
		case ID_BACKUP_DELETE:       return OnBackupDelete();
		case ID_OBJECT_LOAD:         return OnObjectLoad();
		case ID_OBJECT_SAVE:         return OnObjectSave();
		case ID_TOOL_DISASM:         return OnToolDisasm();
		case ID_TOOL_DEBUG:          return OnToolDebug();
		case ID_TOOL_REGISTERS:      return OnToolRegisters();
		case ID_TOOL_MACRO_RECORD:   return OnToolMacroNew();
		case ID_TOOL_MACRO_PLAY:     return OnToolMacroPlay();
		case ID_TOOL_MACRO_STOP:     return OnToolMacroStop();
		case ID_TOOL_MACRO_SETTINGS: return OnToolMacroSettings();
		case ID_HELP_TOPICS:         return OnTopics();
		case ID_ABOUT:               return OnAbout();
		}
		// check if command ID belongs to the zoom levels of the View, Zoom submenu
		if (   (LOWORD(wParam) >= ID_VIEW_ZOOM_LEVEL)
			&& (LOWORD(wParam) <  ID_VIEW_ZOOM_LEVEL + SCALE_ZOOM_MENU_MAX))
			return OnViewZoomLevel(LOWORD(wParam) - ID_VIEW_ZOOM_LEVEL);
		// check if command ID belongs to MRU file area
		if (   (LOWORD(wParam) >= ID_FILE_MRU_FILE1)
			&& (LOWORD(wParam) <  ID_FILE_MRU_FILE1 + MruEntries()))
			return OnFileMruOpen(LOWORD(wParam));
		break;
	case WM_CLOSE: return OnFileExit();
	case WM_SYSCOMMAND:
		switch (wParam & 0xFFF0)
		{
		case SC_CLOSE: return OnFileExit();
		}
		break;
	case WM_MACRO_FAILED:
		AbortMessage(_T("The keyboard macro could not be saved. Recording has stopped."));
		return 0;
	case WM_QUERYENDSESSION:
		// Save while Cancel or a failed write can still stop a normal sign-out.
		bSessionAnswered = FALSE;
		if (!(lParam & ENDSESSION_CRITICAL) && bDocumentAvail)
		{
			UINT previous = SwitchToState(SM_INVALID);
			UINT reply = SaveChanges(bAutoSaveOnExit && szCurrentFilename[0] != 0);
			SwitchToState(previous);
			bSessionAnswered = reply == IDYES || reply == IDNO;
			return bSessionAnswered;
		}
		return TRUE;
	case WM_ENDSESSION:
		if (wParam && !bSessionAnswered && bDocumentAvail && szCurrentFilename[0] && bAutoSaveOnExit)
		{
			UINT previous = SwitchToState(SM_INVALID);
			bSessionEnding = TRUE;
			SaveDocument();
			bSessionEnding = FALSE;
			SwitchToState(previous);
		}
		bSessionAnswered = FALSE;
		if (wParam) WriteSessionSettings();
		break;
	case WM_CONTEXTMENU:
		if (!bMouseButton) OnContextMenu(lParam);
		break;
	case WM_RBUTTONDOWN:
	case WM_LBUTTONDOWN:  return OnLButtonDown((UINT) wParam, LOWORD(lParam), HIWORD(lParam));
	case WM_LBUTTONUP:    return OnLButtonUp((UINT) wParam, LOWORD(lParam), HIWORD(lParam));
	case WM_CAPTURECHANGED: ScaleGripUp(); return 0;	// a drag of the grip ends with the capture
	case WM_MOUSEMOVE:    return OnMouseMove((UINT) wParam, LOWORD(lParam), HIWORD(lParam));
	case WM_NCMOUSEMOVE:  return OnNcMouseMove((UINT) wParam, LOWORD(lParam), HIWORD(lParam));
	case WM_KILLFOCUS:
		ReleasePcKeys();
		break;
	case WM_SYSKEYDOWN:
		if (IsAltGr() || (wParam == VK_F10 && !(lParam & 0x20000000) &&
		    nState == SM_RUN && IsKeyMapped(VK_F10)))
			return OnKeyDown((int)wParam, lParam);
		break;
	case WM_SYSKEYUP:
		if (wParam < ARRAYSIZEOF(pcKeyMap) && pcKeyMap[wParam])
			return OnKeyUp((int)wParam, lParam);
		break;
	case WM_KEYUP:        return OnKeyUp((int)wParam, lParam);
	case WM_KEYDOWN:      return OnKeyDown((int)wParam, lParam);
	#if !defined _USRDLL					// not in DLL version
		case WM_COPYDATA: return OnCopyData((PCOPYDATASTRUCT) lParam);
	#endif
	}
	return DefWindowProc(hWindow, uMsg, wParam, lParam);
}

// The arguments of the command line. __targv is the wide list of the C library in a Unicode build, and the
// start code fills that one only when the entry point of the program is the wide one: with WinMain() it is
// a null pointer (Visual C++). Without it the list is made from the command line itself (Windows 2000 and
// later); it stays until the program ends.
static VOID GetArguments(VOID)
{
	nArgc = __argc;							// no. of command line arguments
	ppArgv = (LPCTSTR *) __targv;			// command line arguments
	#if defined _UNICODE
	if (ppArgv == NULL)
	{
		// not in the headers of every compiler
		typedef LPWSTR * (WINAPI *COMMANDLINETOARGV)(LPCWSTR lpCmdLine, int *pNumArgs);
		COMMANDLINETOARGV pCommandLineToArgv = NULL;
		HMODULE hLib = LoadLibrary(_T("shell32.dll"));
		int nCount = 0;

		if (hLib != NULL) pCommandLineToArgv = (COMMANDLINETOARGV) GetProcAddress(hLib,"CommandLineToArgvW");
		if (pCommandLineToArgv != NULL) ppArgv = (LPCTSTR *) pCommandLineToArgv(GetCommandLineW(),&nCount);
		nArgc = (ppArgv != NULL) ? nCount : 0;	// no list: a start without a file
	}
	#endif
	return;
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrevInst, LPSTR lpCmdLine, int nCmdShow)
{
	MSG msg;
	WNDCLASS wc;
	ATOM classAtom;
	WSADATA wsd;
	RECT rectWindow;
	HACCEL hAccel;
	DWORD dwThreadId;
	DWORD dwProcessor;
	HSZ hszService, hszTopic;				// variables for DDE server
	LPTSTR lpFilePart;

	// module handle to kernel32
	const HMODULE hmKernel32 = GetModuleHandle(_T("kernel32"));

	// enable memory leak detection
	_CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);

	hApp = hInst;
	GetArguments();						// command line arguments

	if (!QueryPerformanceFrequency(&lFreq))	// init high resolution counter
	{
		AbortMessage(
			_T("No high resolution timer available.\n")
			_T("This application will now terminate."));
		return FALSE;
	}

	wc.style = CS_BYTEALIGNCLIENT;
	wc.lpfnWndProc = (WNDPROC)MainWndProc;
	wc.cbClsExtra = 0;
	wc.cbWndExtra = 0;
	wc.hInstance = hInst;
	wc.hIcon = LoadIcon(hInst, MAKEINTRESOURCE(IDI_EMU42));
	wc.hCursor = NULL;
	wc.hbrBackground = NULL;
	wc.lpszMenuName = MAKEINTRESOURCE(IDR_MENU);
	wc.lpszClassName = _T("CEmu42");

	if (!(classAtom = RegisterClass(&wc)))
	{
		AbortMessage(
			_T("CEmu42 class registration failed.\n")
			_T("This application will now terminate."));
		return FALSE;
	}

	// read emulator settings
	GetCurrentDirectory(ARRAYSIZEOF(szCurrentDirectory),szCurrentDirectory);
	ReadSettings();

	// running an instance of me?
	if (bSingleInstance && (hWnd = FindWindow(MAKEINTATOM(classAtom),NULL)) != NULL)
	{
		COPYDATASTRUCT sCDS;

		if (IsIconic(hWnd))					// window minimized
			ShowWindow(hWnd,SW_RESTORE);	// show window

		// put the window into foreground
		ForceForegroundWindow(GetLastActivePopup(hWnd));

		if (nArgc >= 2)						// use decoded parameter line
		{
			LPTSTR lpFilePart;				// address of file name in path
			DWORD  dwLength;				// file name length

			// get full path file name
			GetFullPathName(ppArgv[1],ARRAYSIZEOF(szBufferFilename),szBufferFilename,&lpFilePart);

			// size of file name incl. EOS
			dwLength = lstrlen(szBufferFilename) + 1;
			sCDS.cbData = dwLength * sizeof(WCHAR);

			#if defined _UNICODE
			{
				sCDS.lpData = szBufferFilename;
			}
			#else
			{
				sCDS.lpData = _alloca(sCDS.cbData);
				if (sCDS.lpData != NULL)
				{
					MultiByteToWideChar(CP_ACP, MB_PRECOMPOSED, szBufferFilename, dwLength,
										(LPWSTR) sCDS.lpData, sCDS.cbData);
				}
				else
				{
					sCDS.cbData = 0;		// size of file name
				}
			}
			#endif
		}
		else
		{
			sCDS.lpData = NULL;				// file name
			sCDS.cbData = 0;				// size of file name
		}

		// fill the COPYDATA structure and send file name to other instance
		sCDS.dwData = CDID_FILENAME;		// function identifier
		SendMessage(hWnd,WM_COPYDATA,(WPARAM) NULL,(LPARAM) &sCDS);
		return 0;							// quit program
	}

	// disable TIMER_RESOLUTION throttling for Windows 11 and later
	{
		typedef const BOOL(WINAPI* LPFN_SPI)(HANDLE hProcess,INT ProcessInformationClass,LPVOID ProcessInformation,DWORD ProcessInformationSize);

		// SetProcessInformation() is available since Windows 8, PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION since Windows 11
		LPFN_SPI fnSetProcessInformation = (LPFN_SPI)GetProcAddress(hmKernel32, "SetProcessInformation");

		if (fnSetProcessInformation != NULL)			// running on Windows 8 or later 
		{
			PROCESS_POWER_THROTTLING_STATE Ppts;

			ZeroMemory(&Ppts,sizeof(Ppts));
			Ppts.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
			Ppts.ControlMask = PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;

			// don't check for success, success only on Windoes 11 and later
			fnSetProcessInformation(GetCurrentProcess(),ProcessPowerThrottling,&Ppts,sizeof(Ppts));
		}
	}

	// Create window
	rectWindow.left   = 0;
	rectWindow.top    = 0;
	rectWindow.right  = 256;
	rectWindow.bottom = 0;
	AdjustWindowRect(&rectWindow, STYLE_TITLE, TRUE);

	hWnd = CreateWindow(MAKEINTATOM(classAtom),PLUS_UNTITLED_T,
		STYLE_TITLE,
		CW_USEDEFAULT, CW_USEDEFAULT,
		rectWindow.right  - rectWindow.left,
		rectWindow.bottom - rectWindow.top,
		NULL,NULL,hApp,NULL);

	if (hWnd == NULL)
	{
		AbortMessage(_T("Window creation failed."));
		return FALSE;
	}

	DarkModeInit(hWnd);
	VERIFY(hAccel = LoadAccelerators(hInst, MAKEINTRESOURCE(IDR_MENU)));

	// initialization
	szCurrentKml[0] = 0;					// no KML file selected
	SetSpeed(bRealSpeed);					// set speed
	MruInit(6);								// init MRU entries

	// create auto event handle
	hEventShutdn = CreateEvent(NULL,FALSE,FALSE,NULL);
	if (hEventShutdn == NULL)
	{
		AbortMessage(_T("Event creation failed."));
		DestroyWindow(hWnd);
		return FALSE;
	}

	nState     = SM_RUN;					// init state must be <> nNextState
	nNextState = SM_INVALID;				// go into invalid state
	hThread = CreateThread(NULL, 0, (LPTHREAD_START_ROUTINE)&WorkerThread, NULL, CREATE_SUSPENDED, &dwThreadId);
	if (hThread == NULL)
	{
		CloseHandle(hEventShutdn);			// close event handle
		AbortMessage(_T("Thread creation failed."));
		DestroyWindow(hWnd);
		return FALSE;
	}

	// get processor for Saturn CPU thread
	{
		// GetCurrentProcessorNumber() is available since Windows Vista
		typedef const DWORD (WINAPI *LPFN_GCPN)(VOID);
		LPFN_GCPN fnGetCurrentProcessorNumber = (LPFN_GCPN) GetProcAddress(hmKernel32,"GetCurrentProcessorNumber");

		if (fnGetCurrentProcessorNumber != NULL)								// running on Vista or later
		{
			dwProcessor = fnGetCurrentProcessorNumber();						// get current processor number
		}
		else
		{
			// SetThreadIdealProcessor() is available since Windows NT4.0
			typedef const DWORD (WINAPI *LPFN_STIP)(HANDLE hThread,DWORD dwIdealProcessor);
			LPFN_STIP fnSetThreadIdealProcessor = (LPFN_STIP) GetProcAddress(hmKernel32,"SetThreadIdealProcessor");

			dwProcessor = (fnSetThreadIdealProcessor != NULL)					// running on NT4.0 or later
						? fnSetThreadIdealProcessor(hThread,MAXIMUM_PROCESSORS)	// get ideal processor no.
						: 0;													// select 1st processor
		}
	}

	// bind Saturn CPU emulation thread to selected processor
	// on multiprocessor machines for QueryPerformanceCounter()
	if (dwProcessor < sizeof(DWORD_PTR) * 8)
		SetThreadAffinityMask(hThread,(DWORD_PTR) 1 << dwProcessor);
	KmlTrace("Startup: starting emulation thread");
	if (ResumeThread(hThread) == (DWORD) -1)
	{
		AbortMessage(_T("Could not start the emulation thread."));
		return FALSE;
	}
	{
		DWORD start = GetTickCount();
		while (nState != nNextState)
		{
			if (GetTickCount() - start >= 10000 || WaitForSingleObject(hThread,1) != WAIT_TIMEOUT)
			{
				KmlTrace("Startup: emulation thread failed to initialize");
				AbortMessage(_T("The emulation thread did not initialize."));
				return FALSE;
			}
		}
	}
	KmlTrace("Startup: emulation thread initialized");

	idDdeInst = 0;							// initialize DDE server
	if (DdeInitialize(&idDdeInst,(PFNCALLBACK) &DdeCallback,
					  APPCLASS_STANDARD |
					  CBF_FAIL_EXECUTES | CBF_FAIL_ADVISES |
					  CBF_SKIP_REGISTRATIONS | CBF_SKIP_UNREGISTRATIONS,0))
	{
		TerminateThread(hThread, 0);		// kill emulation thread
		CloseHandle(hEventShutdn);			// close event handle
		AbortMessage(_T("Could not initialize server!"));
		DestroyWindow(hWnd);
		return FALSE;
	}

	// init clipboard format and name service
	uCF_HpObj = RegisterClipboardFormat(_T(CF_HPOBJ));
	hszService = DdeCreateStringHandle(idDdeInst,szAppName,0);
	hszTopic   = DdeCreateStringHandle(idDdeInst,szTopic,0);
	DdeNameService(idDdeInst,hszService,NULL,DNS_REGISTER);

	SoundOpen(uWaveDevId);					// open waveform-audio output device

	_ASSERT(hWnd != NULL);
	_ASSERT(hWindowDC != NULL);

	if (nArgc >= 2)							// use decoded parameter line
		lstrcpyn(szBufferFilename,ppArgv[1],ARRAYSIZEOF(szBufferFilename));
	else									// use last document setting
		ReadLastDocument(szBufferFilename, ARRAYSIZEOF(szBufferFilename));

	if (szBufferFilename[0])				// given default document
	{
		SetWindowPathTitle(szBufferFilename);
		if (OpenDocument(szBufferFilename))
		{
			MruAdd(szCurrentFilename);
			ShowWindow(hWnd,nCmdShow);
			goto start;
		}
	}

	SetWindowTitle(NULL);
	ShowWindow(hWnd,nCmdShow);				// show emulator menu

	// no default document, ask for new one
	if (NewDocument()) SetWindowTitle(_T("Untitled"));

start:
	VERIFY(WSAStartup(MAKEWORD(1,1),&wsd) == 0);

	if (bStartupBackup) SaveBackup();		// make a RAM backup at startup
	if (pbyRom) SwitchToState(SM_RUN);

	while (GetMessage(&msg, NULL, 0, 0))
	{
		// keys typed into the stack and registers window are its own
		if (hDlgRegisters && IsDialogMessage(hDlgRegisters, &msg)) continue;
		if (   !TranslateAccelerator(hWnd, hAccel, &msg)
			&& (hDlgDebug      == NULL || !IsDialogMessage(hDlgDebug,      &msg))
			&& (hDlgFind       == NULL || !IsDialogMessage(hDlgFind,       &msg))
			&& (hDlgProfile    == NULL || !IsDialogMessage(hDlgProfile,    &msg))
			&& (hDlgRplObjView == NULL || !IsDialogMessage(hDlgRplObjView, &msg)))
		{
			TranslateMessage(&msg);
			DispatchMessage(&msg);
		}
	}

	WSACleanup();							// cleanup network stack

	// clean up DDE server
	DdeNameService(idDdeInst, hszService, NULL, DNS_UNREGISTER);
	DdeFreeStringHandle(idDdeInst, hszService);
	DdeFreeStringHandle(idDdeInst, hszTopic);
	DdeUninitialize(idDdeInst);

	SoundClose();							// close waveform-audio output device

	WriteLastDocumentName();				// save last document setting
	WriteSettings();						// save emulation settings

	CloseHandle(hThread);					// close thread handle
	CloseHandle(hEventShutdn);				// close event handle
	_ASSERT(nState == SM_RETURN);			// emulation thread down?
	ResetDocument();
	ResetBackup();
	MruCleanup();
	_ASSERT(pKml == NULL);					// KML script not closed
	_ASSERT(szTitle == NULL);				// freed allocated memory
	_ASSERT(hPalette == NULL);				// freed resource memory

	DarkModeExit();
	return (int) msg.wParam;
	UNREFERENCED_PARAMETER(lpCmdLine);
	UNREFERENCED_PARAMETER(hPrevInst);
}
