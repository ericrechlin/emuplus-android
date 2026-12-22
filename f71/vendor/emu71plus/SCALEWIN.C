//
//   scalewin.c
//
//   The resizable KML window.  With "Allow Scaling" on, a KML script is used
//   as it was authored: its Scale command does not resample the skin bitmap
//   or rewrite the coordinates.  Instead the window has a scale of its own,
//   the Scale command's at first.  The frame, that is the skin with the LCD,
//   the annunciators that are on and the buttons that are pressed, is
//   composed into a back buffer by SCALE.C and SCALEPIX.C, a rectangle of it
//   at a time, and copied to the window.
//
//   Free software, under the terms of the GNU General Public License as
//   published by the Free Software Foundation: version 2 of the License, or
//   (at your option) any later version.  It comes without any warranty.
//

#include "pch.h"
#include "resource.h"
#include "scaleemu.h"
#include "kml.h"
#include "SCALE.H"
#include "FACEWIN.H"
#include "scalewin.h"
#include "ANNUNC.H"
#include "FACE.H"
#ifdef _WIN32
#include "HPILVID.H"
#include "face/face_raster.h"
#endif

#define BITMAP_ZOOM_MENU_MAX 64
#define MAXBUTTONS 256							// buttons of a KML script, as KML.C
#define MAXANNUNCIATORS 60						// annunciators of a KML script, as KML.C
#define MAXDOTS SCALE_MAXDOTS					// the largest dot matrix of the emulator, scaleemu.h

BOOL bAllowScaling = TRUE;
BOOL bAllowScreenPixelStretching = FALSE;
BOOL bLockOrientation = FALSE;
BOOL bLockProportions = TRUE;
BOOL bScaleScreenSmoothly = TRUE;
BOOL bSnapToInteger = TRUE;

static BOOL bActive = FALSE;					// a KML script is shown in the resizable window
static BOOL bFixedDpi;						// fixed face rendered at monitor DPI
static BOOL bProgramResize = FALSE;			// the program itself is sizing the window
static BOOL bDragRegion = FALSE;				// the window region was taken away for a drag
static BOOL bDragLock = TRUE;					// the proportion setting during a drag
static BOOL bAnyOpaque = FALSE;				// an annunciator of the script is not transparent

static ScaleFrame sFrame;
static ScaleSurface sSkin, sSprites, sWindow, sLcd;
static ScaleAnnunciator sAnnunciator[MAXANNUNCIATORS];
static ScaleRect sAnnPos[MAXANNUNCIATORS];		// the annunciators as the script has them
static INT sAnnMode[MAXANNUNCIATORS];			// their mode, as the script has it
static ScaleButton sButton[MAXBUTTONS];
static unsigned char pbyDot[MAXDOTS];
static unsigned char pbyAnnOn[MAXANNUNCIATORS];
static unsigned char *pbyAnnMask[MAXANNUNCIATORS];		// the transparent ones: which pixels of their sprite take the ink
static unsigned char *pbyKeep = NULL;			// the skin at 1x: a byte per pixel of its bitmap, 1 where the window region keeps it
#ifdef _WIN32
static const struct {
	int cols, rows;
	LPCTSTR label;
} terminalSizes[] = {
	{40,25,_T("40 x 25")}, {80,25,_T("80 x 25")}, {80,43,_T("80 x 43")},
	{80,50,_T("80 x 50")}, {80,60,_T("80 x 60")}
};
// Menu order is independent of the values saved in the settings.
static const struct {
	int font;
	LPCTSTR label, asset;
} terminalFonts[] = {
	{TERMINAL_SPLEEN,_T("Spleen"),NULL},
	{TERMINAL_TERMINUS,_T("Emu71 Terminal 8x16 (from Terminus Font)"),NULL},
	{TERMINAL_INCONSOLATA,_T("Inconsolata"),_T("Inconsolata-Regular.ttf")},
	{TERMINAL_JETBRAINS_MONO,_T("JetBrains Mono"),_T("JetBrainsMono-Terminal.ttf")},
	{TERMINAL_CASCADIA_CODE,_T("Emu71 Terminal Code (from Cascadia Code)"),_T("Emu71TerminalCode-Regular.ttf")},
	{TERMINAL_CUSTOM,_T("Choose TTF/OTF file..."),NULL}
};
static const TCHAR terminalSection[] = _T("Large Screen");
static int terminalKeyboard, terminalOrder, terminalCols, terminalRows;
static BOOL terminalDos, terminalHints, terminalInternal;
static BYTE *terminalFontData;
static UINT_PTR terminalBlinkTimer;
static void CALLBACK TerminalBlink(HWND window, UINT message, UINT_PTR timer, DWORD tick);
#endif
static Terminal sVideo;						// the screen of the HP-IL video device, as the window last took it from HPILVID.C

static HDC hBufDC = NULL;						// the back buffer, a DIB section
static HBITMAP hBufBitmap = NULL, hBufOldBitmap = NULL;
static int nBufWidth = 0, nBufHeight = 0;

static HDC hArtDC = NULL;						// a copy of the composed LCD bitmap (Bert)
static HBITMAP hArtBitmap = NULL, hArtOldBitmap = NULL;

static ScaleRatio sScaleX, sScaleY;			// client pixels per source pixel
// Navigation follows the chosen zoom or the last user drag. WM_SIZE also
// reports menu wrapping, frame changes and OS constraints to the renderer.
static ScaleRatio sZoomX, sZoomY;
// A rotation may temporarily fit a tall face at a smaller level.
static ScaleRatio rotationZoom;
static BOOL bZoomLevel = FALSE, bUserSizing = FALSE;
static RECT dragStartWindow;
static POINT dragStartPointer;
static BOOL trackOrientationDrag, pointerMoved;
static ScaleSizeState sSize;					// the drag that is going on

#define ZONE 32                         // maximum side of the resize grip in client pixels
static BOOL bGripDrag = FALSE;
static POINT ptGrip;                    // where the drag began, on the screen
static RECT rcGrip;                     // and the window then
static RECT rcGripZone;                 // grip in the last scaled window region
static HCURSOR hCursorSize = NULL;				// the sizing cursor over the zone
static POINT ptZone = { 0, 0 };				// where the left button went down over a key of the script, in the resize zone
static BOOL bZonePress = FALSE;				// and is still down: a drag may begin from there, else the key gets the click

//################
//#
//#    Helpers
//#
//################

static ScaleRect Rect(INT x,INT y,INT w,INT h)
{
	ScaleRect r;

	r.x = x;
	r.y = y;
	r.w = w;
	r.h = h;
	return r;
}

static ScaleRect ToScaleRect(const RECT *lprc)
{
	return Rect(lprc->left,lprc->top,lprc->right - lprc->left,lprc->bottom - lprc->top);
}

static INT MinInt(INT a,INT b)
{
	return a < b ? a : b;
}

static INT MaxInt(INT a,INT b)
{
	return a > b ? a : b;
}

// A 32 bit DIB section of w x h pixels, bottom up
static BOOL CreateDib(HDC hRefDC,INT w,INT h,HDC *phDC,HBITMAP *phBitmap,HBITMAP *phOld,VOID **ppvBits)
{
	BITMAPINFO bmi;
	BOOL bOk;

	ZeroMemory(&bmi,sizeof(bmi));
	bmi.bmiHeader.biSize = sizeof(bmi.bmiHeader);
	bmi.bmiHeader.biWidth = w;
	bmi.bmiHeader.biHeight = h;
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 32;
	bmi.bmiHeader.biCompression = BI_RGB;

	*phDC = NULL;
	*phBitmap = *phOld = NULL;
	*ppvBits = NULL;
	*phDC = CreateCompatibleDC(hRefDC);
	if (*phDC == NULL) return FALSE;
	*phBitmap = CreateDIBSection(hRefDC,&bmi,DIB_RGB_COLORS,ppvBits,NULL,0);
	bOk = *phDC != NULL && *phBitmap != NULL && *ppvBits != NULL;
	if (bOk) *phOld = (HBITMAP) SelectObject(*phDC,*phBitmap);
	return bOk;
}

static VOID DeleteDib(HDC *phDC,HBITMAP *phBitmap,HBITMAP *phOld)
{
	if (*phDC != NULL)
	{
		if (*phOld != NULL) VERIFY(SelectObject(*phDC,*phOld));
		if (*phBitmap != NULL) VERIFY(DeleteObject(*phBitmap));
		DeleteDC(*phDC);
	}
	*phDC = NULL;
	*phBitmap = *phOld = NULL;
	return;
}

// A top down copy of the bitmap that is selected in hDC
static BOOL CaptureBitmap(HDC hDC,ScaleSurface *pSurface)
{
	HDC hDibDC;
	HBITMAP hDib, hOld;
	LPBYTE pbyBits;
	LPDWORD pdwLine;
	BITMAP Bitmap;
	INT y;
	BOOL bOk;

	if (GetObject(GetCurrentObject(hDC,OBJ_BITMAP),sizeof(Bitmap),&Bitmap) == 0) return FALSE;
	if (Bitmap.bmWidth <= 0 || Bitmap.bmHeight <= 0) return FALSE;

	bOk = CreateDib(hDC,Bitmap.bmWidth,Bitmap.bmHeight,&hDibDC,&hDib,&hOld,(VOID **) &pbyBits);
	if (bOk)
	{
		pSurface->pix = (ScalePixel *) malloc((size_t) Bitmap.bmWidth * Bitmap.bmHeight * sizeof(ScalePixel));
		bOk = pSurface->pix != NULL;
	}
	if (bOk)
	{
		BitBlt(hDibDC,0,0,Bitmap.bmWidth,Bitmap.bmHeight,hDC,0,0,SRCCOPY);
		GdiFlush();
		for (y = 0; y < Bitmap.bmHeight; ++y)		// the last line of a bottom up DIB is the top one
		{
			pdwLine = (LPDWORD) (pbyBits + (size_t) (Bitmap.bmHeight - 1 - y) * Bitmap.bmWidth * sizeof(ScalePixel));
			CopyMemory(pSurface->pix + (size_t) y * Bitmap.bmWidth,pdwLine,(size_t) Bitmap.bmWidth * sizeof(ScalePixel));
		}
		pSurface->w = Bitmap.bmWidth;
		pSurface->h = Bitmap.bmHeight;
		pSurface->pitch = Bitmap.bmWidth;
	}
	if (hDibDC != NULL) DeleteDib(&hDibDC,&hDib,&hOld);
	if (!bOk)
	{
		free(pSurface->pix);
		pSurface->pix = NULL;
	}
	return bOk;
}

static VOID DeleteBackBuffer(void)
{
	DeleteDib(&hBufDC,&hBufBitmap,&hBufOldBitmap);
	nBufWidth = nBufHeight = 0;
	ZeroMemory(&sWindow,sizeof(sWindow));
	sFrame.out = NULL;
	return;
}

// The back buffer for a client area of w x h pixels
static BOOL SetBackBuffer(INT w,INT h)
{
	VOID *pvBits;

	if (hBufDC != NULL)
	{
		if (w == nBufWidth && h == nBufHeight) return TRUE;
		DeleteBackBuffer();
	}
	if (!CreateDib(hWindowDC,w,h,&hBufDC,&hBufBitmap,&hBufOldBitmap,&pvBits)) goto fail;

	sWindow.w = w;
	sWindow.h = h;
	sWindow.pitch = -w;							// bottom up DIB, pix is the top left pixel
	sWindow.pix = (ScalePixel *) pvBits + (ptrdiff_t) (h - 1) * w;
	nBufWidth = w;
	nBufHeight = h;
	sFrame.out = &sWindow;
	return TRUE;

fail:
	DeleteDib(&hBufDC,&hBufBitmap,&hBufOldBitmap);
	return FALSE;
}

// The buttons as KML.C holds them, with the LCD softkeys marked.  The frame
// refers to their table from here: ScalePaint() and ScaleHitButton() read it
// through the frame, so it is set before the frame counts a button
static VOID ImportButtons(void)
{
	INT i;

	sFrame.btn = sButton;
	sFrame.nBtn = GetKmlButtons(sButton,ARRAYSIZEOF(sButton));
	for (i = 0; i < sFrame.nBtn; ++i)
	{
		sButton[i].onLcd = sFrame.lcd.kind == SCALE_LCD_DOTS &&
						   ScaleMostlyOnLcd(sButton[i].pos,sFrame.lcd.src);
	}
	if (sFrame.face != NULL) FaceImportButtons(sButton,sFrame.nBtn,&sFrame);	// a .face skin: the keys where the face has them
	return;
}

// The source pixels per dot of the LCD, 1 x 1 without a dot matrix
static VOID LcdZoom(INT *pnX,INT *pnY)
{
	BOOL bDots = sFrame.lcd.kind == SCALE_LCD_DOTS;

	*pnX = bDots ? sFrame.lcd.zoomX : 1;
	*pnY = bDots ? sFrame.lcd.zoomY : 1;
	return;
}

// A segmented display has one sub-1x menu choice. Drag snapping still
// uses the actual LCD geometry from LcdZoom().
static VOID PreferredZoom(INT *pnX,INT *pnY)
{
	LcdZoom(pnX,pnY);
	if (sFrame.lcd.kind == SCALE_LCD_ART) *pnX = *pnY = 2;
}

static INT GripSize(INT width,INT height)
{
	return MinInt(ZONE,MaxInt(MinInt(width,height) / 2,1));
}

// A face key's artwork can travel beyond its fixed hit box.
static ScaleRect ButtonArtworkBounds(UINT nId)
{
	const FaceFrame *face = sFrame.face;

	if (face != NULL && nId < (UINT) face->nBtn && !ScaleIsEmpty(face->btn[nId].cover))
		return face->btn[nId].cover;
	return ScaleArtworkBounds(&sFrame,sButton[nId].pos,sButton[nId].onLcd);
}

// The frame for the current scale and the current display settings
static VOID Relayout(void)
{
	INT i;
	BOOL bInLcd;

	sFrame.stretchPixels = bAllowScreenPixelStretching;
	sFrame.map.rx = sScaleX;
	sFrame.map.ry = sScaleY;
	sFrame.map.srcX = nBackgroundX;
	sFrame.map.srcY = nBackgroundY;
	sFrame.map.clientX = sFrame.map.clientY = 0;
	if (sFrame.face != NULL)					// a .face skin: its elements are in client pixels under a map of 1:1,
	{										// and its picture is as large as the window
		sFrame.map.rx = sFrame.map.ry = ScaleRatioMake(1,1);
		sFrame.map.srcX = sFrame.map.srcY = 0;
		sFrame.bgRect = Rect(0,0,nBufWidth,nBufHeight);
	}

	GetScaledLcd(&sFrame.lcd);					// DISPLAY.C: the kind, the rectangle and the colours
	sFrame.lcd.dots = pbyDot;
	sFrame.lcd.art = sFrame.lcd.kind == SCALE_LCD_ART ? &sLcd : NULL;
	bInLcd = sFrame.lcd.annInLcd != 0;			// the annunciators of the script lie inside the LCD of the script

	for (i = 0; i < sFrame.nAnn; ++i)
	{
		sAnnunciator[i].pos = Rect(sAnnPos[i].x + (bInLcd ? (INT) nLcdX : 0),
								   sAnnPos[i].y + (bInLcd ? (INT) nLcdY : 0),sAnnPos[i].w,sAnnPos[i].h);
		// Sacajawea and Bert: with one annunciator that is not transparent the script draws the transparent ones from the original artwork too, as the fixed window does
		sAnnunciator[i].mode = bInLcd && bAnyOpaque && sAnnMode[i] == SCALE_MODE_TRANSPARENT ? SCALE_MODE_OPAQUE : sAnnMode[i];
	}
	if (sFrame.face != NULL)					// a .face skin: resolved and rasterised at this size first, then
	{										// its annunciators and its keys in client pixels
		FaceFrameLayout(&sFrame,bScaleScreenSmoothly);
		FaceImportAnnunciators(sAnnunciator,sFrame.nAnn,&sFrame);
	}
	ImportButtons();
	if (sFrame.face == NULL) ScaleLayoutFrame(&sFrame,bScaleScreenSmoothly);
	return;
}

