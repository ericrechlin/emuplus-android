// Emu28+'s own Win32 declarations, included at the end of the shared
// win32-layer.h (COMMON_APP_WIN32_EXTRA in common-config.h).
#pragma once

/* Windows interfaces used by Emu28+. Android owns the window and chooser. */
typedef struct { LONG cx, cy; } SIZE;
typedef void *LPMINMAXINFO;
#define FILE_ATTRIBUTE_DIRECTORY 0x10
#define FILE_APPEND_DATA 4
#define OPEN_ALWAYS 4
#define lstrlenA strlen
#include <unistd.h>
#define FlushFileBuffers(h) (fsync((h)->fileDescriptor)==0)
#define DWLP_USER 8
#define CB_GETCOUNT 0x146
#define SetWindowLongPtr(hwnd,index,value) ((void)0)
DWORD GetFileAttributes(LPCTSTR path);
DWORD GetModuleFileName(HINSTANCE instance, LPTSTR path, DWORD size);
DWORD GetEnvironmentVariable(LPCTSTR name, LPTSTR dest, DWORD size);
BOOL IntersectRect(RECT *out, const RECT *a, const RECT *b);
BOOL EqualRect(const RECT *a, const RECT *b);
