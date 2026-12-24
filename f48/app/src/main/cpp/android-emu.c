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

#include "core/pch.h"
#include "core/resource.h"
#include "emu.h"
#include "core/io.h"
#include "core/kml.h"
#include "core/scalewin.h"
#include "core/debugger.h"
#include "win32-layer.h"
#include "lcd-hold38.h"

LPTSTR szAppName = _T("Emu48");				// application name for DDE server
LPTSTR szTopic   = _T("Stack");				// topic for DDE server
LPTSTR szTitle   = NULL;

CRITICAL_SECTION csGDILock;					// critical section for hWindowDC
CRITICAL_SECTION csLcdLock;					// critical section for display update
CRITICAL_SECTION csKeyLock;					// critical section for key scan
CRITICAL_SECTION csIOLock;					// critical section for I/O access
CRITICAL_SECTION csT1Lock;					// critical section for timer1 access
CRITICAL_SECTION csT2Lock;					// critical section for timer2 access
CRITICAL_SECTION csTxdLock;					// critical section for transmit byte
CRITICAL_SECTION csRecvLock;				// critical section for receive byte
CRITICAL_SECTION csSlowLock;				// critical section for speed slow down
CRITICAL_SECTION csDbgLock;					// critical section for	debugger purpose
INT              nArgc;						// no. of command line arguments
LPCTSTR          *ppArgv;					// command line arguments
LARGE_INTEGER    lFreq;						// high performance counter frequency
LARGE_INTEGER    lAppStart;					// high performance counter value at Appl. start
DWORD            idDdeInst;					// DDE server id
UINT             uCF_HpObj;					// DDE clipboard format
HANDLE           hThread;
HANDLE           hEventShutdn;				// event handle to stop cpu thread

HINSTANCE        hApp = NULL;
HWND             hWnd = NULL;
HWND             hDlgDebug = NULL;			// handle for debugger dialog
HWND             hDlgFind = NULL;			// handle for debugger find dialog
HWND             hDlgProfile = NULL;		// handle for debugger profile dialog
HWND             hDlgRplObjView = NULL;		// handle for debugger rpl object viewer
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
BOOL             bLoadObjectWarning = TRUE;
BOOL             bShowTitle = TRUE;			// show main window title bar
BOOL             bShowMenu = TRUE;			// show main window menu bar
BOOL             bAlwaysOnTop = FALSE;		// emulator window always on top
BOOL             bActFollowsMouse = FALSE;	// emulator window activation follows mouse
BOOL             bClientWinMove = FALSE;	// emulator window can be moved over client area
BOOL             bSingleInstance = FALSE;	// multiple emulator instances allowed


//################
//#
//#    HP 38G: a display that is blank for a moment only (lcd-hold38.h)
//#
//################

static LcdHold38 lcdHold38;					// guarded by csGDILock, as is the next one
static BOOL lcdHold38Armed = FALSE;
static __thread BOOL lcdHold38Timer = FALSE;

// Called with csGDILock held, when something may have been painted.
int AndroidPictureHold(void)
{
	static BYTE dots[131 * 131];
	BOOL blank;

	if (!bDocumentAvail || (Chipset.type != '6' && Chipset.type != 'A') || hLcdDC == NULL)
	{
		lcdHold38.shown = lcdHold38.held = 0;
		return 0;
	}
	if (lcdHold38Timer)						// painted nothing, and the bitmap may be about to go: the held one it is
	{
		if (!lcdHold38.held) return 0;
		blank = TRUE;
	}
	else
	{
		UINT n = 131 * SCREENHEIGHT;
		GetScaledDots(dots,NULL);
		blank = dots[0] == 0 && memcmp(dots,dots + 1,n - 1) == 0;
	}
	return LcdHold38Wait(&lcdHold38,blank,nState != SM_RUN || Chipset.Shutdn,timeGetTime(),(DWORD) (Chipset.cycles & 0xFFFFFFFF));
}

static VOID CALLBACK LcdHold38Due(UINT uEventId, UINT uMsg, DWORD dwUser, DWORD dw1, DWORD dw2)
{
	lcdHold38Timer = TRUE;
	EnterCriticalSection(&csGDILock);
	lcdHold38Armed = FALSE;
	LeaveCriticalSection(&csGDILock);		// asks AndroidPictureHold() again
	lcdHold38Timer = FALSE;
}

