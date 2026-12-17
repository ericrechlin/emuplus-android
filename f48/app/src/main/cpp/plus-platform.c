#include "core/pch.h"
#include "core/Emu48.h"
#include "core/resource.h"
#include "core/scalewin.h"
#include <sys/stat.h>

/* Android fits and pans the fixed DIB through MainScreenView. */
BOOL bAllowScaling = FALSE;
BOOL ScaleIsActive(void) { return FALSE; }
BOOL ScaleKmlStart(LPCTSTR filename,INT mul,INT div) { return FALSE; }
void ScaleKmlStop(void) {}
void ScaleResizeWindow(void) {}
void ScaleUpdateWindowStyle(void) {}
BOOL ScaleRefreshMaximized(void) { return FALSE; }
void ScaleDrawButton(UINT id,BOOL down) {}
void ScaleDrawAnnunciator(UINT id,BOOL set,BOOL lit,DWORD color) {}
BOOL ScaleHitKmlButton(UINT id,UINT x,UINT y) { return FALSE; }
void ScaleLcdChangedRect(const RECT *rect) {}
void AdjustScaleWindowRect(RECT *rect,DWORD style,BOOL menu) { AdjustWindowRect(rect,style,menu); }
void ScaleSkinSettingsKey(LPCTSTR filename,LPTSTR key) {
    unsigned hash = 2166136261u;
    while (*filename) hash = (hash ^ (unsigned char)*filename++) * 16777619u;
    snprintf(key,16,"%08x",hash);
}

/* Christoph's EXMSGBOX.C centers Windows message boxes on the main window;
   Android shows the core's messages through its own dialogs. */
int AppMessageBox(HWND hwndParent,LPCTSTR lpText,LPCTSTR lpCaption,UINT uType) {
    return MessageBox(hwndParent,lpText,lpCaption,uType);
}

DWORD GetFileAttributes(LPCTSTR path) {
    struct stat st;
    if (stat(path,&st)) return INVALID_FILE_ATTRIBUTES;
    return S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
}
DWORD GetModuleFileName(HINSTANCE module,LPTSTR path,DWORD n) { return 0; }
DWORD GetEnvironmentVariable(LPCTSTR key,LPTSTR value,DWORD n) {
    const char *v = getenv(key);
    return v ? strlcpy(value,v,n) : 0;
}
BOOL GetFileTime(HANDLE h,FILETIME *created,FILETIME *accessed,FILETIME *modified) {
    struct stat st;
    if (!h || h->handleType != HANDLE_TYPE_FILE || fstat(h->fileDescriptor,&st)) return FALSE;
    if (modified) {
        uint64_t ticks = ((uint64_t)st.st_mtime + 11644473600ULL) * 10000000 + st.st_mtim.tv_nsec/100;
        modified->dwHighDateTime = ticks >> 32;
        modified->dwLowDateTime = ticks;
    }
    return TRUE;
}
LONG CompareFileTime(const FILETIME *a,const FILETIME *b) {
    if (a->dwHighDateTime != b->dwHighDateTime) return a->dwHighDateTime < b->dwHighDateTime ? -1 : 1;
    return (a->dwLowDateTime > b->dwLowDateTime) - (a->dwLowDateTime < b->dwLowDateTime);
}
BOOL EqualRect(const RECT *a,const RECT *b) { return !memcmp(a,b,sizeof(*a)); }
BOOL IntersectRect(RECT *out,const RECT *a,const RECT *b) {
    RECT r = {max(a->left,b->left),max(a->top,b->top),min(a->right,b->right),min(a->bottom,b->bottom)};
    *out = r;
    return r.left < r.right && r.top < r.bottom;
}
int SaveDC(HDC dc) { dc->savedClip = dc->clip; dc->hadClip = dc->clipped; return 1; }
int IntersectClipRect(HDC dc,int x,int y,int r,int b) {
    RECT rect = {x,y,r,b};
    if (dc->clipped) IntersectRect(&rect,&rect,&dc->clip);
    dc->clip = rect;
    dc->clipped = TRUE;
    return 1;
}
BOOL RestoreDC(HDC dc,int saved) { dc->clip = dc->savedClip; dc->clipped = dc->hadClip; return TRUE; }
