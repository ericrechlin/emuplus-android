//
//   annunc.c
//
//   The annunciators of a KML script in the fixed window.  The display code
//   reports each of them as it changes (DrawAnnunciatorFixed).  The rectangle
//   of the annunciator is then brought up to date from its sources, in the
//   order of WM_PAINT: the artwork, the LCD where it lies over it, every
//   annunciator that is shown there in the order of the script, and the
//   buttons that are pressed there.  So drawing twice changes nothing,
//   switching one off reveals what is below it again, a new contrast shows
//   through a blended one, and annunciators that overlap keep their order.
//
//   How an annunciator is drawn is its mode (SCALE.H): transparent, a mask
//   of its sprite in the ink the display gives, the monochrome bitmap GDI
//   makes of the pixels that differ from the upper left one; opaque, a copy
//   of the sprite; blended, the sprite multiplied onto what is below it.
//   SCALEWIN.C draws them in the resizable window by AnnunMask(), the same
//   mask of the same artwork.
//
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
#include "scalewin.h"
#ifdef EMUPLUS_PORT_WEB
#include "annunc.h"
#ifdef EMUPLUS_PORT_WEB
#include "FACE.H"
#include "emscripten/android/bitmap.h"
extern jobject bitmapMainScreen;
extern AndroidBitmapInfo androidBitmapInfo;
#endif

#else
#include "ANNUNC.H"
#endif
#ifdef EMUPLUS_PORT_WEB
#include "emscripten/face-annunciator.h"
#endif

#ifdef EMUPLUS_PORT_ANDROID
#include "win32-layer.h"
extern BOOL FaceSkinActive(void);
#include "annunciator-hold.h"
#endif
#define ROP_PSDPxax 0x00B8074A				// ternary ROP

// The annunciators as the display code last reported them
static BOOL  bAnnSet[ARRAYSIZEOF(pAnnunciator)];		// the calculator has set it
static BOOL  bAnnLit[ARRAYSIZEOF(pAnnunciator)];		// the display shows something
static DWORD dwAnnInk[ARRAYSIZEOF(pAnnunciator)];		// the ink of a transparent one
#ifdef EMUPLUS_PORT_ANDROID
static AnnunciatorHold sAnnHold[ARRAYSIZEOF(pAnnunciator)];	// went off, maybe for a moment only
static BOOL  bAnnHoldTimer;
#endif

//################
//#
//#    Helpers
//#
//################

VOID ResetAnnunciators(VOID)
{
#ifdef EMUPLUS_PORT_ANDROID
	EnterCriticalSection(&csGDILock);		// AnnunciatorHoldDue() draws with them
	ZeroMemory(sAnnHold,sizeof(sAnnHold));
#endif
	ZeroMemory(bAnnSet,sizeof(bAnnSet));
	ZeroMemory(bAnnLit,sizeof(bAnnLit));
	ZeroMemory(dwAnnInk,sizeof(dwAnnInk));
#ifdef EMUPLUS_PORT_ANDROID
	LeaveCriticalSection(&csGDILock);
#endif
	return;
}