// Bring a client rectangle of the window up to date; csGDILock is held
static VOID UpdateWindowRect(const RECT *lprc)
{
	RECT rc;
	ScaleRect r;

	rc = *lprc;
	if (rc.left < 0) rc.left = 0;				// the back buffer is all there is
	if (rc.top < 0) rc.top = 0;
	if (rc.right > nBufWidth) rc.right = nBufWidth;
	if (rc.bottom > nBufHeight) rc.bottom = nBufHeight;
	if (rc.right <= rc.left || rc.bottom <= rc.top) return;

	ImportButtons();							// the buttons that are pressed
	r = ToScaleRect(&rc);
	if (sFrame.face != NULL) FaceFramePaint(&sFrame,&r);	// a .face skin
	else ScalePaint(&sFrame,&r);
	BitBlt(hWindowDC,rc.left,rc.top,r.w,r.h,hBufDC,rc.left,rc.top,SRCCOPY);
	GdiFlush();
	return;
}

// Bring a client rectangle of the window up to date and copy it to the window
static VOID PresentRect(const RECT *lprc)
{
	EnterCriticalSection(&csGDILock);
	if (bActive && hBufDC != NULL)
	{
		UpdateWindowRect(lprc);
	}
	LeaveCriticalSection(&csGDILock);
	return;
}

//################
//#
//#    The transparent skin
//#
//################

// The transparency of the skin at 1x, as the fixed window takes it: a byte
// per pixel of its bitmap, 1 where the window region keeps it.  The region
// of the resizable window is made of it at every scale, and never of the
// scaled image, whose interpolated colours can match the transparent one
// inside the calculator and open holes in it.  Without a Color command, or
// when the emulator cannot make a region of the skin, every pixel is kept
static VOID ImportTransparency(void)
{
	HRGN hRgn;
	LPRGNDATA pRgnData;
	LPRECT pRect;
	DWORD dwSize, i;
	INT x, y;

	free(pbyKeep);
	pbyKeep = NULL;
	if (dwTColor == (COLORREF) -1 || sFrame.term) return;

	hRgn = CreateRgnFromBitmap((HBITMAP) GetCurrentObject(hMainDC,OBJ_BITMAP),dwTColor,dwTColorTol);
	if (hRgn == NULL) return;
	dwSize = GetRegionData(hRgn,0,NULL);
	pRgnData = (LPRGNDATA) malloc(dwSize);
	if (pRgnData != NULL && GetRegionData(hRgn,dwSize,pRgnData) == dwSize)
	{
		pbyKeep = (unsigned char *) calloc((size_t) sSkin.w * sSkin.h,1);
		if (pbyKeep != NULL)
		{
			pRect = (LPRECT) pRgnData->Buffer;
			for (i = 0; i < pRgnData->rdh.nCount; ++i)
			{
				for (y = MaxInt(0,pRect[i].top); y < MinInt(sSkin.h,pRect[i].bottom); ++y)
				{
					x = MaxInt(0,pRect[i].left);
					memset(pbyKeep + (ptrdiff_t) y * sSkin.w + x,1,(size_t) (MinInt(sSkin.w,pRect[i].right) - x));
				}
			}
		}
	}
	free(pRgnData);
	VERIFY(DeleteObject(hRgn));
	return;
}

//################
//#
//#    The KML script
//#
//################

BOOL ScaleIsActive(void)
{
	return bActive;
}

// FALSE: the window has the screen of the HP-IL video device (a script with a
// Terminal command) in place of the dots of the LCD, which are not drawn
BOOL ScaleLcdShown(void)
{
	return !bActive || sFrame.term == NULL;
}

// TRUE: every pixel of the surface is black or white, as is the strip that
// the display code makes of the annunciators of the Sacajawea and Bert models
static BOOL IsBlackWhite(const ScaleSurface *s)
{
	const ScalePixel *p = s->pix;
	INT y, x;

	for (y = 0; y < s->h; ++y)
	{
		for (x = 0; x < s->w; ++x, ++p)
		{
			if (*p != 0 && *p != 0xFFFFFF) return FALSE;
		}
	}
	return TRUE;
}

// The masks of the transparent annunciators, as the fixed window draws them
// (ANNUNC.C): the black pixels of a strip that is black and white, else the
// monochrome bitmap GDI makes of the Down artwork with the colour of its
// upper left pixel as the background.  Without a mask the painter takes the
// pixels that differ from the upper left one
static VOID ImportAnnunciatorMasks(void)
{
	BOOL bStrip = sFrame.lcd.annInLcd && sSprites.pix != NULL && IsBlackWhite(&sSprites);
	HDC hDC = hAnnunDC != NULL ? hAnnunDC : hMainDC;
	INT i, x, y;

	if (sFrame.face != NULL) return;			// a .face skin draws the text of its annunciators itself (FACE.C)

	for (i = 0; i < MAXANNUNCIATORS; ++i)
	{
		free(pbyAnnMask[i]);
		pbyAnnMask[i] = NULL;
		sAnnunciator[i].mask = NULL;
	}

	for (i = 0; i < sFrame.nAnn; ++i)
	{
		INT w = sAnnunciator[i].down.w, h = sAnnunciator[i].down.h;

		if (sAnnMode[i] != SCALE_MODE_TRANSPARENT || w <= 0 || h <= 0) continue;
		pbyAnnMask[i] = malloc((size_t) w * h);
		if (pbyAnnMask[i] == NULL) continue;

		if (bStrip)
		{
			// black takes the ink, as the display code masks with the strip
			for (y = 0; y < h; ++y)
			{
				const ScalePixel *p = sSprites.pix + (ptrdiff_t) (sAnnunciator[i].down.y + y) * sSprites.pitch
									+ sAnnunciator[i].down.x;

				for (x = 0; x < w; ++x, ++p) pbyAnnMask[i][y * w + x] = *p == 0;
			}
		}
		else if (!AnnunMask(hDC,sAnnunciator[i].down.x,sAnnunciator[i].down.y,w,h,pbyAnnMask[i]))
		{
			free(pbyAnnMask[i]);
			pbyAnnMask[i] = NULL;
			continue;
		}
		sAnnunciator[i].mask = pbyAnnMask[i];
	}
	return;
}

// The numbers of the settings, without the C library of the emulator's characters
static INT PutNumber(LPTSTR sz,INT n)			// n in decimal, then a zero; the number of characters
{
	TCHAR ac[12];
	INT k = 0;
	LPTSTR p = sz;

	do
	{
		ac[k++] = (TCHAR) (_T('0') + n % 10);
		n /= 10;
	}
	while (n > 0);
	while (k > 0) *p++ = ac[--k];
	*p = 0;
	return (INT) (p - sz);
}

static INT GetNumber(LPCTSTR *pp)				// the decimal number at *pp, and past it; -1 without one
{
	INT n = 0;
	BOOL bAny = FALSE;

	while (**pp >= _T('0') && **pp <= _T('9'))
	{
		n = n * 10 + (**pp - _T('0'));
		++*pp;
		bAny = TRUE;
	}
	return bAny ? n : -1;
}

// The name under which the zoom of the current script is kept in the settings:
// Zoom_ and a hash of the name of its file, as that name is too long for an entry
VOID ScaleSkinSettingsKey(LPCTSTR filename,LPTSTR szKey)
{
	LPCTSTR p = filename;
	DWORD dw = 2166136261u;					// FNV-1a
	INT i;

	for (; *p != 0; ++p)
	{
		UINT c = (UINT) *p;

		if ((INT) c >= _T('a') && (INT) c <= _T('z')) c -= (UINT) (_T('a') - _T('A'));	// a name differs in case only: the same script
		dw = (dw ^ c) * 16777619u;
	}
	for (i = 0; i < 5; ++i) szKey[i] = _T("Zoom_")[i];
	for (i = 0; i < 8; ++i)						// the hash in eight hexadecimal characters
	{
		UINT d = (dw >> (28 - 4 * i)) & 0xF;

		szKey[5 + i] = (TCHAR) (d < 10 ? _T('0') + d : _T('A') + d - 10);
	}
	szKey[13] = 0;
	return;
}

static TCHAR szZoomShown[16];					// the entry of the script the window shows.  The emulator makes the next script current before it lets this one go, so szCurrentKml can name that one already when the zoom of this one is kept

// The zoom the user last showed the script at: the size of its client area
// then, under Zoom in the settings, for the next run.  Under the entry of
// the script shown, else a script opened at the size of the one before it
static VOID SaveZoom(void)
{
	TCHAR sz[32];
	LPTSTR p;

	ScaleRatio x = rotationZoom.mul ? rotationZoom : sZoomX;
	ScaleRatio y = rotationZoom.mul ? rotationZoom : sZoomY;
	if (bFixedDpi) return;
	p = sz + PutNumber(sz,ScaleMulDiv((INT) nBackgroundW,x.mul,x.div));
	*p++ = _T('x');
	p += PutNumber(p,ScaleMulDiv((INT) nBackgroundH,y.mul,y.div));
	if (ScaleCanRotate())
	{
		*p++ = nBackgroundW > nBackgroundH ? _T('L') : _T('P');
		*p = 0;
	}
	WriteSettingsString(_T("Zoom"),szZoomShown,sz);
	return;
}

static BOOL RestoreZoom(void)
{
	TCHAR sz[32];
	LPCTSTR p = sz;
	INT w, h;

	ReadSettingsString(_T("Zoom"),szZoomShown,_T(""),sz,ARRAYSIZEOF(sz));
	w = GetNumber(&p);
	if (w > 0 && *p == _T('x'))
	{
		++p;
		h = GetNumber(&p);
		if (h > 0 && (ScaleInt64) w * h <= (sFrame.face ? SCALE_FACE_MAX_PIXELS : SCALE_MAX_PIXELS))
		{
			INT sourceW = nBackgroundW, sourceH = nBackgroundH;
			// A fixed-window rotation can change orientation between scaled sessions.
			if (*p == (sourceW > sourceH ? _T('P') : _T('L')))
				FaceAlternateSize(&sourceW,&sourceH);
			sScaleX = ScaleRatioMake(w,sourceW);
			sScaleY = ScaleRatioMake(h,sourceH);
			return TRUE;
		}
	}
	return FALSE;
}

static VOID AdjustScaleRectForDpi(LPRECT rect, DWORD style, BOOL menu, UINT dpi)
{
#ifdef _WIN32
	typedef BOOL (WINAPI *AdjustFn)(LPRECT,DWORD,BOOL,DWORD,UINT);
	AdjustFn adjust = (AdjustFn) GetProcAddress(GetModuleHandle(_T("user32.dll")),"AdjustWindowRectExForDpi");
	if (dpi && adjust && adjust(rect,style,menu,(DWORD) GetWindowLongPtr(hWnd,GWL_EXSTYLE),dpi)) return;
#else
	(void) dpi;
#endif
	AdjustWindowRect(rect,style,menu);
}

UINT ScaleWindowDpi(HWND window)
{
#ifdef _WIN32
	typedef UINT (WINAPI *GetDpiFn)(HWND);
	GetDpiFn getDpi = (GetDpiFn) GetProcAddress(GetModuleHandle(_T("user32.dll")),"GetDpiForWindow");
	HDC dc;
	UINT dpi;
	if (getDpi && window) return getDpi(window);
	dc = GetDC(window);
	dpi = GetDeviceCaps(dc,LOGPIXELSY);
	ReleaseDC(window,dc);
	return dpi ? dpi : 96;
#else
	(void) window;
	return 96;
#endif
}

VOID AdjustScaleWindowRect(LPRECT rect, DWORD style, BOOL menu)
{
	AdjustScaleRectForDpi(rect,style,menu,ScaleWindowDpi(hWnd));
}

// AdjustWindowRect allows for one row of menu items. Ask USER32 how
// much client height the actual menu would leave at this proposed width.
static INT WrappedMenuHeight(INT width)
{
	RECT rect = {0,0,0,256};
	if (GetMenu(hWnd) == NULL) return 0;
	rect.right = width;
	AdjustScaleWindowRect(&rect,(DWORD) GetWindowLongPtr(hWnd,GWL_STYLE),TRUE);
	SendMessage(hWnd,WM_NCCALCSIZE,FALSE,(LPARAM) &rect);
	return MaxInt(0,256 - (rect.bottom - rect.top));
}

static BOOL MonitorBounds(RECT *bounds)
{
	MONITORINFO monitor;

	monitor.cbSize = sizeof(monitor);
	if (!GetMonitorInfo(MonitorFromWindow(hWnd,MONITOR_DEFAULTTONEAREST),&monitor)) return FALSE;
	*bounds = monitor.rcMonitor;
	return TRUE;
}

static BOOL FaceViewport(ScaleFaceViewport *view)
{
	RECT bounds, frame = {0,0,0,0};

	if (!MonitorBounds(&bounds)) return FALSE;
	AdjustScaleWindowRect(&frame,(DWORD) GetWindowLongPtr(hWnd,GWL_STYLE),GetMenu(hWnd) != NULL);
	view->width = bounds.right - bounds.left;
	view->height = bounds.bottom - bounds.top;
	view->frameW = frame.right - frame.left;
	view->frameH = frame.bottom - frame.top;
	view->menuHeight = WrappedMenuHeight;
	return TRUE;
}

static INT FaceZoomUnits(void)
{
	ScaleRatio pixel = ScaleRatioMake(sFrame.lcd.zoomX,sFrame.lcd.zoomY);
	if (sFrame.term && sFrame.termStyle.zoom) return sFrame.termStyle.zoom;
	return sFrame.lcd.zoomX / pixel.mul;
}

static BOOL ContinuousFaceZoom(void)
{
	return sFrame.term && sFrame.termStyle.fontData;
}

// A zoom unit per design pixel along the longer side gives menu commands
// the same one-pixel resolution as a drag.
static INT FaceZoomPixels(void)
{
	return MaxInt(nBackgroundW,nBackgroundH);
}

typedef struct FaceZoomRange
{
	INT units, fractions, first, whole;
	ScaleRatio step, max;
} FaceZoomRange;

// Re-read the window's monitor and frame every time a menu or drag uses them.
static FaceZoomRange GetFaceZoomRange(INT width, INT height)
{
	FaceZoomRange range = {0,0,0,0,{1,1},{0,1}};
	ScaleFaceViewport view;
	INT i, count, last, x = sFrame.lcd.zoomX, y = sFrame.lcd.zoomY;

	range.units = FaceZoomUnits();
	range.step = ScaleRatioMake(1,range.units);
	if (!FaceViewport(&view)) return range;
	if (sFrame.term && !ContinuousFaceZoom())
	{
		ScaleRatio native = sFrame.face->bitmapZoom;
		int minW, minH;
		int i;

		range.step = ScaleRatioMake(native.mul,2 * native.div);
		ScaleSizeLimit(width,height,&minW,&minH);
		for (i = 1; ; ++i)
		{
			int w = ScaleMulDiv(width,i * range.step.mul,range.step.div);
			int h = ScaleMulDiv(height,i * range.step.mul,range.step.div);
			if (!ScaleFaceClientFits(w,h,&view)) break;
			if (w < minW || h < minH) continue;
			if (!range.whole) range.first = i;
			++range.whole;
			range.max = ScaleRatioMake(i * range.step.mul,range.step.div);
		}
		return range;
	}
	range.first = ScaleFaceMinZoom(width,height,range.units);
	last = ScaleFaceMaxZoom(width,height,range.units,&view);
	if (last > 0) range.whole = last - range.first + 1;
	count = sFrame.term && sFrame.termStyle.zoom ? 0 : ScaleZoomCount(x,y,width,height);
	for (i = 0; i < count; ++i)
	{
		ScaleRatio r = ScaleZoomLevel(x,y,width,height,i);
		if ((ScaleInt64) r.mul * range.units >= r.div) break;
		if (!ScaleFaceClientFits(ScaleMulDiv(width,r.mul,r.div),
		                         ScaleMulDiv(height,r.mul,r.div),&view)) break;
		range.max = r;
		++range.fractions;
	}
	if (last > 0) range.max = ScaleRatioMake(last,range.units);
	return range;
}

