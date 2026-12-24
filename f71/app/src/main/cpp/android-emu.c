// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

#include "pch.h"
#include "resource.h"
#include "emu.h"
#include "io.h"
#include "kml.h"
#include "scalewin.h"
#include "debugger.h"
#include "win32-layer.h"
#include "android-hpil.h"

LPTSTR szTitle   = NULL;

CRITICAL_SECTION csGDILock;					// critical section for hWindowDC
CRITICAL_SECTION csLcdLock;					// critical section for display update
CRITICAL_SECTION csKeyLock;					// critical section for key scan
CRITICAL_SECTION csTLock;					// critical section for timer access
CRITICAL_SECTION csBitLock;					// critical section for bit manipulation of a byte
CRITICAL_SECTION csSlowLock;				// critical section for speed slow down
CRITICAL_SECTION csDbgLock;					// critical section for	debugger purpose
INT              nArgc;						// no. of command line arguments
LPCTSTR          *ppArgv;					// command line arguments
LARGE_INTEGER    lFreq;						// high performance counter frequency
HANDLE           hThread;
HANDLE           hEventShutdn;				// event handle to stop cpu thread

HINSTANCE        hApp = NULL;
HWND             hWnd = NULL;
HWND             hDlgDebug = NULL;			// handle for debugger dialog
HWND             hDlgFind = NULL;			// handle for debugger find dialog
HWND             hDlgProfile = NULL;		// handle for debugger profile dialog
HWND             hDlgMemMap = NULL;			// handle for debugger memory mapping  dialog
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
	return;
}

VOID ForceForegroundWindow(HWND hWnd)
{
	return;
}

//################
//#
//#    Clipboard Tool
//#
//################

VOID CopyItemsToClipboard(HWND hWnd)		// save selected Listbox Items to Clipboard
{
	return;
}

#define WIDTHBYTES(bits) ((((bits) + 31) / 32) * 4)

static BOOL AbsColorCmp(DWORD dwColor1,DWORD dwColor2,DWORD dwTol)
{
	DWORD dwDiff;

	dwDiff =  (DWORD) abs((INT) (dwColor1 & 0xFF) - (INT) (dwColor2 & 0xFF));
	dwColor1 >>= 8;
	dwColor2 >>= 8;
	dwDiff += (DWORD) abs((INT) (dwColor1 & 0xFF) - (INT) (dwColor2 & 0xFF));
	dwColor1 >>= 8;
	dwColor2 >>= 8;
	dwDiff += (DWORD) abs((INT) (dwColor1 & 0xFF) - (INT) (dwColor2 & 0xFF));

	return dwDiff > dwTol;					// FALSE = colors match
}

static BOOL LabColorCmp(DWORD dwColor1,DWORD dwColor2,DWORD dwTol)
{
	DWORD dwDiff;
	INT   nDiffCol;

	nDiffCol = (INT) (dwColor1 & 0xFF) - (INT) (dwColor2 & 0xFF);
	dwDiff = (DWORD) (nDiffCol * nDiffCol);
	dwColor1 >>= 8;
	dwColor2 >>= 8;
	nDiffCol = (INT) (dwColor1 & 0xFF) - (INT) (dwColor2 & 0xFF);
	dwDiff += (DWORD) (nDiffCol * nDiffCol);
	dwColor1 >>= 8;
	dwColor2 >>= 8;
	nDiffCol = (INT) (dwColor1 & 0xFF) - (INT) (dwColor2 & 0xFF);
	dwDiff += (DWORD) (nDiffCol * nDiffCol);
	dwTol *= dwTol;

	return dwDiff > dwTol;					// FALSE = colors match
}

BOOL AndroidTransparentPixel(DWORD rgba) {
    if (dwTColor == (DWORD)-1) return FALSE;
    if (dwTColorTol >= 1000) return !LabColorCmp(rgba, dwTColor, dwTColorTol - 1000);
    return !AbsColorCmp(rgba, dwTColor, dwTColorTol);
}

//
// WM_PAINT
//
extern BOOL AndroidPaintFaceAnnunciators(HDC target);

// The Large Screen (android-terminal.c) limits a paint to its glass when only the
// glass changed: the glass's picture covers that rectangle, so the background
// under it, and the per-pixel transparent-color pass of the blit, are needed
// there alone. A full-window paint costs about 130 ms on a software-rendered
// emulator, and the screen of the HP-IL video device changes several times a
// second while the calculator writes to it.
static const RECT *paintLimit;
void AndroidPaintLimit(const RECT *limit) { paintLimit = limit; }
extern BOOL AndroidTerminalGlassIn(const RECT *r);

