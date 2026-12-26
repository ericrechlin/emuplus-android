//
//   VC6COMPAT.H
//
//   What the Visual C++ 6 headers lack that the program uses: constants and messages of later versions of
//   Windows and of the common controls, and the multiple monitor API. Every definition is guarded by what
//   it defines, so a compiler whose headers have the name never sees ours (the MinGW and Visual Studio
//   builds use the headers' own); PCH.H includes this file once windows.h and commctrl.h are in.
//
//   Free software, under the terms of the GNU General Public License as
//   published by the Free Software Foundation: version 2 of the License, or
//   (at your option) any later version.  It comes without any warranty.
//

#if !defined _VC6COMPAT_H
#define _VC6COMPAT_H

#if defined EMUPLUS_VC6

#ifndef SIZE_MAX
#define SIZE_MAX ((size_t) -1)							// <stdint.h>, which VC6 does not have
#endif

#ifndef DWLP_USER
#define DWLP_USER DWL_USER								// the 32 bit window long of a dialog for the program
#endif

#ifndef BS_TYPEMASK
#define BS_TYPEMASK 0x0000000FL
#endif

#ifndef WM_CHANGEUISTATE
#define WM_CHANGEUISTATE 0x0127
#endif
#ifndef WM_UPDATEUISTATE
#define WM_UPDATEUISTATE 0x0128
#endif
#ifndef WM_QUERYUISTATE
#define WM_QUERYUISTATE 0x0129
#endif
#ifndef UISF_HIDEFOCUS
#define UISF_HIDEFOCUS 0x1
#endif
#ifndef UISF_HIDEACCEL
#define UISF_HIDEACCEL 0x2
#endif

#ifndef TB_SETIMAGELIST
#define TB_SETIMAGELIST (WM_USER+48)
#endif
#ifndef TB_GETIMAGELIST
#define TB_GETIMAGELIST (WM_USER+49)
#endif
#ifndef TB_GETBUTTONSIZE
#define TB_GETBUTTONSIZE (WM_USER+58)
#endif

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

#ifndef MONITOR_DEFAULTTONEAREST						// multiple monitors (Windows 98, 2000 and later)
#define MONITOR_DEFAULTTONULL 0x00000000
#define MONITOR_DEFAULTTOPRIMARY 0x00000001
#define MONITOR_DEFAULTTONEAREST 0x00000002

typedef struct tagHMONITOR { int unused; } *HMONITOR;

typedef struct tagMONITORINFO
{
	DWORD cbSize;
	RECT rcMonitor;
	RECT rcWork;
	DWORD dwFlags;
} MONITORINFO, *LPMONITORINFO;

// The functions of user32.dll where there are, else the one screen: Windows 95 and NT 4 have no others
static HMONITOR CompatMonitorFromWindow(HWND hWnd, DWORD dwFlags)
{
	typedef HMONITOR (WINAPI *FN)(HWND, DWORD);
	FN fn = (FN) GetProcAddress(GetModuleHandleA("user32.dll"), "MonitorFromWindow");
	return fn != NULL ? fn(hWnd, dwFlags) : (HMONITOR) 1;
}

static HMONITOR CompatMonitorFromRect(const RECT *lprc, DWORD dwFlags)
{
	typedef HMONITOR (WINAPI *FN)(const RECT *, DWORD);
	FN fn = (FN) GetProcAddress(GetModuleHandleA("user32.dll"), "MonitorFromRect");
	return fn != NULL ? fn(lprc, dwFlags) : (HMONITOR) 1;
}

static BOOL CompatGetMonitorInfo(HMONITOR hMonitor, MONITORINFO *lpmi)
{
	typedef BOOL (WINAPI *FN)(HMONITOR, MONITORINFO *);
	FN fn = (FN) GetProcAddress(GetModuleHandleA("user32.dll"), "GetMonitorInfoA");
	if (fn != NULL) return fn(hMonitor, lpmi);
	if (lpmi == NULL || lpmi->cbSize < sizeof(MONITORINFO)) return FALSE;
	lpmi->rcMonitor.left = lpmi->rcMonitor.top = 0;
	lpmi->rcMonitor.right = GetSystemMetrics(SM_CXSCREEN);
	lpmi->rcMonitor.bottom = GetSystemMetrics(SM_CYSCREEN);
	if (!SystemParametersInfo(SPI_GETWORKAREA, 0, &lpmi->rcWork, 0)) lpmi->rcWork = lpmi->rcMonitor;
	lpmi->dwFlags = 1;									// MONITORINFOF_PRIMARY
	return TRUE;
}

#define MonitorFromWindow CompatMonitorFromWindow
#define MonitorFromRect CompatMonitorFromRect
#define GetMonitorInfo CompatGetMonitorInfo
#endif

// One time initialization: Windows Vista and later, and in the headers of the later SDKs only. Ours, always
// here: the headers that have it may have the names but not the functions, for the Windows version asked.
#undef INIT_ONCE_STATIC_INIT
typedef LONG CompatInitOnce;							// 0: not yet, 1: running, 2: done
typedef BOOL (CALLBACK *CompatInitOnceFn)(CompatInitOnce *InitOnce, PVOID Parameter, PVOID *Context);
#define INIT_ONCE CompatInitOnce
#define PINIT_ONCE CompatInitOnce *
#define PINIT_ONCE_FN CompatInitOnceFn
#define INIT_ONCE_STATIC_INIT 0