static BOOL FitFaceZoom(BOOL useDefault)
{
	ScaleFaceViewport view;
	ScaleRatio r;

	if (!FaceViewport(&view)) return FALSE;
	if (!useDefault)
	{
		INT w = ScaleMulDiv(nBackgroundW,sZoomX.mul,sZoomX.div);
		INT h = ScaleMulDiv(nBackgroundH,sZoomY.mul,sZoomY.div);
		if (ScaleFaceClientFits(w,h,&view)) return FALSE;
		if (ContinuousFaceZoom())
		{
			INT units = FaceZoomPixels();
			INT max = ScaleFaceMaxZoom(nBackgroundW,nBackgroundH,units,&view);
			r = ScaleRatioMake(MaxInt(max,ScaleFaceMinZoom(nBackgroundW,nBackgroundH,units)),units);
		}
		else
		{
			r = GetFaceZoomRange(nBackgroundW,nBackgroundH).max;
			if (r.mul == 0) r = ScaleFaceDefaultZoom(nBackgroundW,nBackgroundH,FaceZoomUnits(),&view);
		}
	}
	else
	{
		r = ScaleFaceDefaultZoom(nBackgroundW,nBackgroundH,
		                         ContinuousFaceZoom() ? FaceZoomPixels() : FaceZoomUnits(),&view);
		if (sFrame.term && !ContinuousFaceZoom())
		{
			FaceZoomRange range = GetFaceZoomRange(nBackgroundW,nBackgroundH);
			if (range.whole)
			{
				int level = (int) ((ScaleInt64) r.mul * range.step.div / ((ScaleInt64) r.div * range.step.mul));
				level = MaxInt(range.first,MinInt(range.first + range.whole - 1,level));
				r = ScaleRatioMake(level * range.step.mul,range.step.div);
			}
		}
	}
	sZoomX = sZoomY = r;
	bZoomLevel = TRUE;
	return TRUE;
}

// A script whose window is too large for the work area of its monitor opens
// at the largest preferred zoom level whose window fits into it, title bar
// and menu bar included; when none does, at the smallest one
static BOOL FitToWorkArea(BOOL useDefault)
{
	MONITORINFO sMonitor;
	ScaleRatio one = ScaleRatioMake(1,1), r;
	RECT rect;
	INT nZoomX, nZoomY, i;
	ScaleRatio x = useDefault ? one : sScaleX, y = useDefault ? one : sScaleY;
	DWORD dwStyle;

	// the size the window adds to its client area, with the frame it has
	// once the script is shown: a sizing frame, unless the window is borderless
	// (Borderless(), below: neither a title bar nor a menu bar)
	dwStyle = (DWORD) GetWindowLongPtr(hWnd,GWL_STYLE);
	dwStyle = (dwStyle & WS_CAPTION) == 0 && GetMenu(hWnd) == NULL ? dwStyle & ~WS_THICKFRAME : dwStyle | WS_THICKFRAME;
	rect.left = rect.top = 0;
	rect.right = rect.bottom = 1;
	AdjustScaleWindowRect(&rect,dwStyle,GetMenu(hWnd) != NULL);
	sMonitor.cbSize = sizeof(sMonitor);
	if (!GetMonitorInfo(MonitorFromWindow(hWnd,MONITOR_DEFAULTTONEAREST),&sMonitor)) return FALSE;
	PreferredZoom(&nZoomX,&nZoomY);
	i = ScaleZoomFitMenu(nZoomX,nZoomY,(INT) nBackgroundW,(INT) nBackgroundH,
						 rect.right - rect.left - 1,rect.bottom - rect.top - 1,
						 sMonitor.rcWork.right - sMonitor.rcWork.left,sMonitor.rcWork.bottom - sMonitor.rcWork.top,
						 x,y,useDefault,WrappedMenuHeight);
	if (i < 0 && !useDefault) return FALSE;
	r = i < 0 ? one : ScaleZoomRatio(i);
	sZoomX = sZoomY = r;
	bZoomLevel = TRUE;
	return TRUE;
}

VOID ScaleKmlStop(void)
{
	INT i;

	#ifdef _WIN32
	if (sFrame.term)
	{
		// Closing the view leaves the document's HP-IL display attached.
		if (terminalBlinkTimer) KillTimer(hWnd,terminalBlinkTimer);
		terminalBlinkTimer = 0;
		free(terminalFontData);
		terminalFontData = NULL;
	}
#endif
	if (bActive) SaveZoom();					// the zoom of this script, for its next run
	bGripDrag = bZonePress = bUserSizing = trackOrientationDrag = FALSE;
	rotationZoom.mul = 0;
	if (sFrame.face != NULL)					// a .face skin: its frame
	{
		FaceSkinStop();
		sFrame.face = NULL;
	}
	ScaleMinSide(32);							// the least window side of a bitmap skin

	DeleteDib(&hArtDC,&hArtBitmap,&hArtOldBitmap);
	DeleteBackBuffer();
	free(sSkin.pix);
	free(sSprites.pix);
	free(pbyKeep);
	pbyKeep = NULL;
	ZeroMemory(&sSkin,sizeof(sSkin));
	ZeroMemory(&sSprites,sizeof(sSprites));
	ZeroMemory(&sLcd,sizeof(sLcd));
	for (i = 0; i < MAXANNUNCIATORS; ++i)
	{
		free(pbyAnnMask[i]);
		pbyAnnMask[i] = NULL;
	}
	ZeroMemory(&sAnnunciator,sizeof(sAnnunciator));
	ZeroMemory(&sButton,sizeof(sButton));
	ZeroMemory(&sFrame,sizeof(sFrame));
	bActive = bFixedDpi = bDragRegion = FALSE;
	return;
}

static VOID ImportSkinGeometry(void)
{
	INT i;
	sFrame.nAnn = GetKmlAnnunciators(sAnnunciator,ARRAYSIZEOF(sAnnunciator));
	bAnyOpaque = FALSE;
	for (i = 0; i < sFrame.nAnn; ++i)
	{
		sAnnPos[i] = sAnnunciator[i].pos;
		sAnnMode[i] = sAnnunciator[i].mode;
		bAnyOpaque = bAnyOpaque || sAnnMode[i] != SCALE_MODE_TRANSPARENT;
	}
	sFrame.ann = sAnnunciator;
	GetScaledLcd(&sFrame.lcd);
}