static LRESULT OnPaint(HWND hWindow)
{
	PAINTSTRUCT Paint;
	HDC hPaintDC;

	PAINT_LOGD("PAINT OnPaint()");

	//UpdateWindowBars();						// update visibility of title and menu bar

	hPaintDC = BeginPaint(hWindow, &Paint);
	if (hMainDC != NULL)
	{
        BOOL adaptive;
		INT nxSize,nySize;

		RECT rcMainPaint;
		BOOL terminal;

		if (paintLimit)						// the Large Screen's glass alone
		{
			Paint.rcPaint.left   = max(Paint.rcPaint.left,paintLimit->left);
			Paint.rcPaint.top    = max(Paint.rcPaint.top,paintLimit->top);
			Paint.rcPaint.right  = min(Paint.rcPaint.right,paintLimit->right);
			Paint.rcPaint.bottom = min(Paint.rcPaint.bottom,paintLimit->bottom);
		}

		GetSizeLcdBitmap(&nxSize,&nySize);	// get LCD size

		EnterCriticalSection(&csGDILock);	// solving NT GDI problems
		for (;;)
		{
			rcMainPaint = Paint.rcPaint;
			rcMainPaint.left   += nBackgroundX;	// coordinates in source bitmap
			rcMainPaint.top    += nBackgroundY;
			rcMainPaint.right  += nBackgroundX;
			rcMainPaint.bottom += nBackgroundY;

			// redraw background bitmap; a paint limited to the glass needs none: the
			// glass's opaque picture covers the limit
			PAINT_LOGD("PAINT OnPaint() BitBlt()");
			if (!paintLimit)
				BitBlt(hPaintDC, Paint.rcPaint.left, Paint.rcPaint.top,
					   Paint.rcPaint.right-Paint.rcPaint.left, Paint.rcPaint.bottom-Paint.rcPaint.top,
					   hMainDC, rcMainPaint.left, rcMainPaint.top, SRCCOPY);

			// redraw display area: the screen of the video device on the Large Screen, else the dots
			terminal = AndroidTerminalPaint(hPaintDC, nBackgroundX, nBackgroundY);
			// a limited paint whose glass did not stay inside the limit (made or moved
			// meanwhile, or a change outside it is pending) is done again in full
			if (!paintLimit || (terminal && AndroidTerminalGlassIn(&Paint.rcPaint))) break;
			paintLimit = NULL;
			Paint.rcPaint.left = Paint.rcPaint.top = 0;
			Paint.rcPaint.right = (LONG) nBackgroundW;
			Paint.rcPaint.bottom = (LONG) nBackgroundH;
		}
		{
			if (!terminal)
				BitBlt(hPaintDC, nLcdX - nBackgroundX, nLcdY - nBackgroundY, nxSize, nySize,
					   hLcdDC, 0, 0, SRCCOPY);

            adaptive = AndroidPaintFaceAnnunciators(hPaintDC);
            GdiFlush();
		}
		if (!adaptive) UpdateAnnunciators(0xFFFFFFFF);
		RefreshButtons(&rcMainPaint);
		GdiFlush();							// the whole repaint is one picture
		LeaveCriticalSection(&csGDILock);
	}
	EndPaint(hWindow, &Paint);
	return 0;
}

/* Adjacent-gap geometry from Nonpareil native/app.c, f07846998 (GPL-2.0+).
   The outer thirds of a gap belong to the facing keys. The middle third
   stays inert, and intersecting gutters choose the closest edge. */
static BOOL expandKeyTargets = TRUE;

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_setExpandedKeyTargets(
        JNIEnv *env, jclass type, jboolean enabled) {
    expandKeyTargets = enabled;
}

typedef struct {
    const ScaleRect *before, *after;
    int end, start;
} KeyGap;

static void FindGap(KeyGap *gap, const ScaleRect *key, int at, int start, int end) {
    if (at >= end && (!gap->before || end > gap->end)) {
        gap->before = key;
        gap->end = end;
    }
    if (at < start && (!gap->after || start < gap->start)) {
        gap->after = key;
        gap->start = start;
    }
}

static const ScaleRect *GutterKey(KeyGap gap, int at, int *distance) {
    if (!gap.before || !gap.after) return NULL;
    int width = gap.start - gap.end;
    int fromBefore = 2 * (at - gap.end) + 1;
    int fromAfter = 2 * (gap.start - at) - 1;
    if (3 * fromBefore <= 2 * width) {
        *distance = fromBefore;
        return gap.before;
    }
    if (3 * fromAfter <= 2 * width) {
        *distance = fromAfter;
        return gap.after;
    }
    return NULL;
}

