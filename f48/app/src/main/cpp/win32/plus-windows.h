#pragma once
#include <errno.h>
#include <unistd.h>
#include <strings.h>
#define _tcsicmp strcasecmp
typedef struct { LONG cx,cy; } SIZE;
typedef struct MINMAXINFO *LPMINMAXINFO;
typedef LARGE_INTEGER ULARGE_INTEGER;
#define HighPart d.HiPart
#define FILE_ATTRIBUTE_DIRECTORY 0x10
#define FILE_APPEND_DATA 4
#define FILE_SHARE_DELETE 4
#define OPEN_ALWAYS 4
#define CREATE_NEW 1
#define DWLP_USER 16
#define CB_GETCOUNT 0x146
#define SetWindowLongPtr(w,i,v) ((LONG_PTR)0)
#define lstrlenA lstrlen
#define lstrcpynA lstrcpyn
#define SetLastError(e) (errno=(e))
#define CreateFileA CreateFile
#define DeleteFile(p) (unlink(p)==0)
#define DeleteFileA DeleteFile
#define FlushFileBuffers(h) (fsync((h)->fileDescriptor)==0)
#define ERROR 0
DWORD GetFileAttributes(LPCTSTR path);
DWORD GetModuleFileName(HINSTANCE module,LPTSTR path,DWORD n);
DWORD GetEnvironmentVariable(LPCTSTR key,LPTSTR value,DWORD n);
BOOL GetFileTime(HANDLE h,FILETIME *created,FILETIME *accessed,FILETIME *modified);
LONG CompareFileTime(const FILETIME *a,const FILETIME *b);
BOOL IntersectRect(RECT *out,const RECT *a,const RECT *b);
BOOL EqualRect(const RECT *a,const RECT *b);
int SaveDC(HDC dc);
int IntersectClipRect(HDC dc,int x,int y,int r,int b);
BOOL RestoreDC(HDC dc,int saved);
