/*
 *   exmsgbox.c
 *
 *   This file is part of Emu71
 *
 *   Copyright (C) 2026 Christoph Gieﬂelink
 *   Modified for Emu71+ in 2026 (see CHANGES-PLUS.md)
 *
 */
#include "pch.h"
#include "Emu71.h"

#if defined(__MINGW32__)
static __thread HHOOK hMsgBoxHook;
#else
static __declspec(thread) HHOOK hMsgBoxHook;
#endif

//################
//#
//#    Application centered MessageBox Helper Tool
//#
//################

static LRESULT CALLBACK AppMsgBoxHookProc(int nCode, WPARAM wParam, LPARAM lParam)
{
	if (nCode == HCBT_ACTIVATE)
	{
		HWND hwndMsgBox = (HWND)wParam;
		HWND hwndParent = GetParent(hwndMsgBox);

		if (hwndParent != NULL)
		{
			RECT rcParent, rcMsgBox;
			GetWindowRect(hwndParent, &rcParent);
			GetWindowRect(hwndMsgBox, &rcMsgBox);
			{
				const INT nParentWidth  = rcParent.right - rcParent.left;
				const INT nParentHeight = rcParent.bottom - rcParent.top;
				const INT nMsgBoxWidth  = rcMsgBox.right - rcMsgBox.left;
				const INT nMsgBoxHeight = rcMsgBox.bottom - rcMsgBox.top;

				// calculate new center position
				INT nPosX = rcParent.left + (nParentWidth - nMsgBoxWidth) / 2;
				INT nPosY = rcParent.top + (nParentHeight - nMsgBoxHeight) / 2;

				// make sure that the MessageBox is inside the screen area
				const INT nScreenWidth  = GetSystemMetrics(SM_CXSCREEN);
				const INT nScreenHeight = GetSystemMetrics(SM_CYSCREEN);
				if (nPosX < 0) nPosX = 0;
				if (nPosY < 0) nPosY = 0;
				if (nPosX + nMsgBoxWidth > nScreenWidth)   nPosX = nScreenWidth - nMsgBoxWidth;
				if (nPosY + nMsgBoxHeight > nScreenHeight) nPosY = nScreenHeight - nMsgBoxHeight;

				// move MessageBox
				SetWindowPos(hwndMsgBox, NULL, nPosX, nPosY, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
			}
		}

		// disable hook
		UnhookWindowsHookEx(hMsgBoxHook);
	}
	return CallNextHookEx(hMsgBoxHook, nCode, wParam, lParam);
}

// The title of a box by its icon. A caller that passes the title of the
// document (szTitle: "Untitled" for a new calculator) or none gets this one
// and not the name of the document.
static LPCTSTR IconCaption(UINT uType)
{
	switch (uType & MB_ICONMASK)
	{
	case MB_ICONSTOP:        return _T("Error");		// MB_ICONHAND, MB_ICONERROR
	case MB_ICONQUESTION:    return _T("Question");
	case MB_ICONEXCLAMATION: return _T("Warning");		// MB_ICONWARNING
	case MB_ICONINFORMATION: return _T("Information");	// MB_ICONASTERISK
	}
	return _T("Emu71+");
}

int AppMessageBox(HWND hwndParent, LPCTSTR lpText, LPCTSTR lpCaption, UINT uType)
{
	if (lpCaption == NULL || lpCaption[0] == 0 || lpCaption == szTitle ||
		(szTitle != NULL && lstrcmp(lpCaption, szTitle) == 0))
		lpCaption = IconCaption(uType);
	hMsgBoxHook = SetWindowsHookEx(WH_CBT, AppMsgBoxHookProc, NULL, GetCurrentThreadId());
	return MessageBox(hwndParent, lpText, lpCaption, uType);
}
