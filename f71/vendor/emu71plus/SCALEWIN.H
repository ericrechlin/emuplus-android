//
//   scalewin.h
//
//   The resizable KML window: the Windows side of the KML script.  The
//   geometry and the pixels are in SCALE.C and SCALEPIX.C.
//
//   Free software, under the terms of the GNU General Public License as
//   published by the Free Software Foundation: version 2 of the License, or
//   (at your option) any later version.  It comes without any warranty.
//

#if !defined _SCALEWIN_H
#define _SCALEWIN_H

#include "SCALE.H"

// Settings, Style section of the Settings dialog
extern BOOL bAllowScaling;						// the window can be resized
extern BOOL bAllowScreenPixelStretching;
extern BOOL bLockOrientation;
extern BOOL bLockProportions;					// it keeps the proportions of the skin
extern BOOL bScaleScreenSmoothly;				// the LCD follows the window scale
extern BOOL bSnapToInteger;					// the scale catches at whole multiples

BOOL ScaleIsActive(void);						// a KML script is shown in the resizable window
BOOL ScaleLcdShown(void);						// FALSE: the window shows the HP-IL video device's screen, not the dots

// The screen of the HP-IL video device in a script with a Terminal command
// (FACEWIN.C). HPILVID.C keeps the screen; the frame of the face draws it
// (FACE.C) from the copy SCALEWIN.C keeps
#define WM_SCALE_VIDEO	(WM_APP + 48)		// HPILVID.C posts it: the screen changed
#if defined _WIN32 || defined EMUPLUS_PORT_ANDROID
void ScaleTerminalMenu(HMENU menu);
BOOL ScaleTerminalCommand(UINT id);
BOOL ScaleTerminalDosKeyboard(void);
int ScaleTerminalHintAt(int x, int y);
void ScaleTerminalHintPress(int hint);
HBITMAP ScaleTerminalCopyBitmap(void);		// Edit, Copy Screen: the glass as shown, or NULL
UINT ScaleTerminalText(LPSTR szText,UINT nSize);	// Edit, Copy Screen Text: the rows of the Large Screen; 0 without one
#endif

VOID ScaleVideoScreen(const Terminal *t);	// HPILVID.C: the screen as it is now
VOID ScaleVideoMessage(void);				// HPILVID.C: the window got the message, show the screen
// KML.C
BOOL ScaleKmlStart(LPCTSTR filename,INT nMul,INT nDiv);			// InitKML: keep the skin as authored; TRUE when the window is scaled
VOID ScaleKmlStop(void);						// KillKML
VOID ScaleDrawButton(UINT nId,BOOL bDown);		// instead of DrawButton()
VOID ScaleDrawAnnunciator(UINT nId,BOOL bSet,BOOL bLit,DWORD dwColor);	// instead of DrawAnnunciator()
BOOL ScaleHitKmlButton(UINT nId,UINT x,UINT y);	// instead of ClipButton()
UINT GetKmlButtons(ScaleButton *pDst,UINT nMax);	// the buttons as the script has them
UINT GetKmlAnnunciators(ScaleAnnunciator *pDst,UINT nMax);	// the annunciators

// DISPLAY.C
VOID ScaleLcdChanged(void);						// the LCD bitmap has been composed
VOID ScaleLcdChangedRect(const RECT *lprc);		// or the part of it in lprc, a rectangle in the pixels of the skin
VOID ScaleResizeWindow(void);					// instead of sizing the window to the skin
VOID ScaleUpdateWindowStyle(void);				// a sizing frame while the window is scaled, but not around the borderless window
VOID GetScaledLcd(ScaleLcd *pLcd);				// the kind of LCD, its rectangle and its colours
VOID GetScaledDots(LPBYTE pbyDots,LPBYTE pbyAnn);	// the dots that are on
BOOL GetScaledArt(HDC hDC);					// 7-segment: the composed LCD bitmap

// the window procedure: EMU42.C, EMU28.C, EMU71.C or EMU48.C
VOID ScalePaintRect(const RECT *lprc);			// WM_PAINT
HRGN ScaleCreateRegion(void);					// the window region at the current scale, made of the skin at 1x
INT ScaleHitTest(INT x,INT y);				// the resize grip inside the visible borderless window

#define SCALE_HIT_NONE 0						// the emulator's own: the skin, or a move
#define SCALE_HIT_GRIP  1						// the resize zone
BOOL ScaleGripDown(INT x,INT y);				// WM_LBUTTONDOWN: TRUE, the drag began, and the emulator captures the mouse
BOOL ScaleGripDrag(void);						// the drag goes on
VOID ScaleGripMove(void);						// WM_MOUSEMOVE while it does
VOID ScaleGripUp(void);							// WM_LBUTTONUP, or the capture lost
BOOL ScaleZonePress(INT x,INT y);				// TRUE over a key in the grip: capture and wait for a click or drag
BOOL ScaleZoneDrag(INT x,INT y);				// TRUE once a press over a key starts a drag
BOOL ScaleZoneClick(LPPOINT pp);				// TRUE for a grip click that still belongs to the key at *pp
HCURSOR ScaleZoneCursor(INT x,INT y,HCURSOR hCursor);	// sizing cursor over the grip or during its drag
BOOL ScaleSettingsChanged(void);				// FALSE when the paused document needs a replacement skin
VOID ScaleOnEnterSizeMove(void);
VOID ScaleOnExitSizeMove(void);
BOOL ScaleOnSizing(UINT uEdge,LPRECT lprcRect);
RECT ScaleClientFace(void);
VOID ScaleClientSize(int width,int height,BOOL maximized);
BOOL ScaleRefreshMaximized(void);
VOID ScaleOnSize(int nWidth,int nHeight);
UINT ScaleWindowDpi(HWND window);
VOID AdjustScaleWindowRect(LPRECT rect, DWORD style, BOOL menu);
BOOL ScaleDpiSize(UINT dpi, SIZE *size);
BOOL ScaleOnDpiChanged(UINT dpi, const RECT *suggested);
VOID ScaleOnGetMinMaxInfo(LPMINMAXINFO lpmmi);

// Zoom levels.  The preferred zoom levels of the script are in SCALE.C; the
// window keeps the zoom the user last showed a script at, and a script opens
// at a level whose window fits into the work area when its own does not
INT ScaleZoomLevels(void);						// how many there are
ScaleRatio ScaleZoomRatio(INT i);				// the ratio of level i, from the smallest
VOID ScaleZoomName(INT i,LPTSTR szName);		// its name for a menu, at most 15 characters: 1/4x, 1x, 2x
INT ScaleZoomAt(void);							// the level the window is at; -1 at none of them
BOOL ScaleCanRotate(void);
BOOL ScaleRotateCalculator(void);
VOID ScaleSkinSettingsKey(LPCTSTR filename,LPTSTR key);
VOID ScaleZoomDefault(void);
VOID ScaleZoomPercent(void);
VOID ScaleZoomTo(INT i);						// a level
INT ScaleZoomNext(INT nDirection);				// Zoom In (1) or Zoom Out (-1): the next level, -1 when there is none
VOID ScaleZoomBy(INT nDirection);				// Zoom In or Zoom Out to it, when there is one
VOID ScaleUpdateZoomMenu(HMENU hMenu);			// WM_INITMENU: the Zoom submenu of the View menu

#define SCALE_ZOOM_MENU_MAX (65536 - ID_VIEW_ZOOM_LEVEL)	// command IDs available in WM_COMMAND

#endif