// Multiply the sprite that hSprite holds at (sx, sy) onto the w x h rectangle
// at (x, y) of hDC: each colour channel of a pixel takes
// (base * sprite + 127) / 255.  The sprite is not changed.
VOID MultiplySprite(HDC hDC,INT x,INT y,INT w,INT h,HDC hSprite,INT sx,INT sy)
{
	BITMAPINFO bmi;
	HDC hDibDC;
	HBITMAP hBase, hSpriteBmp, hOld;
	VOID *pvBase, *pvSprite;
	LPBYTE pbyBase, pbySprite;
	INT i;

	if (w <= 0 || h <= 0) return;

	// two 32 bit bitmaps the size of the rectangle
	ZeroMemory(&bmi,sizeof(bmi));
	bmi.bmiHeader.biSize = sizeof(bmi.bmiHeader);
	bmi.bmiHeader.biWidth = w;
	bmi.bmiHeader.biHeight = -h;				// top down, as the loop below reads it
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 32;
	bmi.bmiHeader.biCompression = BI_RGB;

	pvBase = pvSprite = NULL;
	hDibDC = CreateCompatibleDC(hDC);
	hBase = CreateDIBSection(hDC,&bmi,DIB_RGB_COLORS,&pvBase,NULL,0);
	hSpriteBmp = CreateDIBSection(hDC,&bmi,DIB_RGB_COLORS,&pvSprite,NULL,0);

	if (hDibDC != NULL && hBase != NULL && hSpriteBmp != NULL && pvBase != NULL && pvSprite != NULL)
	{
		// what is in the rectangle, and the sprite
		hOld = (HBITMAP) SelectObject(hDibDC,hBase);
		BitBlt(hDibDC,0,0,w,h,hDC,x,y,SRCCOPY);
		SelectObject(hDibDC,hSpriteBmp);
		BitBlt(hDibDC,0,0,w,h,hSprite,sx,sy,SRCCOPY);
		SelectObject(hDibDC,hOld);
		GdiFlush();							// the pixels are read from the bitmaps now

		pbyBase = (LPBYTE) pvBase;
		pbySprite = (LPBYTE) pvSprite;
		for (i = 0; i < w * h; ++i,pbyBase += 4,pbySprite += 4)
		{
			// blue, green and red; the fourth byte is left as it is
			pbyBase[0] = (BYTE) ScaleMultiplyChannel(pbyBase[0],pbySprite[0]);
			pbyBase[1] = (BYTE) ScaleMultiplyChannel(pbyBase[1],pbySprite[1]);
			pbyBase[2] = (BYTE) ScaleMultiplyChannel(pbyBase[2],pbySprite[2]);
		}

		hOld = (HBITMAP) SelectObject(hDibDC,hBase);
		BitBlt(hDC,x,y,w,h,hDibDC,0,0,SRCCOPY);
		SelectObject(hDibDC,hOld);
	}

	if (hSpriteBmp != NULL) DeleteObject(hSpriteBmp);
	if (hBase != NULL) DeleteObject(hBase);
	if (hDibDC != NULL) DeleteDC(hDibDC);
	return;
}

//################
//#
//#    Drawing
//#
//################

// The mode of annunciator i, and whether it is shown now
static INT ModeOf(UINT i)
{
	return ScaleOpaqueMode(pAnnunciator[i].nOpaque,OPAQUE_DEFAULT);
}

static BOOL IsShown(UINT i)
{
#ifdef EMUPLUS_PORT_ANDROID
	if (sAnnHold[i].held) return TRUE;
#endif
	return ScaleAnnunciatorOn(ModeOf(i),bAnnSet[i],bAnnLit[i],dwAnnInk[i]) != 0;
}

// The monochrome bitmap that GDI makes of the w x h rectangle at (x, y) of
// hDC when a transparent annunciator is drawn: the colour of the upper left
// pixel is the background colour, so the pixels that differ from it are its
// 0 pixels.  The bitmap is selected into the new device context *phDC;
// returned is the bitmap that the context held, to be selected again before
// both are deleted.  When GDI fails, the calls that follow do nothing, as
// they did before
static HBITMAP CreateMask(HDC hDC,INT x,INT y,INT w,INT h,HDC *phDC)
{
	HBITMAP hBmp, hOld = NULL;
	COLORREF cColor;

	*phDC = CreateCompatibleDC(hMainDC);
	hBmp = CreateBitmap(w,h,1,1,NULL);
	if (*phDC != NULL && hBmp != NULL)
	{
		hOld = (HBITMAP) SelectObject(*phDC,hBmp);

		// get background color from upper left corner of annunciator
		cColor = SetBkColor(hDC,GetPixel(hDC,x,y));
		BitBlt(*phDC,0,0,w,h,hDC,x,y,SRCCOPY);
		SetBkColor(hDC,cColor);
	}
	return hOld;
}