// InitKML calls this where it would resample the skin for the Scale command.
// TRUE: the script is shown in the resizable window, the skin stays as it is.
#ifdef _WIN32
static BOOL LoadTerminalFont(int font, LPCTSTR path)
{
	TCHAR asset[MAX_PATH];
	BYTE *data = NULL;
	DWORD length = 0;
	UINT i;

	for (i = 0; i < ARRAYSIZEOF(terminalFonts); ++i)
		if (terminalFonts[i].font == font && terminalFonts[i].asset)
			path = KmlAsset(terminalFonts[i].asset,asset);
	if (font != TERMINAL_SPLEEN && font != TERMINAL_TERMINUS)
	{
		HANDLE file;
		DWORD read = 0;
		BOOL ok = FALSE;
		file = CreateFile(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
		if (file == INVALID_HANDLE_VALUE) return FALSE;
		length = GetFileSize(file,NULL);
		if (length > 0 && length <= 32 * 1024 * 1024)
		{
			data = malloc(length);
			if (data && ReadFile(file,data,length,&read,NULL) && read == length)
			{
				np_raster_font candidate = {data,length};
				ok = np_raster_mono_atlas(&candidate,NULL,0,0,0,NULL);
			}
		}
		CloseHandle(file);
		if (!ok) { free(data); return FALSE; }
	}

	EnterCriticalSection(&csGDILock);
	if (sFrame.face && sFrame.face->termInk)
	{
		free(sFrame.face->termInk);
		sFrame.face->termInk = NULL;
	}
	free(terminalFontData);
	terminalFontData = data;
	sFrame.termStyle.fontData = data;
	sFrame.termStyle.fontSize = length;
	sFrame.termStyle.font = font;
	LeaveCriticalSection(&csGDILock);
	return TRUE;
}

static BOOL StartTerminal(int cols, int rows)
{
	int size = ReadSettingsInt(terminalSection,_T("Size"),-1);
	int font = ReadSettingsInt(terminalSection,_T("Font"),TERMINAL_SPLEEN);
	TCHAR path[MAX_PATH];

	terminalKeyboard = ReadSettingsInt(terminalSection,_T("Keyboard"),TERMINAL_FULL);
	terminalOrder = ReadSettingsInt(terminalSection,_T("DisplayOrder"),HPIL_VIDEO_FIRST);
	terminalDos = ReadSettingsInt(terminalSection,_T("DosKeyboard"),FALSE) != 0;
	terminalInternal = ReadSettingsInt(terminalSection,_T("InternalScreen"),TRUE) != 0;
	if (size >= 0 && size < (int) ARRAYSIZEOF(terminalSizes))
	{
		cols = terminalSizes[size].cols;
		rows = terminalSizes[size].rows;
	}
	if (!FaceTerminalKeyboardAvailable(terminalKeyboard))
		terminalKeyboard = TERMINAL_FULL;
	if (terminalOrder < HPIL_VIDEO_OFF || terminalOrder > HPIL_VIDEO_LAST)
		terminalOrder = HPIL_VIDEO_FIRST;
	sFrame.termStyle = *FaceTerminalStyle();
	terminalHints = ReadSettingsInt(terminalSection,_T("Hints"),FALSE) != 0;
	sFrame.termStyle.hints = sFrame.termStyle.hintHeight && terminalDos && terminalHints;
	if (!FaceTerminalFrame(&sFrame.face,cols,rows,terminalKeyboard,sFrame.termStyle.hints)) return FALSE;
	ReadSettingsString(terminalSection,_T("FontFile"),_T(""),path,ARRAYSIZEOF(path));
	if (font >= TERMINAL_SPLEEN && font < TERMINAL_FONT_COUNT) LoadTerminalFont(font,path);
	HpilVideoShowInternalScreen(terminalInternal);
	if (!HpilVideoSize(cols,rows)) return FALSE;
	terminalCols = cols;
	terminalRows = rows;
	HpilVideoSnapshot(&sVideo);
	sFrame.term = &sVideo;
	HpilVideoOrder(terminalOrder);
	terminalBlinkTimer = SetTimer(hWnd,ID_TERMINAL_MENU,500,(TIMERPROC) TerminalBlink);
	return TRUE;
}
#endif

static BOOL StartScale(LPCTSTR filename,INT nMul,INT nDiv,UINT dpi)
{
	INT i;
	BOOL restored;
	INT nCols, nRows;
	BOOL terminal = FaceTerminalSize(&nCols,&nRows);

	ScaleKmlStop();
	if (hMainDC == NULL || (!terminal && !bAllowScaling && (dpi == 96 || !FaceSkinActive()))) return FALSE;
	if (nBackgroundW <= 0 || nBackgroundH <= 0) return FALSE;

	// the skin as it was loaded, and the annunciator bitmap if the script has one
	if (FaceSkinActive())						// a .face skin: the frame draws the face (FACE.C). Its picture in
	{										// hMainDC is that of the fixed window, and of the transparency
#ifdef _WIN32
		if (terminal)
		{
			if (!StartTerminal(nCols,nRows)) goto fail;
		}
		else
#endif
		{
			sFrame.face = FaceSkinStart();
			if (sFrame.face == NULL) goto fail;
		}
		sFrame.bg = NULL;
		sFrame.sprites = NULL;
		sFrame.out = NULL;
		sSkin.w = (INT) nBackgroundW;			// a byte per pixel of the design
		sSkin.h = (INT) nBackgroundH;
		ScaleMinSide(NP_FACE_MIN_SIZE);			// the face is resolved from this size
	}
	else
	{
		if (!CaptureBitmap(hMainDC,&sSkin)) goto fail;
		if (hAnnunDC != NULL && !CaptureBitmap(hAnnunDC,&sSprites)) goto fail;

		sFrame.bg = &sSkin;
		sFrame.bgRect = Rect(nBackgroundX,nBackgroundY,nBackgroundW,nBackgroundH);
		sFrame.sprites = sSprites.pix != NULL ? &sSprites : NULL;
		sFrame.out = NULL;
	}

	ImportSkinGeometry();
	ImportAnnunciatorMasks();					// the transparent ones: which pixels take the ink
	ImportTransparency();						// which pixels of the skin the window keeps: its region at every scale

	// The fixed skin already includes its KML Scale. Render its geometry at monitor DPI.
	if (!bAllowScaling && !terminal)
	{
		bActive = bFixedDpi = TRUE;
		sScaleX = sScaleY = sZoomX = sZoomY = ScaleRatioMake(dpi,96);
		return TRUE;
	}

	// the scale of the window: the Scale command's, else 1:1; then the one the
	// user last showed this script at, if the settings have one; and a window
	// that fits into the work area
	if (nMul > 0 && nDiv > 0)
	{
		sScaleX = ScaleRatioMake(nMul,nDiv);
	}
	else
	{
		sScaleX = ScaleRatioMake(1,1);
	}
	sScaleY = sScaleX;
	bDragLock = bLockProportions;
	bZoomLevel = FALSE;							// the scale of a script is none that a Zoom command gave
	ScaleSkinSettingsKey(filename,szZoomShown);
	restored = RestoreZoom();						// the script shown, for SaveZoom()

	bActive = TRUE;
	sZoomX = sScaleX;
	sZoomY = sScaleY;
	if (sFrame.face != NULL) ScaleUpdateWindowStyle();
	if (!(sFrame.face != NULL ? FitFaceZoom(!restored) : FitToWorkArea(FALSE)))
	{
		// Existing settings store client pixels. Restore an exact level
		// if it produced both dimensions, including independently rounded axes.
		i = ScaleZoomAt();
		if (i >= 0)
		{
			ScaleRatio r = ScaleZoomRatio(i);
			if (ScaleMulDiv(nBackgroundW,r.mul,r.div) == ScaleMulDiv(nBackgroundW,sZoomX.mul,sZoomX.div)
			 && ScaleMulDiv(nBackgroundH,r.mul,r.div) == ScaleMulDiv(nBackgroundH,sZoomY.mul,sZoomY.div))
			{
				sZoomX = sZoomY = r;
				bZoomLevel = TRUE;
			}
		}
	}
	else if (restored && ScaleCanRotate())
	{
		rotationZoom = ScaleRatioCmp(sScaleX,sScaleY) <= 0 ? sScaleX : sScaleY;
	}
	return TRUE;

fail:
	ScaleKmlStop();
	return FALSE;
}

BOOL ScaleKmlStart(LPCTSTR filename,INT nMul,INT nDiv)
{
	return StartScale(filename,nMul,nDiv,ScaleWindowDpi(hWnd));
}

//################
//#
//#    Drawing
//#
//################

// TRUE: both describe the same LCD at the same place in the skin
static BOOL SameLcd(const ScaleLcd *a,const ScaleLcd *b)
{
	return a->kind == b->kind && a->cols == b->cols && a->rows == b->rows
		&& a->zoomX == b->zoomX && a->zoomY == b->zoomY && a->cells == b->cells
		&& a->src.x == b->src.x && a->src.y == b->src.y
		&& a->src.w == b->src.w && a->src.h == b->src.h;
}

// The dots and the colours of the LCD as they are now
static VOID GetLcdState(void)
{
	ScaleLcd old = sFrame.lcd;
	INT i;

	GetScaledLcd(&sFrame.lcd);					// the colours follow the contrast
	if (!SameLcd(&old,&sFrame.lcd))				// another LCD, or another place: a new layout
	{
		Relayout();
	}
	else
	{
		sFrame.lcd.dots = pbyDot;
		sFrame.lcd.art = sFrame.lcd.kind == SCALE_LCD_ART ? &sLcd : NULL;
	}

	if (sFrame.lcd.kind != SCALE_LCD_DOTS) return;

	GetScaledDots(pbyDot,pbyAnnOn);				// DISPLAY.C

	// the annunciators of the Sacajawea digit columns
	if (sFrame.lcd.cells > 1)
	{
		for (i = 0; i < sFrame.nAnn && (UINT) i < ARRAYSIZEOF(pbyAnnOn); ++i)
		{
			sAnnunciator[i].on = pbyAnnOn[i] != 0;
			sAnnunciator[i].color = sFrame.lcd.on;
		}
	}
	return;
}

// Bert: the composed LCD bitmap
static BOOL GetLcdArt(void)
{
	VOID *pvBits;

	if (hArtDC != NULL && (sLcd.w != sFrame.lcd.src.w || sLcd.h != sFrame.lcd.src.h))
	{
		DeleteDib(&hArtDC,&hArtBitmap,&hArtOldBitmap);
		ZeroMemory(&sLcd,sizeof(sLcd));
	}
	if (hArtDC == NULL)
	{
		if (!CreateDib(hWindowDC,sFrame.lcd.src.w,sFrame.lcd.src.h,&hArtDC,&hArtBitmap,&hArtOldBitmap,&pvBits))
		{
			DeleteDib(&hArtDC,&hArtBitmap,&hArtOldBitmap);
			return FALSE;
		}
		sLcd.w = sFrame.lcd.src.w;
		sLcd.h = sFrame.lcd.src.h;
		sLcd.pitch = -sLcd.w;					// bottom up DIB, pix is the top left pixel
		sLcd.pix = (ScalePixel *) pvBits + (ptrdiff_t) (sLcd.h - 1) * sLcd.w;
	}
	return GetScaledArt(hArtDC);					// DISPLAY.C
}

VOID ScalePaintRect(const RECT *lprc)
{
	PresentRect(lprc);
	return;
}

// The display task has composed the LCD bitmap, or the part of it that lies
// in lprc, a rectangle in the pixels of the skin
VOID ScaleLcdChangedRect(const RECT *lprc)
{
	RECT rc;
	ScaleRect area, lcdDirty;
	INT i, wasOn[MAXANNUNCIATORS];

	// The display of the calculator changed: HPILVID.C follows the display
	// device of the ROM, and shows the line of the calculator while the ROM
	// gave the loop display up
#ifdef _WIN32
	HpilVideoLcdChanged();
#endif

	EnterCriticalSection(&csGDILock);
	if (bActive && hBufDC != NULL)
	{
		for (i = 0; i < sFrame.nAnn; ++i) wasOn[i] = sAnnunciator[i].on;
		GetLcdState();
		if (sFrame.lcd.kind == SCALE_LCD_ART && !GetLcdArt()) { LeaveCriticalSection(&csGDILock); return; }

		// the area the LCD may use, as far as it is in the window, and with
		// digit cells their row, which the scale can put a pixel outside it
		area = sFrame.lcd.cells > 1 ? ScaleUnion(sFrame.layout.area,sFrame.layout.rect) : sFrame.layout.area;
		if (lprc != NULL)
		{
			RECT rcPart = *lprc;				// that part of it, with room for the reach of the filter, where the LCD as drawn puts it

			rcPart.left -= 2; rcPart.top -= 2; rcPart.right += 2; rcPart.bottom += 2;
			area = ScaleIntersect(area,sFrame.face != NULL
								  ? FaceLcdRect(&sFrame,ToScaleRect(&rcPart))
								  : ScaleLcdPartRect(&sFrame,ToScaleRect(&rcPart)));
		}
		if (sFrame.term != NULL)
		{
			// the glass shows the screen of the HP-IL video device, which is brought up to date
			// when the device changes it (ScaleVideoMessage): a change of the dots of the
			// LCD leaves it, and only an annunciator that changed is shown again
			ScaleRect none = { 0, 0, 0, 0 };

			area = none;
		}
		lcdDirty = area;
		for (i = 0; i < sFrame.nAnn; ++i)
		{
			ScaleRect art = ScaleArtworkBounds(&sFrame,sAnnunciator[i].pos,0);
			if (sAnnunciator[i].on != wasOn[i] ||
				(sAnnunciator[i].on && !ScaleIsEmpty(ScaleIntersect(art,lcdDirty))))
				area = ScaleUnion(area,art);
		}
		for (i = 0; i < sFrame.nBtn; ++i)
		{
			ScaleRect art;
			if (!sButton[i].pressed || sButton[i].type != 0) continue;
			art = ButtonArtworkBounds(i);
			if (!ScaleIsEmpty(ScaleIntersect(art,lcdDirty))) area = ScaleUnion(area,art);
		}
		rc.left = area.x; rc.top = area.y;
		rc.right = area.x + area.w; rc.bottom = area.y + area.h;
		UpdateWindowRect(&rc);
	}
	LeaveCriticalSection(&csGDILock);
	return;
}

// The display task has composed the whole LCD bitmap
VOID ScaleLcdChanged(void)
{
	ScaleLcdChangedRect(NULL);
	return;
}

//################
//#
//#    The screen of the HP-IL video device
//#
//################

// HPILVID.C, on the thread of the window: the screen as it is now. A frame
// that another thread is painting reads the copy under csGDILock
VOID ScaleVideoScreen(const Terminal *t)
{
	EnterCriticalSection(&csGDILock);
	sVideo = *t;
	LeaveCriticalSection(&csGDILock);
	return;
}

#ifdef _WIN32
// The rows of the glass as text, for Edit, Copy Screen Text, as the web
// page's "Copy screen text" gives them: every row of the grid (the internal
// screen of the HP-71B too, when it is shown), up to its last character that
// is not blank, a line each (CR LF, the clipboard of Windows); bit 7 (inverse
// video) is dropped, and a character that is not printable ASCII is a space.
// The length without the terminating zero; 0 when the window shows no Large
// Screen or the text does not fit
UINT ScaleTerminalText(LPSTR szText,UINT nSize)
{
	const Terminal *t = &sVideo;
	UINT at = 0;
	int x, y;

	if (nSize == 0) return 0;
	szText[0] = 0;
	EnterCriticalSection(&csGDILock);
	if (bActive && sFrame.term != NULL && t->cols >= 1 && t->cols <= TERMINAL_MAX_COLS && t->rows >= 1 && t->rows <= TERMINAL_MAX_ROWS)
	{
		for (y = 0; y < t->rows; ++y)
		{
			const unsigned char *row;
			int last = -1;

			if (t->firstRow < 0 || (t->firstRow + y + 1) * t->cols > (int) sizeof(t->cells)) break;
			row = TerminalRow(t,y);
			for (x = 0; x < t->cols; ++x)
				if ((row[x] & 0x7F) > 32) last = x;
			if (at + (UINT) (last + 1) + 3 > nSize) { at = 0; break; }
			for (x = 0; x <= last; ++x)
			{
				int ch = row[x] & 0x7F;
				szText[at++] = ch >= 32 && ch < 127 ? (CHAR) ch : ' ';
			}
			szText[at++] = '\r';
			szText[at++] = '\n';
		}
	}
	LeaveCriticalSection(&csGDILock);
	szText[at] = 0;
	return at;
}

// Edit, Copy Screen on a Large Screen: what the glass shows now (the screen of
// the HP-IL video device, in its font, colors and size in the window), a new
// bitmap the caller deletes. The LCD bitmap that Copy Screen takes otherwise
// is not drawn while the glass replaces it, and was black. NULL when the
// window shows no Large Screen
HBITMAP ScaleTerminalCopyBitmap(void)
{
	HBITMAP hBmp = NULL;
	RECT rc;

	EnterCriticalSection(&csGDILock);
	if (bActive && hBufDC != NULL && sFrame.term != NULL && sFrame.face != NULL)
	{
		rc.left = sFrame.face->layout.display.x;
		rc.top = sFrame.face->layout.display.y - sFrame.face->topPixels;
		rc.right = rc.left + sFrame.face->layout.display.w;
		rc.bottom = rc.top + sFrame.face->layout.display.h;
		if (rc.left < 0) rc.left = 0;
		if (rc.top < 0) rc.top = 0;
		if (rc.right > nBufWidth) rc.right = nBufWidth;
		if (rc.bottom > nBufHeight) rc.bottom = nBufHeight;
		if (rc.right > rc.left && rc.bottom > rc.top)
		{
			HDC hDC = CreateCompatibleDC(hBufDC);

			UpdateWindowRect(&rc);			// the glass as it is now, in the back buffer
			hBmp = CreateCompatibleBitmap(hBufDC,rc.right - rc.left,rc.bottom - rc.top);
			if (hDC != NULL && hBmp != NULL)
			{
				HGDIOBJ hOld = SelectObject(hDC,hBmp);
				BitBlt(hDC,0,0,rc.right - rc.left,rc.bottom - rc.top,hBufDC,rc.left,rc.top,SRCCOPY);
				GdiFlush();
				SelectObject(hDC,hOld);
			}
			else if (hBmp != NULL)
			{
				DeleteObject(hBmp);
				hBmp = NULL;
			}
			if (hDC != NULL) DeleteDC(hDC);
		}
	}
	LeaveCriticalSection(&csGDILock);
	return hBmp;
}
#endif

// HPILVID.C: the window got the message that the screen changed. The glass
// of the face is brought up to date
VOID ScaleVideoMessage(void)
{
	RECT rc;

	EnterCriticalSection(&csGDILock);
	if (bActive && hBufDC != NULL && sFrame.term != NULL && sFrame.face != NULL)
	{
		rc.left = sFrame.face->layout.display.x;
		rc.top = sFrame.face->layout.display.y - sFrame.face->topPixels;
		rc.right = rc.left + sFrame.face->layout.display.w;
		rc.bottom = rc.top + sFrame.face->layout.display.h;
		UpdateWindowRect(&rc);
	}
	LeaveCriticalSection(&csGDILock);
	return;
}

#ifdef _WIN32
static void CALLBACK TerminalBlink(HWND window, UINT message, UINT_PTR timer, DWORD tick)
{
	UNREFERENCED_PARAMETER(window);
	UNREFERENCED_PARAMETER(message);
	UNREFERENCED_PARAMETER(tick);
	if (!sFrame.term || timer != terminalBlinkTimer) return;
	HpilVideoTimer();						// the display of the loop that the ROM gave up
	if (!sVideo.cursorOn) return;
	EnterCriticalSection(&csGDILock);
	sFrame.termStyle.blinkOff = !sFrame.termStyle.blinkOff;
	LeaveCriticalSection(&csGDILock);
	ScaleVideoMessage();
}
#endif

VOID ScaleDrawButton(UINT nId,BOOL bDown)
{
	ScaleRect r;
	RECT rc;

	EnterCriticalSection(&csGDILock);
	if (bActive && hBufDC != NULL && nId < (UINT) sFrame.nBtn)
	{
		sButton[nId].pressed = bDown;
		if (sButton[nId].type == 0) r = ButtonArtworkBounds(nId);
		else
		{
			r = ScaleMapRect(sButton[nId].onLcd ? &sFrame.lcdMap : &sFrame.map,sButton[nId].pos);
			--r.x; --r.y; r.w += 2; r.h += 2;	// the frame of a Type 1 key
		}
		rc.left = r.x; rc.top = r.y; rc.right = r.x + r.w; rc.bottom = r.y + r.h;
		UpdateWindowRect(&rc);
	}
	LeaveCriticalSection(&csGDILock);
	return;
}

// The display code reports annunciator nId: bSet says that the calculator has
// set it, bLit that the display shows something, and dwColor is the ink of a
// transparent one
VOID ScaleDrawAnnunciator(UINT nId,BOOL bSet,BOOL bLit,DWORD dwColor)
{
	ScaleRect r;
	RECT rc;

	EnterCriticalSection(&csGDILock);
	if (bActive && hBufDC != NULL && nId < (UINT) sFrame.nAnn)
	{
		sAnnunciator[nId].on = ScaleAnnunciatorOn(sAnnunciator[nId].mode,bSet,bLit,dwColor) != 0;
		sAnnunciator[nId].color = dwColor;		// a KML colour is 0x00RRGGBB, as a pixel
		r = ScaleArtworkBounds(&sFrame,sAnnunciator[nId].pos,0);
		rc.left = r.x; rc.top = r.y; rc.right = r.x + r.w; rc.bottom = r.y + r.h;
		UpdateWindowRect(&rc);
	}
	LeaveCriticalSection(&csGDILock);
	return;
}

BOOL ScaleHitKmlButton(UINT nId,UINT x,UINT y)
{
	BOOL bHit;

	EnterCriticalSection(&csGDILock);
	{
		bHit = bActive && ScaleHitButton(&sFrame,(INT) nId,(INT) x,(INT) y) != 0;
	}
	LeaveCriticalSection(&csGDILock);
	return bHit;
}

//################
//#
//#    The window
//#
//################

// TRUE: the window is scaled and has neither a title bar nor a menu bar.  It
// is borderless then, as the fixed window is, and its resize zone sizes it
static BOOL Borderless(void)
{
	return bActive && !bFixedDpi && hWnd != NULL
		   && (GetWindowLongPtr(hWnd,GWL_STYLE) & WS_CAPTION) == 0 && GetMenu(hWnd) == NULL;
}

VOID ScaleUpdateWindowStyle(void)
{
	DWORD dwStyle;
	BOOL bFrame;

	if (hWnd == NULL) return;
	bFrame = bActive && !bFixedDpi && !Borderless();			// a sizing frame while the window is scaled, but not around the borderless window
	dwStyle = (DWORD) GetWindowLongPtr(hWnd,GWL_STYLE);
	if (bFrame != ((dwStyle & WS_THICKFRAME) != 0))
	{
		SetWindowLongPtr(hWnd,GWL_STYLE,bFrame ? dwStyle | WS_THICKFRAME : dwStyle & ~WS_THICKFRAME);
		bProgramResize = TRUE;
		SetWindowPos(hWnd,NULL,0,0,0,0,SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
		bProgramResize = FALSE;
	}
	return;
}

// The unframed window uses the grip calculated from its visible region.
INT ScaleHitTest(INT x,INT y)
{
	RECT rc;
	INT side;

	if (!Borderless() || (GetWindowLongPtr(hWnd,GWL_STYLE) & WS_MAXIMIZE) || !GetClientRect(hWnd,&rc)) return SCALE_HIT_NONE;
	side = GripSize(rc.right,rc.bottom);
	if (hRgn != NULL) rc = rcGripZone;
	else
	{
		rc.left = rc.right - side;
		rc.top = rc.bottom - side;
	}
	return x >= rc.left && x < rc.right && y >= rc.top && y < rc.bottom ? SCALE_HIT_GRIP : SCALE_HIT_NONE;
}

// Use the sizing cursor over the grip and throughout its drag.
HCURSOR ScaleZoneCursor(INT x,INT y,HCURSOR hCursor)
{
	if (!bGripDrag && ScaleHitTest(x,y) != SCALE_HIT_GRIP) return hCursor;
	if (hCursorSize == NULL) hCursorSize = LoadCursor(NULL,IDC_SIZENWSE);	// one of the cursors of Windows
	return hCursorSize != NULL ? hCursorSize : hCursor;
}

// The resize zone: a drag of the mouse that began in it sizes the window as
// a drag of a corner of the sizing frame would.  The borderless window has
// no sizing frame, and Windows does not size a window without one, so the
// emulator does it: it captures the mouse when the drag begins, hands every
// move of the mouse to ScaleGripMove() while ScaleGripDrag() says the drag
// goes on, and the release of the button, or the loss of the capture, to
// ScaleGripUp().  The drag shows the sizing cursor
BOOL ScaleGripDown(INT x,INT y)
{
	HCURSOR hCursor;

	if (bGripDrag) return TRUE;					// the drag goes on: a press changes nothing
	bZonePress = FALSE;							// the drag begins elsewhere: the key under the last press gets no click
	if (ScaleHitTest(x,y) != SCALE_HIT_GRIP) return FALSE;
	if (!GetWindowRect(hWnd,&rcGrip)) ZeroMemory(&rcGrip,sizeof(rcGrip));
	GetCursorPos(&ptGrip);
	ScaleOnEnterSizeMove();
	bGripDrag = TRUE;
	hCursor = ScaleZoneCursor(x,y,NULL);
	if (hCursor != NULL) SetCursor(hCursor);
	return TRUE;
}

// WM_LBUTTONDOWN at x, y: TRUE over a key of the skin, in the resize zone of
// the borderless window.  The key gets the click, as anywhere else, but only
// when the button comes up without a drag (ScaleZoneClick()): a drag that
// begins there sizes the window (ScaleZoneDrag()).  For the key could not
// take the button down and the zone still size the window: on some skins a
// key covers the corner of the window, on real39gp-lc and real50g-blue-lc
// entirely.  FALSE anywhere else, also over a key outside the zone
BOOL ScaleZonePress(INT x,INT y)
{
	bZonePress = ScaleHitTest(x,y) == SCALE_HIT_GRIP && MouseIsButton((UINT) x,(UINT) y) != 0;
	ptZone.x = x;
	ptZone.y = y;
	if (bZonePress) GetCursorPos(&ptGrip);
	return bZonePress;
}

// A key under the grip still receives a click. Once the mouse moves past
// the drag threshold, use the original press even if the pointer has left
// the grip in the meantime.
BOOL ScaleZoneDrag(INT x,INT y)
{
	POINT start = ptGrip;

	if (!bZonePress) return FALSE;
	if (abs(x - ptZone.x) <= GetSystemMetrics(SM_CXDRAG) && abs(y - ptZone.y) <= GetSystemMetrics(SM_CYDRAG)) return FALSE;
	if (!ScaleGripDown(ptZone.x,ptZone.y)) return FALSE;
	ptGrip = start;
	return TRUE;
}

// WM_LBUTTONUP, not in a drag of the zone: TRUE when a key of the skin takes
// this click, the button having gone down at *pp: the emulator presses the
// key there and releases it at once.  FALSE from then on, and after a drag
BOOL ScaleZoneClick(LPPOINT pp)
{
	*pp = ptZone;
	if (!bZonePress) return FALSE;
	bZonePress = FALSE;
	return TRUE;
}

BOOL ScaleGripDrag(void)
{
	return bGripDrag;
}

VOID ScaleGripMove(void)
{
	POINT pt;
	RECT rc;

	if (!bGripDrag) return;
	GetCursorPos(&pt);
	rc = rcGrip;								// the window when the drag began, its lower right corner at the mouse
	rc.right += pt.x - ptGrip.x;
	rc.bottom += pt.y - ptGrip.y;
	if (ScaleOnSizing(WMSZ_BOTTOMRIGHT,&rc))	// the rules of a drag of the frame: proportions, snap
	{
		SetWindowPos(hWnd,NULL,0,0,rc.right - rc.left,rc.bottom - rc.top,SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
	}
	return;
}

VOID ScaleGripUp(void)
{
	bZonePress = FALSE;
	if (!bGripDrag) return;
	bGripDrag = FALSE;
	ScaleOnExitSizeMove();
	return;
}

// The rules of a drag begin here: ScaleSizeStart() with the zoom of the LCD,
// a dot of which takes zoomX x zoomY source pixels.  The snap points are
// where an axis takes whole client pixels per dot.
static VOID SizeStart(INT clientW,INT clientH)
{
	INT nZoomX, nZoomY;

	LcdZoom(&nZoomX,&nZoomY);
	ScaleSizeStart(&sSize,sScaleX,sScaleY,clientW,clientH,nZoomX,nZoomY);
	if (sFrame.face != NULL) sSize.maxPixels = SCALE_FACE_MAX_PIXELS;
	return;
}

// ResizeWindow: the client area for the current scale
VOID ScaleResizeWindow(void)
{
	ScaleSettings set;
	ScaleRatio rx, ry;
	RECT rectWindow, rectClient;
	INT nWidth, nHeight, x = 0, y = 0;
	UINT flags = SWP_NOMOVE;

	if (!bActive || ScaleRefreshMaximized()) return;

	// Each dimension of a selected fraction is rounded independently.
	// Running a locked width-driven drag here used to round the width
	// and use that rounded width to calculate the height a second time.
	set.allow = 1;
	set.lockProportions = 0;
	set.smoothScreen = 1;					// restore both selected axes without drag snapping
	set.snapToInteger = 0;
	SizeStart(nBufWidth,nBufHeight);
	ScaleSizeFit(&set,&sSize,nBackgroundW,nBackgroundH,
				 ScaleMulDiv(nBackgroundW,sZoomX.mul,sZoomX.div),
				 ScaleMulDiv(nBackgroundH,sZoomY.mul,sZoomY.div),
				 0,&rx,&ry,&nWidth,&nHeight);
	sScaleX = rx;
	sScaleY = ry;

	EnterCriticalSection(&csGDILock);
	{
		if (SetBackBuffer(nWidth,nHeight)) Relayout();
	}
	LeaveCriticalSection(&csGDILock);

	rectWindow.left = 0;
	rectWindow.top = 0;
	rectWindow.right = nWidth;
	rectWindow.bottom = nHeight;
	AdjustScaleWindowRect(&rectWindow,
		(DWORD) GetWindowLongPtr(hWnd,GWL_STYLE),
		GetMenu(hWnd) != NULL || IsRectEmpty(&rectWindow));
	if (sFrame.face != NULL)
	{
		RECT bounds, current;

		rectWindow.bottom += WrappedMenuHeight(nWidth);
		if (MonitorBounds(&bounds) && GetWindowRect(hWnd,&current))
		{
			x = MaxInt(bounds.left,MinInt(current.left,bounds.right - (rectWindow.right - rectWindow.left)));
			y = MaxInt(bounds.top,MinInt(current.top,bounds.bottom - (rectWindow.bottom - rectWindow.top)));
			flags = 0;
		}
	}
	bProgramResize = TRUE;					// the scale is set, WM_SIZE has nothing to say
	SetWindowPos(hWnd,bAlwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST,x,y,
		rectWindow.right - rectWindow.left,rectWindow.bottom - rectWindow.top,flags);

	// check if menu bar wrapped to two or more rows
	GetClientRect(hWnd,&rectClient);
	if (rectClient.bottom < (LONG) nHeight)
	{
		rectWindow.bottom += (nHeight - rectClient.bottom);
		SetWindowPos(hWnd,NULL,0,0,rectWindow.right - rectWindow.left,rectWindow.bottom - rectWindow.top,
			SWP_NOMOVE | SWP_NOZORDER);
	}
	bProgramResize = FALSE;

	EnterCriticalSection(&csGDILock);
	{
		SetWindowOrgEx(hWindowDC,0,0,NULL);	// client pixels are back buffer pixels
		GdiFlush();
	}
	LeaveCriticalSection(&csGDILock);

	// the transparent window region follows the scale
	if (hRgn != NULL)
	{
		hRgn = ScaleCreateRegion();
		if (hRgn != NULL) SetWindowRgn(hWnd,hRgn,TRUE);
	}
	InvalidateRect(hWnd,NULL,FALSE);
	return;
}

// The row y of the window, at the scale rx x ry: for every client pixel,
// whether at least half of it lies over pixels of the Background block that
// the transparency at 1x keeps.  The client pixel x covers [x * div,
// (x + 1) * div) in units of 1 / mul pixels of the skin, and a pixel s of the
// skin spans [s * mul, (s + 1) * mul) of them, on each axis with its own
// ratio.  What lies outside the Background block does not count
static VOID ScaleMaskRow(LPBYTE pbyRow, INT y, const ScaleRatio *prx, const ScaleRatio *pry, ScaleRect bg)
{
	INT y0 = y * pry->div, y1 = y0 + pry->div;
	INT sy0 = MaxInt(0,y0 / pry->mul), sy1 = MinInt(bg.h,(y1 - 1) / pry->mul + 1);
	ScaleInt64 ty = MinInt(y1,bg.h * pry->mul) - MaxInt(y0,0);
	INT w = nBufWidth, sx, sy, x;

	for (x = 0; x < w; ++x) pbyRow[x] = 0;
	if (ty <= 0) return;
	for (x = 0; x < w; ++x)
	{
		INT x0 = x * prx->div, x1 = x0 + prx->div;
		INT sx0 = MaxInt(0,x0 / prx->mul), sx1 = MinInt(bg.w,(x1 - 1) / prx->mul + 1);
		ScaleInt64 tx = MinInt(x1,bg.w * prx->mul) - MaxInt(x0,0);
		ScaleInt64 sum = 0;

		for (sy = sy0; sy < sy1; ++sy)
		{
			ScaleInt64 oy = MinInt(y1,(sy + 1) * pry->mul) - MaxInt(y0,sy * pry->mul);
			const unsigned char *p = pbyKeep + (ptrdiff_t) (bg.y + sy) * sSkin.w + bg.x;

			for (sx = sx0; sx < sx1; ++sx)
			{
				ScaleInt64 ox = MinInt(x1,(sx + 1) * prx->mul) - MaxInt(x0,sx * prx->mul);

				if (p[sx]) sum += ox * oy;
			}
		}
		pbyRow[x] = tx > 0 && 2 * sum >= tx * ty;
	}
	return;
}

// Each column remembers the largest opaque square ending at the pixel above.
// Update those sizes for this row and keep the largest grip up to the normal
// size. Among equal squares, prefer the one nearest the bottom-right corner.
static VOID GripFromMaskRow(const BYTE *mask,BYTE *square,INT y,INT w,INT h,INT limit,RECT *grip)
{
	INT x, aboveLeft = 0, left = 0, best = grip->right - grip->left;
	INT dx = w - grip->right, dy = h - grip->bottom;
	ScaleInt64 distance = (ScaleInt64) dx * dx + (ScaleInt64) dy * dy;
	ScaleInt64 candidate;

	for (x = 0; x < w; ++x)
	{
		INT above = square[x];
		INT size = mask[x] ? MinInt(limit,1 + MinInt(aboveLeft,MinInt(left,above))) : 0;

		square[x] = left = size;
		aboveLeft = above;
		if (!size || size < best) continue;
		dx = w - x - 1;
		dy = h - y - 1;
		candidate = (ScaleInt64) dx * dx + (ScaleInt64) dy * dy;
		if (size == best && candidate >= distance) continue;
		SetRect(grip,x + 1 - size,y + 1 - size,x + 1,y + 1);
		best = size;
		distance = candidate;
	}
}

// The region of the skin at the current scale, in client pixels: the client
// pixels of which at least half lies over the skin as its transparency at 1x
// keeps it (ScaleMaskRow), as rectangles: a run of a row, made one with the
// run of the row above where both are the same.  Made of the skin at 1x and
// not of the scaled image, whose interpolated colours can match the
// transparent one.  The caller owns it
HRGN ScaleCreateRegion(void)
{
	HRGN hRgn = NULL;
	LPRGNDATA pRgnData = NULL;
	LPBYTE pbyRow = NULL, pbySquare;
	RECT grip = { 0 };
	INT gripSize;
	INT *pnOpen = NULL;						// the rectangles of the row above that may go on
	LPRECT pRect = NULL;
	ScaleRatio rx, ry;
	INT nOpen = 0, nRects = 0, nAlloc, i, x, y, w, h;
	ScaleRect bg;

#ifdef _WIN32
	const FaceFrame *terminalFace = sFrame.term ? sFrame.face : NULL;
	if (terminalFace && !terminalFace->pix) return NULL;
#else
	const FaceFrame *terminalFace = NULL;
#endif
	if (!bActive || hBufDC == NULL || (!pbyKeep && !terminalFace)) return NULL;
	EnterCriticalSection(&csGDILock);
	{
		w = nBufWidth;
		h = nBufHeight;
		rx = sFrame.map.rx;
		ry = sFrame.map.ry;
		bg = sFrame.bgRect;
	}
	LeaveCriticalSection(&csGDILock);
	if (w <= 0 || h <= 0 || rx.mul <= 0 || ry.mul <= 0) return NULL;
	if (sFrame.face != NULL)					// a .face skin: its frame works in client pixels under a map of 1:1. The
	{										// picture at 1x is its skin, as for a bitmap: the design and the true scale
		rx = ScaleRatioMake(w,(INT) nBackgroundW);
		ry = ScaleRatioMake(h,(INT) nBackgroundH);
		bg.x = bg.y = 0;
		bg.w = (INT) nBackgroundW;
		bg.h = (INT) nBackgroundH;
	}

	// the rectangles, a run of a row each unless it goes on into the next
	// row: room for one per row at first; the client pixels of a row; and
	// the rectangles of the row above that may go on, at most one per two
	// client pixels
	nAlloc = h + 16;
	pRgnData = (LPRGNDATA) malloc(sizeof(RGNDATAHEADER) + (size_t) nAlloc * sizeof(RECT));
	pbyRow = (LPBYTE) calloc((size_t) w,2);
	pnOpen = (INT *) malloc(((size_t) w + 2) / 2 * sizeof(INT));
	if (pRgnData == NULL || pbyRow == NULL || pnOpen == NULL) goto done;
	pRect = (LPRECT) pRgnData->Buffer;
	pbySquare = pbyRow + w;
	gripSize = GripSize(w,h);

	for (y = 0; y < h; ++y)
	{
		INT iOpen = 0, iNew = 0;
		BOOL bRoom = TRUE;

#ifdef _WIN32
		if (terminalFace)
		{
			const ScalePixel *pixels = FaceArtworkRow(terminalFace,y);
			DWORD color = RGB(GetBValue(dwTColor),GetGValue(dwTColor),GetRValue(dwTColor));
			for (x = 0; x < w; ++x)
				pbyRow[x] = BitmapColorDiffers(pixels[x] & 0xffffff,color,dwTColorTol);
		}
		else
#endif
		ScaleMaskRow(pbyRow,y,&rx,&ry,bg);
		GripFromMaskRow(pbyRow,pbySquare,y,w,h,gripSize,&grip);
		for (x = 0; x < w; )
		{
			INT x0;

			while (x < w && !pbyRow[x]) ++x;		// the next run of the row
			if (x == w) break;
			x0 = x++;
			while (x < w && pbyRow[x]) ++x;

			while (iOpen < nOpen && pRect[pnOpen[iOpen]].left < x0) ++iOpen;	// the rectangles of the row above that end before the run
			if (iOpen < nOpen && pRect[pnOpen[iOpen]].left == x0 && pRect[pnOpen[iOpen]].right == x)
			{
				pRect[pnOpen[iOpen]].bottom = y + 1;	// the run is the one of the row above: its rectangle goes on
				pnOpen[iNew++] = pnOpen[iOpen++];
				continue;
			}
			if (nRects == nAlloc)				// the buffer is full: twice the room
			{
				LPRGNDATA pMore;

				nAlloc *= 2;
				pMore = (LPRGNDATA) realloc(pRgnData,sizeof(RGNDATAHEADER) + (size_t) nAlloc * sizeof(RECT));
				if (pMore == NULL)
				{
					bRoom = FALSE;				// no room for a rectangle: no region
					break;
				}
				pRgnData = pMore;
				pRect = (LPRECT) pRgnData->Buffer;
			}
			SetRect(&pRect[nRects],x0,y,x,y + 1);
			pnOpen[iNew++] = nRects++;
		}
		if (!bRoom) break;
		nOpen = iNew;
	}
	if (y == h && nRects > 0)
	{
		SetRect(&pRgnData->rdh.rcBound,w,h,0,0);
		for (i = 0; i < nRects; ++i)
		{
			if (pRect[i].left < pRgnData->rdh.rcBound.left) pRgnData->rdh.rcBound.left = pRect[i].left;
			if (pRect[i].top < pRgnData->rdh.rcBound.top) pRgnData->rdh.rcBound.top = pRect[i].top;
			if (pRect[i].right > pRgnData->rdh.rcBound.right) pRgnData->rdh.rcBound.right = pRect[i].right;
			if (pRect[i].bottom > pRgnData->rdh.rcBound.bottom) pRgnData->rdh.rcBound.bottom = pRect[i].bottom;
		}
		pRgnData->rdh.dwSize = sizeof(RGNDATAHEADER);
		pRgnData->rdh.iType = RDH_RECTANGLES;
		pRgnData->rdh.nCount = nRects;
		pRgnData->rdh.nRgnSize = sizeof(RGNDATAHEADER) + nRects * sizeof(RECT);
		hRgn = ExtCreateRegion(NULL,pRgnData->rdh.nRgnSize,pRgnData);
		if (hRgn != NULL) rcGripZone = grip;
	}

done:
	free(pnOpen);
	free(pbyRow);
	free(pRgnData);
	return hRgn;
}

BOOL ScaleCanRotate(void)
{
	return FaceAlternateSize(NULL,NULL);
}

// Caller holds csGDILock. LCD storage and its source pixel size are shared
// by the pair. Only the artwork, source coordinates and hit boxes change.
static BOOL SwitchFace(void)
{
	if (!FaceSwitchOrientation(&sFrame.face)) return FALSE;
	if (bActive)
	{
		sSkin.w = nBackgroundW;
		sSkin.h = nBackgroundH;
		sFrame.bgRect = Rect(0,0,sSkin.w,sSkin.h);
		ImportSkinGeometry();
		ImportTransparency();
	}
	return TRUE;
}

static BOOL PrefersAlternate(INT width, INT height)
{
	if (bLockOrientation || !ScaleCanRotate() || width <= 0 || height <= 0) return FALSE;
	// A 10% lead on the other axis. At either boundary keep the current face.
	return nBackgroundW > nBackgroundH ? ((ScaleInt64) 10) * height > ((ScaleInt64) 11) * width
	                                  : ((ScaleInt64) 10) * width > ((ScaleInt64) 11) * height;
}

#ifdef _WIN32
// The face of a maximized window was turned: give the window the size of that
// face for its return from maximized. The size of the other one would turn the
// face back, or stretch it.
static VOID TurnRestoredSize(VOID)
{
	WINDOWPLACEMENT place;
	RECT bounds, rect;
	LPRECT normal = &place.rcNormalPosition;
	INT width, height;

	place.length = sizeof(place);
	if (!GetWindowPlacement(hWnd,&place)) return;
	rect.left = rect.top = 0;
	rect.right = bActive ? ScaleMulDiv(nBackgroundW,sZoomX.mul,sZoomX.div) : (INT) nBackgroundW;
	rect.bottom = bActive ? ScaleMulDiv(nBackgroundH,sZoomY.mul,sZoomY.div) : (INT) nBackgroundH;
	height = WrappedMenuHeight(rect.right);
	AdjustScaleWindowRect(&rect,(DWORD) GetWindowLongPtr(hWnd,GWL_STYLE),GetMenu(hWnd) != NULL);
	width = rect.right - rect.left;
	height += rect.bottom - rect.top;
	if (MonitorBounds(&bounds))
	{
		normal->left = MaxInt(bounds.left,MinInt(normal->left,bounds.right - width));
		normal->top = MaxInt(bounds.top,MinInt(normal->top,bounds.bottom - height));
	}
	normal->right = normal->left + width;
	normal->bottom = normal->top + height;
	place.flags = 0;
	place.showCmd = SW_SHOWMAXIMIZED;
	bProgramResize = TRUE;
	SetWindowPlacement(hWnd,&place);
	bProgramResize = FALSE;
	return;
}
#endif

BOOL ScaleRotateCalculator(void)
{
	BOOL changed;
	ScaleRatio zoom;
#ifdef _WIN32
	BOOL maximized;
#endif
	if (!ScaleCanRotate()) return FALSE;
#ifdef _WIN32
	if (IsIconic(hWnd))
	{
		bProgramResize = TRUE;
		ShowWindow(hWnd,SW_RESTORE);
		bProgramResize = FALSE;
	}
	maximized = IsZoomed(hWnd) != 0;		// the window stays so, the face turns in it
#endif
	EnterCriticalSection(&csGDILock);
	changed = SwitchFace();
	if (changed && bActive)
	{
		zoom = rotationZoom.mul ? rotationZoom :
		       (ScaleRatioCmp(sZoomX,sZoomY) <= 0 ? sZoomX : sZoomY);
		sZoomX = sZoomY = zoom;
		rotationZoom.mul = 0;
		if (FitFaceZoom(FALSE)) rotationZoom = zoom;
	}
#ifdef _WIN32
	if (changed && maximized)
	{
		TurnRestoredSize();
	}
#endif
	if (changed && bActive)
	{
		ScaleResizeWindow();
		SaveZoom();
	}
	LeaveCriticalSection(&csGDILock);
	return changed;
}

VOID ScaleOnEnterSizeMove(void)
{
	RECT rectClient;

	if (!bActive) return;
	trackOrientationDrag = !bLockOrientation && ScaleCanRotate() && GetWindowRect(hWnd,&dragStartWindow) &&
	                       GetCursorPos(&dragStartPointer);
	pointerMoved = FALSE;
	GetClientRect(hWnd,&rectClient);
	bDragLock = bLockProportions;
	SizeStart(rectClient.right,rectClient.bottom);
	return;
}

VOID ScaleOnExitSizeMove(void)
{
	if (!bActive) return;
	bUserSizing = trackOrientationDrag = FALSE;
	if (bDragRegion)
	{
		bDragRegion = FALSE;
		hRgn = ScaleCreateRegion();
		if (hRgn != NULL) SetWindowRgn(hWnd,hRgn,TRUE);
	}
	SaveZoom();								// the zoom the drag ended at, for the next run
	return;
}

// WM_SIZING: the frame follows the mouse, the client area the rules of the Style section
BOOL ScaleOnSizing(UINT uEdge,LPRECT lprcRect)
{
	ScaleSettings set;
	ScaleRatio rx, ry;
	ScaleWinRect wr;
	RECT rect;
	INT sourceW = nBackgroundW, sourceH = nBackgroundH;
	INT reqWidth, reqHeight, nFrameWidth, nFrameHeight, nWidth, nHeight, nDrive, hEdge, vEdge;

	if (!bActive || bFixedDpi) return FALSE;
	bZoomLevel = FALSE;
	bUserSizing = TRUE;
	rotationZoom.mul = 0;
	GetClientRect(hWnd,&rect);
	sZoomX = ScaleRatioMake(rect.right,nBackgroundW);
	sZoomY = ScaleRatioMake(rect.bottom,nBackgroundH);

	if (hRgn != NULL)							// the region would clip the window while its size is dragged
	{
		SetWindowRgn(hWnd,NULL,FALSE);
		hRgn = NULL;
		bDragRegion = TRUE;
	}

	set.allow = 1;
	set.lockProportions = bLockProportions;
	set.smoothScreen = bScaleScreenSmoothly;
	set.snapToInteger = bSnapToInteger;
	if (ContinuousFaceZoom())
	{
		set.smoothScreen = TRUE;
		set.snapToInteger = FALSE;
	}
	if (GetKeyState(VK_CONTROL) < 0) set.lockProportions = !set.lockProportions;
	if (set.lockProportions != bDragLock)		// the setting changed during the drag: begin anew
	{
		bDragLock = set.lockProportions;
		GetClientRect(hWnd,&rect);
		SizeStart(rect.right,rect.bottom);
	}

	// the size of the window frame
	rect.left = rect.top = 0;
	rect.right = rect.bottom = 1;
	AdjustScaleWindowRect(&rect,(DWORD) GetWindowLongPtr(hWnd,GWL_STYLE),GetMenu(hWnd) != NULL);
	nFrameWidth = rect.right - rect.left - 1;
	nFrameHeight = rect.bottom - rect.top - 1;

	// the dragged edges
	switch (uEdge)
	{
	case WMSZ_LEFT:       hEdge = SCALE_EDGE_LOW;  vEdge = SCALE_EDGE_NONE; break;
	case WMSZ_RIGHT:      hEdge = SCALE_EDGE_HIGH; vEdge = SCALE_EDGE_NONE; break;
	case WMSZ_TOP:        hEdge = SCALE_EDGE_NONE; vEdge = SCALE_EDGE_LOW;  break;
	case WMSZ_BOTTOM:     hEdge = SCALE_EDGE_NONE; vEdge = SCALE_EDGE_HIGH; break;
	case WMSZ_TOPLEFT:    hEdge = SCALE_EDGE_LOW;  vEdge = SCALE_EDGE_LOW;  break;
	case WMSZ_TOPRIGHT:   hEdge = SCALE_EDGE_HIGH; vEdge = SCALE_EDGE_LOW;  break;
	case WMSZ_BOTTOMLEFT: hEdge = SCALE_EDGE_LOW;  vEdge = SCALE_EDGE_HIGH; break;
	default:              hEdge = SCALE_EDGE_HIGH; vEdge = SCALE_EDGE_HIGH; break;
	}

	// USER32 may add each mouse delta to the rectangle we constrained on
	// the last WM_SIZING. Keep the unconstrained gesture for a paired skin.
	// Borderless grip drags already supply this rectangle themselves.
	if (trackOrientationDrag && !bGripDrag)
	{
		POINT pointer;
		if (GetCursorPos(&pointer))
		{
			pointerMoved = pointerMoved || pointer.x != dragStartPointer.x || pointer.y != dragStartPointer.y;
			if (pointerMoved)
			{
				INT horizontal = hEdge == SCALE_EDGE_LOW ? dragStartWindow.left : dragStartWindow.right;
				INT vertical = vEdge == SCALE_EDGE_LOW ? dragStartWindow.top : dragStartWindow.bottom;
				INT offsetX = horizontal - dragStartPointer.x;
				INT offsetY = vertical - dragStartPointer.y;
				// A system-menu Size command can begin with the pointer away
				// from the edge. Once it moves, the pointer is the dragged edge.
				if (abs(offsetX) > nFrameWidth) offsetX = 0;
				if (abs(offsetY) > nFrameHeight) offsetY = 0;
				*lprcRect = dragStartWindow;
				if (hEdge == SCALE_EDGE_LOW) lprcRect->left = pointer.x + offsetX;
				if (hEdge == SCALE_EDGE_HIGH) lprcRect->right = pointer.x + offsetX;
				if (vEdge == SCALE_EDGE_LOW) lprcRect->top = pointer.y + offsetY;
				if (vEdge == SCALE_EDGE_HIGH) lprcRect->bottom = pointer.y + offsetY;
			}
		}
	}

	// a side: that axis follows the mouse; a corner: the axis that moved further
	nDrive = hEdge == SCALE_EDGE_NONE ? 1 : (vEdge == SCALE_EDGE_NONE ? 0 : -1);
	reqWidth = MaxInt(1,lprcRect->right - lprcRect->left - nFrameWidth);
	reqHeight = lprcRect->bottom - lprcRect->top - nFrameHeight - WrappedMenuHeight(reqWidth);
	// Constrain the proposal using the requested orientation. Install it
	// in WM_SIZE, once Windows commits the actual client dimensions.
	if (PrefersAlternate(reqWidth,reqHeight)) FaceAlternateSize(&sourceW,&sourceH);
	if (sFrame.face != NULL && !ContinuousFaceZoom())
	{
		FaceZoomRange range = GetFaceZoomRange(sourceW,sourceH);
		if (sFrame.term)
		{
			ScaleSnapFaceStep(&sSize.snapX,range.step,range.max);
			ScaleSnapFaceStep(&sSize.snapY,range.step,range.max);
		}
		else
		{
			ScaleSnapFace(&sSize.snapX,range.units,range.max);
			ScaleSnapFace(&sSize.snapY,range.units,range.max);
		}
	}

	ScaleSizeFit(&set,&sSize,sourceW,sourceH,reqWidth,reqHeight,
				 nDrive,&rx,&ry,&nWidth,&nHeight);

	wr.left = lprcRect->left;
	wr.top = lprcRect->top;
	wr.right = lprcRect->right;
	wr.bottom = lprcRect->bottom;
	ScalePlaceDragged(&wr,hEdge,vEdge,nFrameWidth,nFrameHeight + WrappedMenuHeight(nWidth),nWidth,nHeight);
	lprcRect->left = wr.left;
	lprcRect->top = wr.top;
	lprcRect->right = wr.right;
	lprcRect->bottom = wr.bottom;
	return TRUE;
}

// Photo zoom is measured in physical LCD dots. A fixed face has an authored
// client size at 96 DPI. Only the freely resizable face uses linear outer scaling.
BOOL ScaleDpiSize(UINT dpi, SIZE *size)
{
	RECT client;
	INT width;

	if (!hMainDC || (bAllowScaling && FaceSkinActive()) || !GetClientRect(hWnd,&client)) return FALSE;
	if (FaceSkinActive())
	{
		client.right = ScaleMulDiv(nBackgroundW,dpi,96);
		client.bottom = ScaleMulDiv(nBackgroundH,dpi,96);
	}
	width = client.right;
	AdjustScaleRectForDpi(&client,(DWORD) GetWindowLongPtr(hWnd,GWL_STYLE),GetMenu(hWnd) != NULL,dpi);
	size->cx = client.right - client.left;
	size->cy = client.bottom - client.top + WrappedMenuHeight(width);
	return TRUE;
}

BOOL ScaleOnDpiChanged(UINT dpi, const RECT *suggested)
{
	RECT client;
	SIZE size;
	BOOL preserve, adaptive;

	if (bProgramResize || !suggested || !dpi) return FALSE;
	preserve = ScaleDpiSize(dpi,&size);
	if (preserve)
	{
		GetClientRect(hWnd,&client);
		if (!bAllowScaling && sFrame.term == NULL && FaceSkinActive())
		{
			// Switch only the display renderer. The running ROM and parsed KML stay loaded.
			EnterCriticalSection(&csGDILock);
			if (dpi == 96 && bFixedDpi)
			{
				ScaleKmlStop();
				if (hRgn) { SetWindowRgn(hWnd,NULL,FALSE); hRgn = NULL; }
			}
			else if (!bActive && dpi != 96) StartScale(NULL,0,0,dpi);
			LeaveCriticalSection(&csGDILock);
			client.right = ScaleMulDiv(nBackgroundW,dpi,96);
			client.bottom = ScaleMulDiv(nBackgroundH,dpi,96);
		}
	}
	else
	{
		size.cx = suggested->right - suggested->left;
		size.cy = suggested->bottom - suggested->top;
	}
	adaptive = bActive && sFrame.face != NULL;
	SetWindowPos(hWnd,NULL,suggested->left,suggested->top,size.cx,size.cy,SWP_NOZORDER | SWP_NOACTIVATE);
	if (preserve)
	{
		RECT actual;
		GetClientRect(hWnd,&actual);
		if (client.right != actual.right || client.bottom != actual.bottom)
			SetWindowPos(hWnd,NULL,0,0,size.cx + client.right - actual.right,size.cy + client.bottom - actual.bottom,
			             SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
	}
	if (adaptive)
	{
		// WM_SIZE has rendered the new client. Use it for zoom navigation and hit testing.
		sZoomX = sScaleX;
		sZoomY = sScaleY;
		if (hRgn != NULL)
		{
			HRGN region = ScaleCreateRegion();
			if (region != NULL)
			{
				if (SetWindowRgn(hWnd,region,TRUE)) hRgn = region;
				else DeleteObject(region);
			}
		}
	}
	return TRUE;
}

// Content coordinates are shared by painting, live LCD updates and input.
static RECT clientFace;

RECT ScaleClientFace(void)
{
	return clientFace;
}

VOID ScaleClientSize(int width,int height,BOOL maximized)
{
	int w = width, h = height;
	int wasOffset = clientFace.left || clientFace.top;
	if (!hWnd || width <= 0 || height <= 0) return;
	EnterCriticalSection(&csGDILock);
	if (maximized && nBackgroundW && nBackgroundH)
	{
		if (bActive)
		{
			// Snap applies to a drag. Maximize fits the available work area.
			ScaleSettings set = {1,bLockProportions,1,0};
			ScaleRatio rx, ry;
			int drive = (ScaleInt64)width * nBackgroundH <= (ScaleInt64)height * nBackgroundW ? 0 : 1;
			SizeStart(width,height);
			ScaleSizeFit(&set,&sSize,nBackgroundW,nBackgroundH,width,height,drive,&rx,&ry,&w,&h);
			w = MinInt(width,w);
			h = MinInt(height,h);
		}
		else
		{
			w = nBackgroundW;
			h = nBackgroundH;
		}
	}
	clientFace.left = (width - w) / 2;
	clientFace.top = (height - h) / 2;
	clientFace.right = clientFace.left + w;
	clientFace.bottom = clientFace.top + h;
	if (hWindowDC && (maximized || wasOffset))
	{
		SetWindowOrgEx(hWindowDC,(bActive ? 0 : (int)nBackgroundX) - clientFace.left,
		               (bActive ? 0 : (int)nBackgroundY) - clientFace.top,NULL);
	}
	if (maximized && bActive && nBackgroundW && nBackgroundH)
	{
		sScaleX = ScaleRatioMake(w,nBackgroundW);
		sScaleY = ScaleRatioMake(h,nBackgroundH);
		if (SetBackBuffer(w,h)) Relayout();
	}
	else ScaleOnSize(w,h);
	LeaveCriticalSection(&csGDILock);
	if (maximized || wasOffset) InvalidateRect(hWnd,NULL,FALSE);
}

BOOL ScaleRefreshMaximized(void)
{
	RECT client;
	if (!(GetWindowLongPtr(hWnd,GWL_STYLE) & WS_MAXIMIZE) || !GetClientRect(hWnd,&client)) return FALSE;
	ScaleClientSize(client.right,client.bottom,TRUE);
	return TRUE;
}

// WM_SIZE: the scale is whatever the window became.  A size the program
// itself gave the window is not reported here: the scale is set by then.
VOID ScaleOnSize(int nWidth,int nHeight)
{
	if (!bActive || bProgramResize || nWidth <= 0 || nHeight <= 0) return;
	EnterCriticalSection(&csGDILock);
	{
		BOOL changed = PrefersAlternate(nWidth,nHeight) && SwitchFace();
		sScaleX = ScaleRatioMake(nWidth,nBackgroundW);
		sScaleY = ScaleRatioMake(nHeight,nBackgroundH);
		if (changed && bUserSizing) SizeStart(nWidth,nHeight);
		if ((bUserSizing || changed) && !bZoomLevel)
		{
			sZoomX = sScaleX;
			sZoomY = sScaleY;
		}
		if (SetBackBuffer(nWidth,nHeight)) Relayout();
	}
	LeaveCriticalSection(&csGDILock);
	InvalidateRect(hWnd,NULL,FALSE);
	return;
}

// Use the monitor work area when maximized and the skin minimum when sizing.
VOID ScaleOnGetMinMaxInfo(LPMINMAXINFO lpmmi)
{
	RECT rect;
	DWORD dwStyle;
	INT nMinWidth, nMinHeight, nFrameWidth, nFrameHeight;

	if (!hWnd) return;
	dwStyle = (DWORD) GetWindowLongPtr(hWnd,GWL_STYLE);
	if (!(dwStyle & WS_CAPTION) && GetMenu(hWnd) == NULL)
	{
		// A borderless calculator is still a desktop window. Respect the
		// taskbar when maximizing it, including in fixed-size mode.
		MONITORINFO monitor;
		monitor.cbSize = sizeof(monitor);
		if (GetMonitorInfo(MonitorFromWindow(hWnd,MONITOR_DEFAULTTONEAREST),&monitor))
		{
			lpmmi->ptMaxSize.x = monitor.rcWork.right - monitor.rcWork.left;
			lpmmi->ptMaxSize.y = monitor.rcWork.bottom - monitor.rcWork.top;
			lpmmi->ptMaxPosition.x = monitor.rcWork.left - monitor.rcMonitor.left;
			lpmmi->ptMaxPosition.y = monitor.rcWork.top - monitor.rcMonitor.top;
		}
	}
	if (!bActive) return;
	ScaleSizeLimit(nBackgroundW,nBackgroundH,&nMinWidth,&nMinHeight);

	// the size of the window frame
	rect.left = rect.top = 0;
	rect.right = rect.bottom = 1;
	AdjustScaleWindowRect(&rect,dwStyle,GetMenu(hWnd) != NULL);
	nFrameWidth = rect.right - rect.left - 1;
	nFrameHeight = rect.bottom - rect.top - 1;

	lpmmi->ptMinTrackSize.x = nMinWidth + nFrameWidth;
	// This minimum applies at every width. WM_SIZING accounts for the
	// actual menu rows at the proposed width.
	lpmmi->ptMinTrackSize.y = nMinHeight + nFrameHeight;
	return;
}

//################
//#
//#    The Settings dialog
//#
//################

#ifdef _WIN32
BOOL ScaleTerminalDosKeyboard(void)
{
	return sFrame.term != NULL && terminalDos;
}

int ScaleTerminalHintAt(int x, int y)
{
	int hit = 0;

	EnterCriticalSection(&csGDILock);
	if (sFrame.term && sFrame.face)
	{
		int hint;
		for (hint = 1; hint <= 12; ++hint)
		{
			ScaleRect r = FaceHintBounds(sFrame.face,hint);
			if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h)
			{
				hit = hint;
				break;
			}
		}
	}
	LeaveCriticalSection(&csGDILock);
	return hit;
}

void ScaleTerminalHintPress(int hint)
{
	EnterCriticalSection(&csGDILock);
	if (sFrame.term && sFrame.face)
	{
		int dirty = hint ? hint : sFrame.face->hintPressed;
		sFrame.face->hintPressed = hint;
		if (dirty)
		{
			ScaleRect r = FaceHintBounds(sFrame.face,dirty);
			RECT rc = {r.x,r.y,r.x + r.w,r.y + r.h};
			UpdateWindowRect(&rc);
		}
	}
	LeaveCriticalSection(&csGDILock);
}

/* This is also used for the borderless window's View context menu. */
void ScaleTerminalMenu(HMENU menu)
{
	static const LPCTSTR keyboards[] = {_T("Full"),_T("Partially collapsed"),_T("Collapsed")};
	static const LPCTSTR orders[] = {_T("Internal display first"),_T("TCP/IP displays first"),_T("Internal display off")};
	HMENU view = NULL, main, sizes, keyboard, font, order;
	MENUITEMINFO item = {0};
	int menuIndex;

	if (GetMenuItemID(menu,0) == ID_VIEW_SCRIPT) view = menu;
	for (menuIndex = 0; !view && menuIndex < GetMenuItemCount(menu); ++menuIndex)
	{
		HMENU popup = GetSubMenu(menu,menuIndex);
		if (popup && GetMenuItemID(popup,0) == ID_VIEW_SCRIPT) view = popup;
	}
	if (!view) return;
	DeleteMenu(view,ID_TERMINAL_MENU,MF_BYCOMMAND);
	DeleteMenu(view,ID_TERMINAL_INTERNAL,MF_BYCOMMAND);
	if (!sFrame.term) return;

	main = CreatePopupMenu();
	sizes = CreatePopupMenu();
	keyboard = CreatePopupMenu();
	font = CreatePopupMenu();
	order = CreatePopupMenu();
	{
		UINT i;
		for (i = 0; i < ARRAYSIZEOF(terminalSizes); ++i)
			AppendMenu(sizes,MF_STRING,ID_TERMINAL_SIZE + i,terminalSizes[i].label);
	}
	{
		UINT i;
		for (i = 0; i < ARRAYSIZEOF(keyboards); ++i)
			AppendMenu(keyboard,MF_STRING | (!FaceTerminalKeyboardAvailable((int) i) ? MF_GRAYED : 0),
			           ID_TERMINAL_KEYBOARD + i,keyboards[i]);
	}
	{
		UINT i;
		for (i = 0; i < ARRAYSIZEOF(terminalFonts); ++i)
			AppendMenu(font,MF_STRING,ID_TERMINAL_FONT + terminalFonts[i].font,terminalFonts[i].label);
	}
	{
		UINT i;
		for (i = 0; i < ARRAYSIZEOF(terminalFonts); ++i)
			if (terminalFonts[i].font == sFrame.termStyle.font)
				CheckMenuRadioItem(font,0,ARRAYSIZEOF(terminalFonts) - 1,i,MF_BYPOSITION);
	}
	{
		UINT i;
		for (i = 0; i < ARRAYSIZEOF(orders); ++i)
			AppendMenu(order,MF_STRING,ID_TERMINAL_ORDER + i,orders[i]);
	}

	{
		UINT i;
		for (i = 0; i < ARRAYSIZEOF(terminalSizes); ++i)
			if (terminalCols == terminalSizes[i].cols && terminalRows == terminalSizes[i].rows)
				CheckMenuRadioItem(sizes,ID_TERMINAL_SIZE,ID_TERMINAL_SIZE + ARRAYSIZEOF(terminalSizes) - 1,
				                   ID_TERMINAL_SIZE + i,MF_BYCOMMAND);
	}
	CheckMenuRadioItem(keyboard,ID_TERMINAL_KEYBOARD,ID_TERMINAL_KEYBOARD + 2,
	                   ID_TERMINAL_KEYBOARD + terminalKeyboard,MF_BYCOMMAND);
	CheckMenuRadioItem(order,ID_TERMINAL_ORDER,ID_TERMINAL_ORDER + 2,
	                   ID_TERMINAL_ORDER + (terminalOrder ? terminalOrder - 1 : 2),MF_BYCOMMAND);

	AppendMenu(main,MF_POPUP,(UINT_PTR) sizes,_T("Screen size"));
	AppendMenu(main,MF_POPUP,(UINT_PTR) keyboard,_T("Keyboard"));
	AppendMenu(main,MF_STRING | (sFrame.termStyle.hints ? MF_CHECKED : 0) |
	           (!terminalDos || !sFrame.termStyle.hintHeight ? MF_GRAYED : 0),ID_TERMINAL_HINTS,_T("Show key hints"));
	AppendMenu(main,MF_STRING | (terminalDos ? MF_CHECKED : 0),ID_TERMINAL_DOS,_T("Emu71/DOS keyboard"));
	AppendMenu(main,MF_POPUP,(UINT_PTR) font,_T("Font"));
	AppendMenu(main,MF_POPUP,(UINT_PTR) order,_T("HP-IL display order"));

	item.cbSize = sizeof(item);
	item.fMask = MIIM_ID | MIIM_SUBMENU | MIIM_STRING;
	item.wID = ID_TERMINAL_MENU;
	item.hSubMenu = main;
	item.dwTypeData = _T("Large Screen");
	// the internal screen of the HP-71B, the line of its own under the loop display
	AppendMenu(view,MF_STRING | (terminalInternal ? MF_CHECKED : 0),ID_TERMINAL_INTERNAL,_T("Show &Internal Screen"));
	if (!InsertMenuItem(view,GetMenuItemCount(view),TRUE,&item)) DestroyMenu(main);
}

BOOL ScaleTerminalCommand(UINT id)
{
	int cols = terminalCols, rows = terminalRows, keyboard = terminalKeyboard;
	BOOL dos = terminalDos, showHints = terminalHints;
	BOOL screenSizeCommand, gridChanged, videoModeChanged, keyboardChanged, hints, hintsChanged;
	RECT client;

	if (!sFrame.term) return FALSE;
	if (id >= ID_TERMINAL_SIZE && id < ID_TERMINAL_SIZE + ARRAYSIZEOF(terminalSizes))
	{
		cols = terminalSizes[id - ID_TERMINAL_SIZE].cols;
		rows = terminalSizes[id - ID_TERMINAL_SIZE].rows;
	}
	else if (id >= ID_TERMINAL_KEYBOARD && id <= ID_TERMINAL_KEYBOARD + 2)
	{
		keyboard = id - ID_TERMINAL_KEYBOARD;
		if (!FaceTerminalKeyboardAvailable(keyboard)) return TRUE;
	}
	else if (id == ID_TERMINAL_HINTS)
	{
		if (!dos || !sFrame.termStyle.hintHeight) return TRUE;
		showHints = !showHints;
	}
	else if (id == ID_TERMINAL_DOS)
	{
		dos = !dos;
	}
	else if (id == ID_TERMINAL_INTERNAL)
	{
		// the loop display gives its last row up or takes it back, as the screen of the PC has
		// it in Emu71/DOS; the window shows the screen at once
		terminalInternal = !terminalInternal;
		WriteSettingsInt(terminalSection,_T("InternalScreen"),terminalInternal);
		HpilVideoShowInternalScreen(terminalInternal);
		HpilVideoMessage();
		return TRUE;
	}
	else if (id >= ID_TERMINAL_FONT && id < ID_TERMINAL_FONT + TERMINAL_FONT_COUNT)
	{
		int font = id - ID_TERMINAL_FONT;
		TCHAR path[MAX_PATH] = {0};
		if (font == TERMINAL_CUSTOM)
		{
			OPENFILENAME file = {0};
			file.lStructSize = sizeof(file);
			file.hwndOwner = hWnd;
			file.lpstrTitle = _T("Choose a monospace font");
			file.lpstrFilter = _T("Scalable fonts (*.ttf;*.otf)\0*.ttf;*.otf\0");
			file.lpstrFile = path;
			file.nMaxFile = ARRAYSIZEOF(path);
			file.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
			if (!GetOpenFileName(&file)) return TRUE;
		}
		if (!LoadTerminalFont(font,path))
		{
			InfoMessage(_T("Emu71+ could not open that scalable font."));
			return TRUE;
		}
		if (font == TERMINAL_CUSTOM) WriteSettingsString(terminalSection,_T("FontFile"),path);
		WriteSettingsInt(terminalSection,_T("Font"),font);
		GetClientRect(hWnd,&client);
		PresentRect(&client);
		return TRUE;
	}
	else if (id >= ID_TERMINAL_ORDER && id <= ID_TERMINAL_ORDER + 2)
	{
		terminalOrder = (id - ID_TERMINAL_ORDER + 1) % 3;
		HpilVideoOrder(terminalOrder);
		WriteSettingsInt(terminalSection,_T("DisplayOrder"),terminalOrder);
		return TRUE;
	}
	else return FALSE;

	screenSizeCommand = id >= ID_TERMINAL_SIZE && id < ID_TERMINAL_SIZE + ARRAYSIZEOF(terminalSizes);
	gridChanged = cols != terminalCols || rows != terminalRows;
	videoModeChanged = screenSizeCommand && (cols != sVideo.cols || rows - (terminalInternal && rows > 1) != sVideo.rows - sVideo.lcdRows);
	keyboardChanged = keyboard != terminalKeyboard;
	hints = dos && showHints && sFrame.termStyle.hintHeight;
	hintsChanged = hints != sFrame.termStyle.hints;

	if (gridChanged || videoModeChanged || keyboardChanged || hintsChanged)
	{
		BOOL changed;
		EnterCriticalSection(&csGDILock);
		changed = FaceTerminalFrame(&sFrame.face,cols,rows,keyboard,hints);
		if (changed)
		{
			terminalKeyboard = keyboard;
			sFrame.termStyle.hints = hints;
			if (gridChanged || videoModeChanged)
			{
				terminalCols = cols;
				terminalRows = rows;
				HpilVideoSize(cols,rows);
				HpilVideoSnapshot(&sVideo);
			}
			sSkin.w = (int) nBackgroundW;
			sSkin.h = (int) nBackgroundH;
		}
		LeaveCriticalSection(&csGDILock);
		if (!changed) return TRUE;
		if (gridChanged) WriteSettingsInt(terminalSection,_T("Size"),id - ID_TERMINAL_SIZE);
		if (keyboardChanged) WriteSettingsInt(terminalSection,_T("Keyboard"),keyboard);
		FitFaceZoom(!hintsChanged && !ContinuousFaceZoom());
		ScaleResizeWindow();
		SaveZoom();
	}
	if (dos != terminalDos) WriteSettingsInt(terminalSection,_T("DosKeyboard"),dos);
	if (showHints != terminalHints) WriteSettingsInt(terminalSection,_T("Hints"),showHints);
	terminalDos = dos;
	terminalHints = showHints;
	return TRUE;
}
#endif

BOOL ScaleSettingsChanged(void)
{
	BOOL bScale = (bAllowScaling || sFrame.term != NULL) && hMainDC != NULL;	// a skin is shown: the mode may have changed

	if (hMainDC != NULL && bScale != (bActive && !bFixedDpi))
	{
		// load the script again, the emulator paused meanwhile
		if (nState != SM_RUN) return TRUE;
		SwitchToState(SM_INVALID);
		if (!InitKML(szCurrentKml,TRUE))
		{
			bAllowScaling = !bScale;
			// The old skin survives a file-open failure. A later failure
			// leaves the worker paused for the script chooser or Save.
			if (hMainDC == NULL) return FALSE;
		}
		if (pbyRom) SwitchToState(SM_RUN);
		return TRUE;
	}
	ScaleResizeWindow();						// the other settings: the layout may have changed
	return TRUE;
}

//################
//#
//#    Zoom levels
//#
//################

INT ScaleZoomLevels(void)
{
	INT nZoomX, nZoomY;

	if (ContinuousFaceZoom()) return 0;
	if (sFrame.face != NULL)
	{
		FaceZoomRange range = GetFaceZoomRange(nBackgroundW,nBackgroundH);
		return range.fractions + range.whole;
	}
	PreferredZoom(&nZoomX,&nZoomY);
	return ScaleZoomCount(nZoomX,nZoomY,(INT) nBackgroundW,(INT) nBackgroundH);
}

static ScaleRatio FaceZoomRatio(INT i, const FaceZoomRange *range)
{
	if (i < range->fractions)
		return ScaleZoomLevel(sFrame.lcd.zoomX,sFrame.lcd.zoomY,nBackgroundW,nBackgroundH,i);
	return ScaleRatioMake((i - range->fractions + range->first) * range->step.mul,range->step.div);
}

ScaleRatio ScaleZoomRatio(INT i)
{
	INT nZoomX, nZoomY;

	if (sFrame.face != NULL)
	{
		FaceZoomRange range = GetFaceZoomRange(nBackgroundW,nBackgroundH);
		return FaceZoomRatio(i,&range);
	}
	PreferredZoom(&nZoomX,&nZoomY);
	return ScaleZoomLevel(nZoomX,nZoomY,(INT) nBackgroundW,(INT) nBackgroundH,i);
}

// The name of level i for a menu, at most 15 characters: 1/4x, 3/4x, 1x, 2x
static VOID ZoomName(ScaleRatio r,LPTSTR szName)
{
	LPTSTR p;

	if (sFrame.term && !ContinuousFaceZoom())
	{
		ScaleRatio native = sFrame.face->bitmapZoom;
		r = ScaleRatioMake(r.mul * native.div,r.div * native.mul);
	}
	else if (sFrame.face != NULL) r = ScaleRatioMake(r.mul * FaceZoomUnits(),r.div);
	p = szName + PutNumber(szName,r.mul);

	if (r.div > 1)
	{
		*p++ = _T('/');
		p += PutNumber(p,r.div);
	}
	*p++ = _T('x');
	*p = 0;
}

VOID ScaleZoomName(INT i,LPTSTR szName)
{
	ZoomName(ScaleZoomRatio(i),szName);
}

static INT FaceZoomAt(const FaceZoomRange *range)
{
	INT i, nearest = -1, distance = 3;
	INT w = ScaleMulDiv(nBackgroundW,sZoomX.mul,sZoomX.div);
	INT h = ScaleMulDiv(nBackgroundH,sZoomY.mul,sZoomY.div);

	for (i = 0; i < range->fractions + range->whole; ++i)
	{
		ScaleRatio r = FaceZoomRatio(i,range);
		INT dx = abs(ScaleMulDiv(nBackgroundW,r.mul,r.div) - w);
		INT dy = abs(ScaleMulDiv(nBackgroundH,r.mul,r.div) - h);

		if (ScaleRatioCmp(r,sZoomX) == 0 && ScaleRatioCmp(r,sZoomY) == 0) return i;
		if (dx <= 1 && dy <= 1 && dx + dy < distance)
		{
			nearest = i;
			distance = dx + dy;
		}
	}
	return nearest;
}

// The menu follows the last command or drag, even when Windows constrains
// the physical window or sends another size notification.
INT ScaleZoomAt(void)
{
	INT nZoomX, nZoomY;

	if (ContinuousFaceZoom()) return -1;
	if (sFrame.face != NULL)
	{
		FaceZoomRange range = GetFaceZoomRange(nBackgroundW,nBackgroundH);
		return FaceZoomAt(&range);
	}
	PreferredZoom(&nZoomX,&nZoomY);
	return ScaleZoomIndex(nZoomX,nZoomY,(INT) nBackgroundW,(INT) nBackgroundH,sZoomX,sZoomY);
}

static VOID ApplyZoom(ScaleRatio ratio)
{
	rotationZoom.mul = 0;
	sZoomX = sZoomY = ratio;
	bZoomLevel = TRUE;
	ScaleResizeWindow();
	SaveZoom();
}

VOID ScaleZoomTo(INT i)
{
	if (!bActive || bFixedDpi || i < 0 || i >= ScaleZoomLevels()) return;
	ApplyZoom(ScaleZoomRatio(i));
}

static INT ContinuousZoomPixels(void)
{
	ScaleRatio scale = nBackgroundW >= nBackgroundH ? sZoomX : sZoomY;
	return ScaleMulDiv(FaceZoomPixels(),scale.mul,scale.div);
}

static INT ClampContinuousZoom(INT pixels)
{
	ScaleFaceViewport view;
	INT units = FaceZoomPixels();
	INT min = ScaleFaceMinZoom(nBackgroundW,nBackgroundH,units);
	INT max = FaceViewport(&view) ? ScaleFaceMaxZoom(nBackgroundW,nBackgroundH,units,&view) : SCALE_MAX_SIDE;
	return MaxInt(min,MinInt(max,pixels));
}

#ifdef _WIN32
static VOID CurrentZoomPercent(LPTSTR text)
{
	INT tenths = ScaleMulDiv(ContinuousZoomPixels(),1000 * FaceZoomUnits(),FaceZoomPixels());
	wsprintf(text,_T("%d.%d"),tenths / 10,tenths % 10);
}

static INT_PTR CALLBACK ZoomPercentDialog(HWND dialog, UINT msg, WPARAM wParam, LPARAM lParam)
{
	TCHAR text[32], current[16], *end;
	double percent;
	(void) lParam;

	if (msg == WM_INITDIALOG)
	{
		CurrentZoomPercent(text);
		SetDlgItemText(dialog,IDC_TERMINAL_ZOOM_PERCENT,text);
		SendDlgItemMessage(dialog,IDC_TERMINAL_ZOOM_PERCENT,EM_SETLIMITTEXT,ARRAYSIZEOF(text) - 1,0);
		return TRUE;
	}
	if (msg != WM_COMMAND) return FALSE;
	switch (LOWORD(wParam))
	{
	case IDOK:
		GetDlgItemText(dialog,IDC_TERMINAL_ZOOM_PERCENT,text,ARRAYSIZEOF(text));
		percent = _tcstod(text,&end);
		if (*end || !(percent > 0 && percent <= 1000000))
		{
			MessageBeep(MB_ICONWARNING);
			return TRUE;
		}
		CurrentZoomPercent(current);
		EndDialog(dialog,lstrcmp(text,current) ? ClampContinuousZoom(
			(INT) (FaceZoomPixels() * percent / (100.0 * FaceZoomUnits()) + 0.5)) : 0);
		return TRUE;
	case IDCANCEL:
		EndDialog(dialog,0);
		return TRUE;
	}
	return FALSE;
}
#endif

VOID ScaleZoomPercent(void)
{
#ifdef _WIN32
	if (bActive && ContinuousFaceZoom())
	{
		INT_PTR pixels = DialogBox(hApp,MAKEINTRESOURCE(IDD_TERMINAL_ZOOM),hWnd,ZoomPercentDialog);
		if (pixels > 0) ApplyZoom(ScaleRatioMake((INT) pixels,FaceZoomPixels()));
	}
#endif
}

VOID ScaleZoomDefault(void)
{
	rotationZoom.mul = 0;
	if (bActive && !bFixedDpi && (sFrame.face != NULL ? FitFaceZoom(TRUE) : FitToWorkArea(TRUE)))
	{
		ScaleResizeWindow();
		SaveZoom();
	}
}

// The level Zoom In (1) or Zoom Out (-1) goes to from the window: the next
// one from the level it is at, else the next one beyond its scale.  -1 when
// there is none: the largest level for Zoom In, the smallest for Zoom Out
static INT FaceZoomNext(const FaceZoomRange *range, INT nDirection)
{
	INT count = range->fractions + range->whole, i = FaceZoomAt(range);
	BOOL in = nDirection > 0;
	ScaleRatio edge = (ScaleRatioCmp(sZoomX,sZoomY) > 0) == in ? sZoomX : sZoomY;

	if (i >= 0)
	{
		i += in ? 1 : -1;
		return i >= 0 && i < count ? i : -1;
	}
	for (i = in ? 0 : count - 1; i >= 0 && i < count; i += in ? 1 : -1)
		if (ScaleRatioCmp(FaceZoomRatio(i,range),edge) * (in ? 1 : -1) > 0) return i;
	return -1;
}

INT ScaleZoomNext(INT nDirection)
{
	INT nZoomX, nZoomY;

	if (!bActive || bFixedDpi || ContinuousFaceZoom()) return -1;
	if (sFrame.face != NULL)
	{
		FaceZoomRange range = GetFaceZoomRange(nBackgroundW,nBackgroundH);
		return FaceZoomNext(&range,nDirection);
	}
	PreferredZoom(&nZoomX,&nZoomY);
	return ScaleZoomStep(nZoomX,nZoomY,(INT) nBackgroundW,(INT) nBackgroundH,sZoomX,sZoomY,nDirection);
}

VOID ScaleZoomBy(INT nDirection)
{
	if (bActive && ContinuousFaceZoom())
	{
		INT current = ContinuousZoomPixels();
		INT step = MaxInt(1,ScaleMulDiv(current,1,nDirection > 0 ? 10 : 11));
		INT pixels = ClampContinuousZoom(current + (nDirection > 0 ? step : -step));
		if ((nDirection > 0 && pixels > current) || (nDirection < 0 && pixels < current))
			ApplyZoom(ScaleRatioMake(pixels,FaceZoomPixels()));
	}
	else
	{
		INT i = ScaleZoomNext(nDirection);
		if (i >= 0) ScaleZoomTo(i);
	}
}

// The Zoom submenu of the View menu, when the menu hMenu is about to open:
// the preferred zoom levels, the one the window is at with a check mark,
// over Zoom In and Zoom Out, greyed where no level lies beyond the window.
// Without a scaled window the item and the two are greyed.  The View popup
// is the menu itself, as the context menu is that popup, or the popup of it
// that holds ID_VIEW_SCRIPT; the Zoom popup is the first popup after that
// item, past a separator, and its last two items are Zoom In and Zoom Out
VOID ScaleUpdateZoomMenu(HMENU hMenu)
{
	HMENU hView = NULL, hZoom = NULL;
	TCHAR szName[16];
	INT i, n, id, level;

	if (GetMenuItemID(hMenu,0) == ID_VIEW_SCRIPT) hView = hMenu;
	for (i = GetMenuItemCount(hMenu) - 1; i >= 0 && hView == NULL; --i)
	{
		HMENU hPopup = GetSubMenu(hMenu,i);

		if (hPopup != NULL && GetMenuItemID(hPopup,0) == ID_VIEW_SCRIPT) hView = hPopup;
	}
	if (hView == NULL) return;
	for (i = 1; i < GetMenuItemCount(hView); ++i)
	{
		if ((hZoom = GetSubMenu(hView,i)) != NULL) break;
	}
	if (hZoom == NULL) return;
	EnableMenuItem(hView,i,MF_BYPOSITION | (bActive && !bFixedDpi ? MF_ENABLED : MF_GRAYED));	// the Zoom item itself: only while a window is scaled

	// the levels of the script that was shown before
	if (GetMenuItemID(hZoom,0) == ID_VIEW_ZOOM_PERCENT) DeleteMenu(hZoom,0,MF_BYPOSITION);
	while ((id = GetMenuItemID(hZoom,0)) >= ID_VIEW_ZOOM_LEVEL && id < ID_VIEW_ZOOM_LEVEL + SCALE_ZOOM_MENU_MAX) DeleteMenu(hZoom,0,MF_BYPOSITION);
	if (!bActive || bFixedDpi)
	{
		EnableMenuItem(hZoom,ID_VIEW_ZOOMIN,MF_BYCOMMAND | MF_GRAYED);
		EnableMenuItem(hZoom,ID_VIEW_ZOOMOUT,MF_BYCOMMAND | MF_GRAYED);
		return;
	}
#ifdef _WIN32
	if (ContinuousFaceZoom())
	{
		TCHAR percent[16], label[48];
		INT pixels = ContinuousZoomPixels();

		CurrentZoomPercent(percent);
		wsprintf(label,_T("Set &Zoom... (%s%%)"),percent);
		InsertMenu(hZoom,0,MF_BYPOSITION | MF_STRING,ID_VIEW_ZOOM_PERCENT,label);
		EnableMenuItem(hZoom,ID_VIEW_ZOOMIN,MF_BYCOMMAND | (ClampContinuousZoom(pixels + 1) > pixels ? MF_ENABLED : MF_GRAYED));
		EnableMenuItem(hZoom,ID_VIEW_ZOOMOUT,MF_BYCOMMAND | (ClampContinuousZoom(pixels - 1) < pixels ? MF_ENABLED : MF_GRAYED));
		return;
	}
#endif
	if (sFrame.face != NULL)
	{
		FaceZoomRange range = GetFaceZoomRange(nBackgroundW,nBackgroundH);

		n = range.fractions + range.whole;
		level = FaceZoomAt(&range);
		EnableMenuItem(hZoom,ID_VIEW_ZOOMIN,MF_BYCOMMAND | (FaceZoomNext(&range,1) >= 0 ? MF_ENABLED : MF_GRAYED));
		EnableMenuItem(hZoom,ID_VIEW_ZOOMOUT,MF_BYCOMMAND | (FaceZoomNext(&range,-1) >= 0 ? MF_ENABLED : MF_GRAYED));
		for (i = 0; i < n; ++i)
		{
			ZoomName(FaceZoomRatio(i,&range),szName);
			InsertMenu(hZoom,i,MF_BYPOSITION | MF_STRING | (i == level ? MF_CHECKED : 0),ID_VIEW_ZOOM_LEVEL + i,szName);
		}
		return;
	}
	EnableMenuItem(hZoom,ID_VIEW_ZOOMIN,MF_BYCOMMAND | (ScaleZoomNext(1) >= 0 ? MF_ENABLED : MF_GRAYED));
	EnableMenuItem(hZoom,ID_VIEW_ZOOMOUT,MF_BYCOMMAND | (ScaleZoomNext(-1) >= 0 ? MF_ENABLED : MF_GRAYED));
	n = MinInt(BITMAP_ZOOM_MENU_MAX,ScaleZoomLevels());
	level = ScaleZoomAt();
	for (i = 0; i < n; ++i)
	{
		ScaleZoomName(i,szName);
		InsertMenu(hZoom,i,MF_BYPOSITION | MF_STRING | (i == level ? MF_CHECKED : 0),ID_VIEW_ZOOM_LEVEL + i,szName);
	}
	return;
}