static BOOL CompatInitOnceExecuteOnce(CompatInitOnce *once, CompatInitOnceFn fn, PVOID param, PVOID *context)
{
	BOOL ok;
	for (;;)
	{
		LONG was = InterlockedExchange(once, 1);		// take it
		if (was == 2)									// done before: put that back
		{
			InterlockedExchange(once, 2);
			return TRUE;
		}
		if (was == 0)									// ours: run it, once for all
		{
			ok = fn(once, param, context);
			InterlockedExchange(once, ok ? 2 : 0);		// a failed run may be tried again
			return ok;
		}
		Sleep(1);										// another thread is running it
	}
}
#define InitOnceExecuteOnce CompatInitOnceExecuteOnce

#ifndef MIIM_STRING
#define MIIM_STRING 0x00000040							// menu item text through dwTypeData
#endif

// The shell folders: the constants, and SHGetFolderPath(), which is in shfolder.dll (Windows 95, 98, NT 4)
// or shell32.dll (2000 and later) and in the headers of later SDKs only. It is looked up when it is called.
#include <shlobj.h>
#ifndef CSIDL_LOCAL_APPDATA
#define CSIDL_LOCAL_APPDATA 0x001C
#endif
#ifndef CSIDL_FLAG_CREATE
#define CSIDL_FLAG_CREATE 0x8000
#endif
#ifndef SHGFP_TYPE_CURRENT
#define SHGFP_TYPE_CURRENT 0
#endif

typedef HRESULT (WINAPI *COMPAT_SHGETFOLDERPATH)(HWND hwnd, int csidl, HANDLE hToken, DWORD dwFlags, LPTSTR pszPath);

static HRESULT CompatSHGetFolderPath(HWND hwnd, int csidl, HANDLE hToken, DWORD dwFlags, LPTSTR pszPath)
{
#if defined UNICODE
	static const char szName[] = "SHGetFolderPathW";
#else
	static const char szName[] = "SHGetFolderPathA";
#endif
	static COMPAT_SHGETFOLDERPATH pFolderPath = NULL;
	if (pFolderPath == NULL)
	{
		HMODULE hLib = LoadLibrary(TEXT("shell32.dll"));
		if (hLib != NULL) pFolderPath = (COMPAT_SHGETFOLDERPATH) GetProcAddress(hLib, szName);
		if (pFolderPath == NULL)
		{
			hLib = LoadLibrary(TEXT("shfolder.dll"));
			if (hLib != NULL) pFolderPath = (COMPAT_SHGETFOLDERPATH) GetProcAddress(hLib, szName);
		}
		if (pFolderPath == NULL) return E_FAIL;
	}
	return pFolderPath(hwnd, csidl, hToken, dwFlags, pszPath);
}
#undef SHGetFolderPath
#define SHGetFolderPath CompatSHGetFolderPath

// Large files: GetFileSizeEx() and SetFilePointerEx() are Windows 2000 and later, in the headers of the
// later SDKs only. The calls of Windows 95 and later do the same.
static BOOL CompatGetFileSizeEx(HANDLE hFile, PLARGE_INTEGER lpFileSize)
{
	DWORD high = 0;
	DWORD low = GetFileSize(hFile, &high);
	if (low == 0xFFFFFFFF && GetLastError() != NO_ERROR) return FALSE;
	lpFileSize->LowPart = low;
	lpFileSize->HighPart = (LONG) high;
	return TRUE;
}

static BOOL CompatSetFilePointerEx(HANDLE hFile, LARGE_INTEGER liDistanceToMove, PLARGE_INTEGER lpNewFilePointer,
                                   DWORD dwMoveMethod)
{
	LONG high = liDistanceToMove.HighPart;
	DWORD low = SetFilePointer(hFile, (LONG) liDistanceToMove.LowPart, &high, dwMoveMethod);
	if (low == 0xFFFFFFFF && GetLastError() != NO_ERROR) return FALSE;
	if (lpNewFilePointer != NULL)
	{
		lpNewFilePointer->LowPart = low;
		lpNewFilePointer->HighPart = high;
	}
	return TRUE;
}

#if !defined(__GNUC__)
// The SDK of VC6 declares these without volatile, and the compare and exchange with pointers
#define InterlockedExchange(t,v) InterlockedExchange((LPLONG)(t),(v))
#define InterlockedCompareExchange(t,v,c) \
	((LONG) InterlockedCompareExchange((PVOID *)(t),(PVOID)(LONG)(v),(PVOID)(LONG)(c)))
#endif

// The C library of VC6 has _vsnprintf() only, which does not end the text it cuts short
#include <stdarg.h>
#include <stdio.h>
static __inline int CompatSnprintf(char *pszText, size_t nSize, const char *pszFormat, ...)
{
	va_list args;
	int nLength;

	va_start(args,pszFormat);
	nLength = _vsnprintf(pszText,nSize,pszFormat,args);
	va_end(args);
	if (nSize != 0) pszText[nSize-1] = 0;
	return nLength;
}
#define snprintf CompatSnprintf

#define GetFileSizeEx CompatGetFileSizeEx
#define SetFilePointerEx CompatSetFilePointerEx

#endif // EMUPLUS_VC6

#ifndef WC_NO_BEST_FIT_CHARS
#define WC_NO_BEST_FIT_CHARS 0x00000400	// Windows 98 and 2000; not in the headers of VC6
#endif

#endif