static void ExpandTouch(WORD *x, WORD *y) {
    if (!expandKeyTargets || MouseIsButton(*x, *y)) return;
    ScaleButton keys[256];
    unsigned count = GetKmlButtons(keys, ARRAYSIZEOF(keys));
    int px = *x + nBackgroundX, py = *y + nBackgroundY;
    ScaleLcd lcd;
    GetScaledLcd(&lcd);
    if (px >= lcd.src.x && px < lcd.src.x + lcd.src.w && py >= lcd.src.y && py < lcd.src.y + lcd.src.h)
        return;
    KeyGap row = {0}, column = {0};
    for (unsigned i = 0; i < count; ++i) {
        const ScaleRect *key = &keys[i].pos;
        if (key->w <= 0 || key->h <= 0) continue;
        if (py >= key->y && py < key->y + key->h)
            FindGap(&row, key, px, key->x, key->x + key->w);
        if (px >= key->x && px < key->x + key->w)
            FindGap(&column, key, py, key->y, key->y + key->h);
    }
    int dx = 0, dy = 0;
    const ScaleRect *horizontal = GutterKey(row, px, &dx);
    const ScaleRect *vertical = GutterKey(column, py, &dy);
    const ScaleRect *key = horizontal ? horizontal : vertical;
    if (horizontal && vertical) {
        if (dx == dy) return;
        if (dy < dx) key = vertical;
    }
    if (!key) return;
    *x = key->x + key->w / 2 - nBackgroundX;
    *y = key->y + key->h / 2 - nBackgroundY;
}

static LRESULT OnLButtonDown(UINT nFlags, WORD x, WORD y)
{
	if (nMacroState == MACRO_PLAY) return 0; // playing macro
	if (AndroidTerminalHintHeld()) return 0;
	if (nState == SM_RUN) {
		// a key hint of the Large Screen sends the function key of its column
		if (AndroidTerminalHintDown(ScaleTerminalHintAt(x + nBackgroundX, y + nBackgroundY))) {
			performHapticFeedback();
			return 1;
		}
		ExpandTouch(&x, &y);
		MouseButtonDownAt(nFlags, x,y);
		if(MouseIsButton(x,y)) {
            performHapticFeedback();
			return 1;
		}
	}
	return 0;
}

static LRESULT OnLButtonUp(UINT nFlags, WORD x, WORD y)
{
	if (AndroidTerminalHintUp()) return 0;
	if (nMacroState == MACRO_PLAY) return 0; // playing macro
	if (nState == SM_RUN) MouseButtonUpAt(nFlags, x,y);
	return 0;
}

static LRESULT OnKeyDown(int nVirtKey, LPARAM lKeyData)
{
	if (nMacroState == MACRO_PLAY) return 0; // playing macro
	// call RunKey() only once (suppress autorepeat feature)
	if (nState == SM_RUN && (lKeyData & 0x40000000) == 0)
		RunKey((BYTE)nVirtKey, TRUE);
	return 0;
}

static LRESULT OnKeyUp(int nVirtKey, LPARAM lKeyData)
{
	if (nMacroState == MACRO_PLAY) return 0; // playing macro
	if (nState == SM_RUN) RunKey((BYTE)nVirtKey, FALSE);
	return 0;
	UNREFERENCED_PARAMETER(lKeyData);
}

void draw() {
    OnPaint(NULL);
}

BOOL buttonDown(int x, int y) {
    return OnLButtonDown(MK_LBUTTON, x, y);
}

void buttonUp(int x, int y) {
    OnLButtonUp(MK_LBUTTON, x, y);
}

// One finger on the faceplate (TouchKeys): press what is at (x, y) as buttonDown does, and say
// what was pressed: the KML button, -2 for something else, -1 for nothing. While other fingers
// hold their keys, a finger going up releases only what it pressed (releaseButton).
int touchDown(int x, int y) {
	WORD wx = (WORD) x, wy = (WORD) y;
	int button;
	BOOL bHint = AndroidTerminalHintHeld();
	if (!OnLButtonDown(MK_LBUTTON, wx, wy)) return -1;
	if (!bHint && AndroidTerminalHintHeld()) return -2;	// a Large Screen key hint
	ExpandTouch(&wx, &wy);					// the point OnLButtonDown pressed
	button = KmlButtonAt(wx, wy);
	return button >= 0 ? button : -2;
}

// What touchDown would press at (x, y), without pressing it, with the same numbers. Whether a key hint is held is
// not asked: that one may be on its way up.
int touchTarget(int x, int y) {
	WORD wx = (WORD) x, wy = (WORD) y;
	if (nState != SM_RUN || nMacroState == MACRO_PLAY) return -1;
	if (ScaleTerminalHintAt(wx + nBackgroundX, wy + nBackgroundY)) return -2;
	ExpandTouch(&wx, &wy);
	return KmlButtonAt(wx, wy);
}

void releaseButton(int button) {
	if (button == -2) { AndroidTerminalHintUp(); return; }
	if (nMacroState == MACRO_PLAY) return;	// playing macro
	if (nState == SM_RUN && button >= 0) KmlReleaseButton((UINT) button);
}

void keyDown(int virtKey) {
    OnKeyDown(virtKey, 0);
}
void keyUp(int virtKey) {
    OnKeyUp(virtKey, 0);
}