// Which pixels of the w x h rectangle at (x, y) of hDC take the ink of a
// transparent annunciator: the 0 pixels of the monochrome bitmap that
// PaintAnnunciator() draws with, for SCALEWIN.C.  pbyMask gets one byte for
// each of them, row by row from the top, 0 where the pixel stays clear.
// FALSE when GDI fails
BOOL AnnunMask(HDC hDC,INT x,INT y,INT w,INT h,LPBYTE pbyMask)
{
	HDC hBmpDC;
	HBITMAP hBmp, hMono;
	LPBYTE pbyBits;
	struct { BITMAPINFOHEADER bmiHeader; RGBQUAD bmiColors[2]; } bmi;	// GetDIBits() writes both colors of 1 bit
	INT cbLine, i, j;
	BOOL bOk = FALSE;

	if (w <= 0 || h <= 0) return TRUE;
	ZeroMemory(pbyMask,(size_t) w * h);
	pbyBits = NULL;

	EnterCriticalSection(&csGDILock);			// solving NT GDI problems
	hBmp = CreateMask(hDC,x,y,w,h,&hBmpDC);
	hMono = hBmpDC != NULL ? (HBITMAP) GetCurrentObject(hBmpDC,OBJ_BITMAP) : NULL;	// the mask; hBmp is what the context held, maybe nothing
	cbLine = ((w + 31) / 32) * 4;				// a line of a 1 bit DIB is a multiple of four bytes
	pbyBits = hMono != NULL ? (LPBYTE) calloc((size_t) cbLine * h,1) : NULL;
	if (pbyBits != NULL)
	{
		ZeroMemory(&bmi,sizeof(bmi));
		bmi.bmiHeader.biSize = sizeof(bmi.bmiHeader);
		bmi.bmiHeader.biWidth = w;
		bmi.bmiHeader.biHeight = -h;			// top down, as the loop below reads it
		bmi.bmiHeader.biPlanes = 1;
		bmi.bmiHeader.biBitCount = 1;
		bmi.bmiHeader.biCompression = BI_RGB;

		GdiFlush();								// the conversion is off the batch before its bits are read
		// the bitmap must not be selected into the context while its bits are read
		VERIFY(SelectObject(hBmpDC,hBmp));
		bOk = GetDIBits(hBmpDC,hMono,0,h,pbyBits,(BITMAPINFO *) &bmi,DIB_RGB_COLORS) == h;
		if (bOk)
		{
			for (j = 0; j < h; ++j)
			{
				for (i = 0; i < w; ++i)
				{
					// a 1 bit is white, the pixel stays clear; a 0 bit is drawn
					pbyMask[j * w + i] = (pbyBits[j * cbLine + i / 8] & (0x80 >> (i % 8))) == 0;
				}
			}
		}
	}

	free(pbyBits);
	if (hBmpDC != NULL)
	{
		if (hMono != NULL) VERIFY(DeleteObject(hMono));
		DeleteDC(hBmpDC);
	}
	LeaveCriticalSection(&csGDILock);
	return bOk;
}