// Called without the lock.
void AndroidPictureHeld(void)
{
	BOOL arm;
	pthread_mutex_lock(&csGDILock);			// not a repaint
	arm = !lcdHold38Armed;
	lcdHold38Armed = TRUE;
	pthread_mutex_unlock(&csGDILock);
	if (arm) timeSetEvent(LCD_HOLD38_POLL,0,(LPTIMECALLBACK) &LcdHold38Due,0,TIME_ONESHOT);
}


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
		RECT rcMainPaint = Paint.rcPaint;
		rcMainPaint.left   += nBackgroundX;	// coordinates in source bitmap
		rcMainPaint.top    += nBackgroundY;
		rcMainPaint.right  += nBackgroundX;
		rcMainPaint.bottom += nBackgroundY;

		EnterCriticalSection(&csGDILock);	// solving NT GDI problems
		{
			UINT nLines = MAINSCREENHEIGHT;

			// redraw background bitmap
			PAINT_LOGD("PAINT OnPaint() BitBlt()");
			BitBlt(hPaintDC, Paint.rcPaint.left, Paint.rcPaint.top,
				   Paint.rcPaint.right-Paint.rcPaint.left, Paint.rcPaint.bottom-Paint.rcPaint.top,
				   hMainDC, rcMainPaint.left, rcMainPaint.top, SRCCOPY);

			// CdB for HP: add apples display stuff
			SetWindowOrgEx(hPaintDC, nBackgroundX, nBackgroundY, NULL);

			// redraw header display area
			StretchBlt(hPaintDC, nLcdX, nLcdY,
					   131*nLcdZoom*nGdiXZoom, Chipset.d0size*nLcdZoom*nGdiYZoom,
					   hLcdDC, Chipset.d0offset, 0,
					   131, Chipset.d0size, SRCCOPY);
			// redraw main display area
			StretchBlt(hPaintDC, nLcdX, nLcdY+Chipset.d0size*nLcdZoom*nGdiYZoom,
					   131*nLcdZoom*nGdiXZoom, nLines*nLcdZoom*nGdiYZoom,
					   hLcdDC, Chipset.boffset, Chipset.d0size,
					   131, nLines, SRCCOPY);
			// redraw menu display area
			StretchBlt(hPaintDC, nLcdX, nLcdY+(nLines+Chipset.d0size)*nLcdZoom*nGdiYZoom,
					   131*nLcdZoom*nGdiXZoom, MENUHEIGHT*nLcdZoom*nGdiYZoom,
					   hLcdDC, 0, (nLines+Chipset.d0size),
					   131, MENUHEIGHT, SRCCOPY);
			adaptive = AndroidPaintFaceAnnunciators(hPaintDC);
            GdiFlush();
		}
		if (!adaptive) UpdateAnnunciators(0x3F);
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
	if (nState == SM_RUN) {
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
    BOOL hit;
    KeyboardUserBegin();
    hit = OnLButtonDown(MK_LBUTTON, x, y);
    KeyboardUserEnd();
    return hit;
}

void buttonUp(int x, int y) {
    KeyboardUserBegin();
    OnLButtonUp(MK_LBUTTON, x, y);
    KeyboardUserEnd();
}

// One finger on the faceplate (TouchKeys): press what is at (x, y) as buttonDown does, and say
// what was pressed: the KML button, -2 for something else, -1 for nothing. While other fingers
// hold their keys, a finger going up releases only what it pressed (releaseButton).
int touchDown(int x, int y) {
	WORD wx = (WORD) x, wy = (WORD) y;
	int button;
	BOOL hit;
	KeyboardUserBegin();
	hit = OnLButtonDown(MK_LBUTTON, wx, wy);
	KeyboardUserEnd();
	if (!hit) return -1;
	ExpandTouch(&wx, &wy);					// the point OnLButtonDown pressed
	button = KmlButtonAt(wx, wy);
	return button >= 0 ? button : -2;
}

void releaseButton(int button) {
	if (button < 0) return;
	if (nMacroState == MACRO_PLAY) return;	// playing macro
	KeyboardUserBegin();
	if (nState == SM_RUN && button >= 0) KmlReleaseButton((UINT) button);
	KeyboardUserEnd();
}

void keyDown(int virtKey) {
    KeyboardUserBegin();
    OnKeyDown(virtKey, 0);
    KeyboardUserEnd();
}
void keyUp(int virtKey) {
    KeyboardUserBegin();
    OnKeyUp(virtKey, 0);
    KeyboardUserEnd();
}
