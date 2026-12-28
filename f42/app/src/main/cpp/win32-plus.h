// Emu42+'s own Win32 declarations, included at the end of the shared
// win32-layer.h (COMMON_APP_WIN32_EXTRA in common-config.h).
#pragma once

/* Types and calls used by the desktop face and KML code. Android owns the
 * outer window and chooser, so native window chrome has no client area. */
typedef struct { LONG cx, cy; } SIZE;
typedef void *LPMINMAXINFO;
#define CB_GETCOUNT 0x146
#define DWLP_USER 8
#define SetWindowLongPtr(window, index, value) ((void)0)
#define FILE_APPEND_DATA 4
#define OPEN_ALWAYS 4
#define FILE_ATTRIBUTE_DIRECTORY 16
#define _tcsnicmp strncasecmp
#define lstrlenA strlen
#include <unistd.h>
#define FlushFileBuffers(h) (fsync((h)->fileDescriptor)==0)
#define IsZoomed(window) FALSE
extern DWORD GetEnvironmentVariable(LPCTSTR name, LPTSTR buf, DWORD size);
extern DWORD GetModuleFileName(HINSTANCE module, LPTSTR buf, DWORD size);
extern DWORD GetFileAttributes(LPCTSTR path);
extern BOOL IntersectRect(LPRECT dst, const RECT *a, const RECT *b);
extern char adaptiveRoot[MAX_PATH], photoRoot[MAX_PATH];
#define EqualRect(a,b) (!memcmp((a),(b),sizeof(RECT)))

void AndroidFacePixels(HDC dc);
JNIEnv *getJNIEnvironment(void);

void AndroidFaceSize(int *width,int *height);
BOOL AndroidRotateFace(void);
void AndroidRepaintFace(void);
int AndroidLcdMetric(int index);
BOOL ScaleIsActive(void);