// Draw annunciator i as its mode says; csGDILock is held
static VOID PaintAnnunciator(UINT i)
{
	HDC hDC = hAnnunDC != NULL ? hAnnunDC : hMainDC;
	UINT nOx = pAnnunciator[i].nOx, nOy = pAnnunciator[i].nOy;
	UINT nCx = pAnnunciator[i].nCx, nCy = pAnnunciator[i].nCy;



	switch (ModeOf(i))
	{
	case SCALE_MODE_TRANSPARENT:				// draw annunciator with transparent background
		{
			HDC      hBmpDC;
			HBITMAP  hBmp;
			HBRUSH   hBrush;
			DWORD    dwColor = dwAnnInk[i];

			// convert color from RGBQUAD to COLORREF
			dwColor = ((dwColor & 0xFF0000) >> 16) | ((dwColor & 0xFF) << 16) | (dwColor & 0xFF00);

			// create monochrome bitmap of annunciator, its shape in the 0 pixels
			hBmp    = CreateMask(hDC,pAnnunciator[i].nDx,pAnnunciator[i].nDy,nCx,nCy,&hBmpDC);

			// create brush
			hBrush = CreateSolidBrush(dwColor);
			hBrush = (HBRUSH) SelectObject(hWindowDC, hBrush);

			BitBlt(hWindowDC,
				   nOx, nOy,
				   nCx, nCy,
				   hBmpDC,
				   0, 0,
				   ROP_PSDPxax);

			// delete brush
			hBrush = (HBRUSH) SelectObject(hWindowDC,hBrush);
			DeleteObject(hBrush);

			// destroy monochrome bitmap of annunciator
			hBmp = (HBITMAP) SelectObject(hBmpDC, hBmp);
			DeleteObject(hBmp);
			DeleteDC(hBmpDC);
		}
		break;
	case SCALE_MODE_OPAQUE:						// draw opaque annunciator
		BitBlt(hWindowDC,
			   nOx, nOy,
			   nCx, nCy,
			   hDC,
			   pAnnunciator[i].nDx, pAnnunciator[i].nDy,
			   SRCCOPY);
		break;
	default:									// draw blended annunciator
		MultiplySprite(hWindowDC,nOx,nOy,nCx,nCy,hDC,pAnnunciator[i].nDx,pAnnunciator[i].nDy);
		break;
	}
	return;
}

#ifdef EMUPLUS_PORT_ANDROID
extern void draw(void);
extern void mainViewUpdateCallback(void);

/* Fixed Adaptive faces have their annunciator coverage in the main face atlas.
   Paint them on the same context as the LCD, before the pressed keys. */
BOOL AndroidPaintFaceAnnunciators(HDC target)
{
	if (!FaceSkinActive()) return FALSE;
	HDC atlas = hAnnunDC != NULL ? hAnnunDC : hMainDC;
	for (UINT i = 0; i < ARRAYSIZEOF(pAnnunciator); ++i)
	{
		if (!IsShown(i)) continue;
		const KmlAnnunciator *indicator = &pAnnunciator[i];
		AndroidBlendFaceMask(target,atlas,indicator->nOx,indicator->nOy,
		                     indicator->nCx,indicator->nCy,indicator->nDx,indicator->nDy,dwAnnInk[i]);
	}
	return TRUE;
}
#endif
// Grow rc to hold whole the rectangles of the annunciators that are shown in
// it, and of those that are shown in what it grows to: an annunciator is
// painted whole, over the artwork under all of it, and so is everything that
// lies under an annunciator that overlaps it.  csGDILock is held
static VOID GrowRect(LPRECT prc)
{
	RECT r, u, is;
	UINT i;
	BOOL bGrown;

	do
	{
		bGrown = FALSE;
		for (i = 0; i < ARRAYSIZEOF(pAnnunciator); ++i)
		{
			if (!IsShown(i)) continue;
			SetRect(&r,
					pAnnunciator[i].nOx, pAnnunciator[i].nOy,
					pAnnunciator[i].nOx + pAnnunciator[i].nCx, pAnnunciator[i].nOy + pAnnunciator[i].nCy);
			if (IntersectRect(&is,&r,prc))
			{
				UnionRect(&u,&r,prc);
				if (!EqualRect(&u,prc))
				{
					*prc = u;
					bGrown = TRUE;
				}
			}
		}
	}
	while (bGrown);
	return;
}

