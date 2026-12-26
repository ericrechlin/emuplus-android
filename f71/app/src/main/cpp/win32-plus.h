// Emu71+'s own Win32 declarations, included at the end of the shared
// win32-layer.h (COMMON_APP_WIN32_EXTRA in common-config.h).
#pragma once

//#### Win32 pieces for the HP-IL drives, the video device and the program loader (win32-extras.c)

#define _stricmp strcasecmp
#define _vsnprintf vsnprintf
#define lstrcpynA lstrcpyn
#define lstrcpynW lstrcpyn
extern DWORD GetEnvironmentVariable(LPCSTR name, LPSTR buffer, DWORD size);
#define CSIDL_LOCAL_APPDATA 0x001c
#define CSIDL_FLAG_CREATE 0x8000
#define SHGFP_TYPE_CURRENT 0
extern long SHGetFolderPath(HWND, int, HANDLE, DWORD, LPSTR path);
extern BOOL CreateDirectory(LPCSTR path, LPVOID security);
#ifndef FILE_ATTRIBUTE_DIRECTORY
#define FILE_ATTRIBUTE_DIRECTORY 0x10
#define FILE_ATTRIBUTE_READONLY 0x01
#endif
#ifndef ERROR_FILE_NOT_FOUND
#define ERROR_FILE_NOT_FOUND 2
#define ERROR_PATH_NOT_FOUND 3
#endif
extern DWORD GetFileAttributes(LPCSTR path);
typedef struct { DWORD dwFileAttributes; DWORD nFileSizeHigh, nFileSizeLow; } WIN32_FILE_ATTRIBUTE_DATA;
#define GetFileExInfoStandard 0
extern BOOL GetFileAttributesEx(LPCSTR path, int level, WIN32_FILE_ATTRIBUTE_DATA *data);
#define InterlockedExchange(p,v) __atomic_exchange_n((p),(v),__ATOMIC_SEQ_CST)
#define InterlockedCompareExchange(p,v,c) __sync_val_compare_and_swap((p),(c),(v))
#define InterlockedIncrement(p) __sync_add_and_fetch((p),1)
#define InterlockedDecrement(p) __sync_sub_and_fetch((p),1)

// The dialogs of the program loader (LOADPROG.C) go to the UI of the app
#define PM_REMOVE 1
#define WM_KEYFIRST 0x0100
#define WM_KEYLAST 0x0109
#define WM_CLOSE 0x0010
#define SW_SHOW 5
extern BOOL PeekMessage(LPMSG msg, HWND hwnd, UINT min, UINT max, UINT remove);
#define IsDialogMessage(h,m) FALSE
#define TranslateMessage(m) ((void)0)
#define DispatchMessage(m) ((void)0)
#define ShowWindow(h,c) ((void)0)
extern HWND CreateDialog(HINSTANCE, LPCSTR, HWND, DLGPROC);
extern BOOL SetDlgItemTextA(HWND dlg, int id, LPCSTR text);
extern BOOL SetWindowTextA(HWND dlg, LPCSTR text);
extern int AndroidAskQuestion(LPCTSTR title, LPCTSTR text);
extern int AndroidShowMessage(LPCTSTR title, LPCTSTR text);
#define OFN_ALLOWMULTISELECT 0
#define DragQueryFile(h,i,b,n) 0
#define DragFinish(h) ((void)0)

// Edit, Paste of LOADPROG.C reads the clipboard as wide text
#define CF_UNICODETEXT 13
extern HANDLE AndroidClipboardData(UINT format);
extern void AndroidCharText(DWORD code, LPSTR text);

extern BOOL FlushFileBuffers(HANDLE h);
extern BOOL DeleteFile(LPCSTR path);
#define MOVEFILE_REPLACE_EXISTING 1
#define MOVEFILE_WRITE_THROUGH 8
extern BOOL MoveFileEx(LPCSTR from, LPCSTR to, DWORD flags);
#define _ttoi atoi

// Types the resizable-window header of the emu71plus core (SCALEWIN.H) names
typedef struct tagSIZE { LONG cx; LONG cy; } SIZE, *PSIZE, *LPSIZE;
typedef struct tagMINMAXINFO { POINT ptReserved; POINT ptMaxSize; POINT ptMaxPosition; POINT ptMinTrackSize; POINT ptMaxTrackSize; } MINMAXINFO, *PMINMAXINFO, *LPMINMAXINFO;
extern BOOL EqualRect(const RECT *a, const RECT *b);
extern BOOL IntersectRect(RECT *out, const RECT *a, const RECT *b);

// More Windows names the emu71plus core (KML.C) uses; the chooser dialog of the
// script is answered by the app's own list (DialogBoxParam), not run
#define FILE_APPEND_DATA 4
#define OPEN_ALWAYS 4
#define DWLP_USER 16
#define CB_GETCOUNT 0x146
#define SetWindowLongPtr(w,i,v) ((LONG_PTR)0)
#define lstrlenA lstrlen
extern DWORD GetModuleFileName(HINSTANCE module, LPTSTR path, DWORD n);

#ifndef MoveMemory
#define MoveMemory(d,s,n) memmove((d),(s),(n))
#endif
