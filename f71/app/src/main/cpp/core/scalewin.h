// Android scales the composited skin in MainScreenView. Use the desktop
// fixed-window path for LCD compositing, annunciators and key hit testing.
#pragma once
#include "SCALE.H"
#define bAllowScaling FALSE
#define ScaleIsActive() FALSE
#define ScaleKmlStart(filename,mul,div) FALSE
#define ScaleRefreshMaximized() FALSE
void AndroidTerminalStop(void);
#define ScaleKmlStop() AndroidTerminalStop()
#define ScaleUpdateWindowStyle() ((void)0)
#define ScaleDrawButton(id,down) ((void)0)
#define ScaleDrawAnnunciator(id,set,lit,color) ((void)0)
#define ScaleHitKmlButton(id,x,y) FALSE
#define ScaleZoneCursor(x,y,cursor) (cursor)
#define ScaleResizeWindow() ((void)0)
#define ScaleLcdChanged() ((void)0)
#define ScaleLcdChangedRect(rect) ((void)0)
#define AdjustScaleWindowRect AdjustWindowRect
void GetScaledLcd(ScaleLcd *lcd);
UINT GetKmlButtons(ScaleButton *out, UINT capacity);
void ScaleSkinSettingsKey(LPCTSTR filename, LPTSTR key);
static inline BOOL EqualRect(const RECT *a, const RECT *b) {
    return a->left == b->left && a->top == b->top &&
           a->right == b->right && a->bottom == b->bottom;
}
static inline BOOL IntersectRect(RECT *out, const RECT *a, const RECT *b) {
    RECT r = {max(a->left,b->left), max(a->top,b->top),
              min(a->right,b->right), min(a->bottom,b->bottom)};
    if (IsRectEmpty(&r)) { SetRectEmpty(out); return FALSE; }
    *out = r;
    return TRUE;
}

// The Large Screen (android-terminal.c)
#include "TERMINAL.H"
BOOL ScaleLcdShown(void);						// FALSE: the view shows the screen of the HP-IL video device, not the dots
VOID ScaleVideoScreen(const Terminal *t);		// HPILVID.C: the screen as it is now
VOID ScaleVideoChanged(void);					// HPILVID.C: the screen changed (any thread)
int TerminalHintAt(int x, int y);				// 1..12 over a key hint of the strip, else 0
void TerminalHintPress(int hint);				// 0: no hint is pressed
UINT ScaleTerminalText(LPSTR szText, UINT nSize);	// Copy Screen Text: the rows of the Large Screen (CR LF); 0 without one
HBITMAP ScaleTerminalCopyBitmap(void);			// EMU71.C's Edit, Copy Screen: NULL; the app copies the glass itself