// Bring a rectangle of the skin up to date in the window: the artwork, the
// LCD where it lies over it, the annunciators that are shown there in the
// order of the script, and the buttons that are pressed there.  With the
// rectangle go the annunciators that are shown in it, whole, and what lies
// under them
static VOID RedrawRect(const RECT *rc)
{
	RECT rAll = *rc, r;
	UINT i;

	EnterCriticalSection(&csGDILock);		// solving NT GDI problems
	{
		GrowRect(&rAll);					// reads what is shown, like the loop below
		BitBlt(hWindowDC,
			   rAll.left, rAll.top,
			   rAll.right - rAll.left, rAll.bottom - rAll.top,
			   hMainDC,
			   rAll.left, rAll.top,
			   SRCCOPY);
		RedrawLcdRect(&rAll);

		for (i = 0; i < ARRAYSIZEOF(pAnnunciator); ++i)
		{
			SetRect(&r,
					pAnnunciator[i].nOx, pAnnunciator[i].nOy,
					pAnnunciator[i].nOx + pAnnunciator[i].nCx, pAnnunciator[i].nOy + pAnnunciator[i].nCy);
			if (IsShown(i) && IntersectRect(&r,&r,&rAll))
			{
				PaintAnnunciator(i);
			}
		}
		GdiFlush();
	}
	LeaveCriticalSection(&csGDILock);

	RefreshButtons(&rAll);					// takes the lock for each button
	return;
}

#ifdef EMUPLUS_PORT_ANDROID
static VOID AnnunciatorHoldWatch(VOID);

// Take away the annunciators that have been off long enough, and look again
// while others wait
static VOID CALLBACK AnnunciatorHoldDue(UINT uEventId,UINT uMsg,DWORD dwUser,DWORD dw1,DWORD dw2)
{
	const DWORD dwNow = timeGetTime();
	BOOL bEnds = FALSE;
	UINT i;

	EnterCriticalSection(&csGDILock);		// held until it is drawn: the script may be about to go
	bAnnHoldTimer = FALSE;
	for (i = 0; i < ARRAYSIZEOF(pAnnunciator); ++i)
	{
		if (AnnunciatorHoldEnds(&sAnnHold[i],nState != SM_RUN || Chipset.Shutdn,dwNow,(DWORD) (Chipset.cycles & 0xFFFFFFFF)))
		{
			bEnds = TRUE;
			if (!FaceSkinActive())
			{
				RECT rc;
				SetRect(&rc,
						pAnnunciator[i].nOx, pAnnunciator[i].nOy,
						pAnnunciator[i].nOx + pAnnunciator[i].nCx, pAnnunciator[i].nOy + pAnnunciator[i].nCy);
				RedrawRect(&rc);
			}
		}
	}
	AnnunciatorHoldWatch();
	if (bEnds && FaceSkinActive()) draw();
	LeaveCriticalSection(&csGDILock);
	if (bEnds) mainViewUpdateCallback();
}

// Look again soon when an annunciator waits; csGDILock is held
static VOID AnnunciatorHoldWatch(VOID)
{
	UINT i;

	for (i = 0; i < ARRAYSIZEOF(pAnnunciator) && !sAnnHold[i].held; ++i) { }
	if (i == ARRAYSIZEOF(pAnnunciator) || bAnnHoldTimer) return;
	bAnnHoldTimer = timeSetEvent(ANNUNCIATOR_HOLD_POLL,0,(LPTIMECALLBACK) &AnnunciatorHoldDue,0,TIME_ONESHOT) != 0;
	if (!bAnnHoldTimer) ZeroMemory(sAnnHold,sizeof(sAnnHold));	// no timer: nobody would take it away
}
#endif

//################
//#
//#    The display code
//#
//################

