// What the resizable Windows window of the emu71plus core (SCALEWIN.C) does is
// not used on Android: the app fits and pans the fixed bitmap in MainScreenView.
// These are the entry points the core and the Android layer still call.
#include "pch.h"
#include "Emu71.h"
#include "resource.h"
#include "scalewin.h"
#include <sys/stat.h>

void AndroidTerminalStop(void);

BOOL bAllowScaling = FALSE;
BOOL bAllowScreenPixelStretching = FALSE;
BOOL bLockOrientation = FALSE;
BOOL bLockProportions = FALSE;
BOOL bScaleScreenSmoothly = FALSE;
BOOL bSnapToInteger = FALSE;

BOOL ScaleIsActive(void) { return FALSE; }
BOOL ScaleKmlStart(LPCTSTR filename, INT mul, INT div) { return FALSE; }
VOID ScaleKmlStop(void) { AndroidTerminalStop(); }
VOID ScaleResizeWindow(void) {}
VOID ScaleUpdateWindowStyle(void) {}
BOOL ScaleRefreshMaximized(void) { return FALSE; }
VOID ScaleDrawButton(UINT id, BOOL down) {}
VOID ScaleDrawAnnunciator(UINT id, BOOL set, BOOL lit, DWORD color) {}
BOOL ScaleHitKmlButton(UINT id, UINT x, UINT y) { return FALSE; }
VOID ScaleLcdChanged(void) {}
VOID ScaleLcdChangedRect(const RECT *rect) {}
VOID AdjustScaleWindowRect(LPRECT rect, DWORD style, BOOL menu) { AdjustWindowRect(rect, style, menu); }
HCURSOR ScaleZoneCursor(INT x, INT y, HCURSOR cursor) { return cursor; }

/* EXMSGBOX.C centers Windows message boxes on the main window; Android shows
   the core's messages through its own dialogs. */
int AppMessageBox(HWND hwndParent, LPCTSTR lpText, LPCTSTR lpCaption, UINT uType) {
    return MessageBox(hwndParent, lpText, lpCaption, uType);
}

DWORD GetModuleFileName(HINSTANCE module, LPTSTR path, DWORD n) { return 0; }
BOOL EqualRect(const RECT *a, const RECT *b) { return !memcmp(a, b, sizeof(*a)); }
BOOL IntersectRect(RECT *out, const RECT *a, const RECT *b) {
    RECT r = {max(a->left, b->left), max(a->top, b->top), min(a->right, b->right), min(a->bottom, b->bottom)};
    *out = r;
    return r.left < r.right && r.top < r.bottom;
}
VOID ScaleSkinSettingsKey(LPCTSTR filename, LPTSTR key) {
    unsigned hash = 2166136261u;
    while (*filename) hash = (hash ^ (unsigned char) *filename++) * 16777619u;
    snprintf(key, 16, "%08x", hash);
}