#ifdef EMUPLUS_PORT_WEB
// Blend the vector coverage in face coordinates, after painting the LCD.
// The fixed-window atlas stores inverse coverage in each mask's gray channel.
VOID PaintWebFaceAnnunciators(VOID)
{
	HBITMAP atlas = GetCurrentObject(hMainDC,OBJ_BITMAP);
	BITMAP bitmap;
	void *pixels;
	if (!GetObject(atlas,sizeof(bitmap),&bitmap) || bitmap.bmBitsPixel != 32 ||
	    AndroidBitmap_lockPixels(NULL,bitmapMainScreen,&pixels) < 0) return;
	for (UINT i = 0; i < ARRAYSIZEOF(pAnnunciator); ++i)
		if (IsShown(i))
			emuBlendFaceAnnunciator(pixels,&androidBitmapInfo,&bitmap,&pAnnunciator[i],dwAnnInk[i],0,0,FALSE);
	AndroidBitmap_unlockPixels(NULL,bitmapMainScreen);
}
#endif
#ifdef EMUPLUS_PORT_WEB

#endif
// The display code reports annunciator nId: bSet says that the calculator
// has set it, bLit that the display shows something, and dwColor is the ink
// of a transparent one.  Its rectangle is brought up to date.
VOID DrawAnnunciatorFixed(UINT nId,BOOL bSet,BOOL bLit,DWORD dwColor)
{
	RECT rc;
#ifdef EMUPLUS_PORT_WEB
	BOOL bChanged;
#endif
#ifdef EMUPLUS_PORT_ANDROID
	BOOL different;
#endif

	if (nId >= ARRAYSIZEOF(pAnnunciator)) return;

	// the display task reports while the window may be being drawn
	EnterCriticalSection(&csGDILock);
	{
#ifdef EMUPLUS_PORT_WEB
		const BOOL bWasShown = IsShown(nId);
		const DWORD dwWasInk = dwAnnInk[nId];
#endif
#ifdef EMUPLUS_PORT_ANDROID
		const BOOL bWasShown = IsShown(nId);
		const DWORD dwWasInk = dwAnnInk[nId];
#endif
		bAnnSet[nId] = bSet;
		bAnnLit[nId] = bLit;
		dwAnnInk[nId] = dwColor;
#ifdef EMUPLUS_PORT_WEB
		bChanged = IsShown(nId) != bWasShown || (bWasShown && dwColor != dwWasInk);
#endif
#ifdef EMUPLUS_PORT_ANDROID
		different = AnnunciatorHoldReport(&sAnnHold[nId],bWasShown,dwWasInk,
										  ScaleAnnunciatorOn(ModeOf(nId),bSet,bLit,dwColor) != 0,dwColor,
										  timeGetTime(),(DWORD) (Chipset.cycles & 0xFFFFFFFF))
					|| dwColor != dwWasInk;	// the display takes the new ink too
		if (pAnnunciator[nId].nCx == 0 || pAnnunciator[nId].nCy == 0) sAnnHold[nId].held = 0;	// not defined
		AnnunciatorHoldWatch();
		if (bWasShown && !IsShown(nId)) different = TRUE;
#endif
	}
	LeaveCriticalSection(&csGDILock);

#ifdef EMUPLUS_PORT_WEB
	if (FaceSkinActive())
	{
		// Nothing is drawn here: the next frame paints the whole face.
		if (bChanged) emuInvalidateScreen();
		return;
	}
#endif
	if (pAnnunciator[nId].nCx == 0 || pAnnunciator[nId].nCy == 0) return;	// not defined
#ifdef EMUPLUS_PORT_ANDROID
	if (FaceSkinActive())
	{
		if (different)
		{
			draw();
			mainViewUpdateCallback();
		}
		return;
	}
#endif

#ifdef EMUPLUS_PORT_ANDROID
    if (FaceSkinActive())
    {
        if (different)
        {
            draw();
            mainViewUpdateCallback();
        }
        return;
    }
#endif

	SetRect(&rc,
			pAnnunciator[nId].nOx, pAnnunciator[nId].nOy,
			pAnnunciator[nId].nOx + pAnnunciator[nId].nCx, pAnnunciator[nId].nOy + pAnnunciator[nId].nCy);
	RedrawRect(&rc);
	return;
}
