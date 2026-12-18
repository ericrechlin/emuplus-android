//
//   annunc.h
//
//   The annunciators of a KML script in the fixed window.  SCALE.H says how
//   the Opaque command draws one; SCALEWIN.C draws them in the resizable
//   window.
//
//
//   Free software, under the terms of the GNU General Public License as
//   published by the Free Software Foundation: version 2 of the License, or
//   (at your option) any later version.  It comes without any warranty.
//

#if !defined _ANNUNC_H
#define _ANNUNC_H

#include "SCALE.H"

// KML.C
VOID ResetAnnunciators(VOID);					// KillKML: none of them is shown
VOID DrawAnnunciatorFixed(UINT nId,BOOL bSet,BOOL bLit,DWORD dwColor);	// instead of DrawAnnunciator()

// the fixed window, the LCD compositor of Emu42, and SCALEWIN.C
VOID MultiplySprite(HDC hDC,INT x,INT y,INT w,INT h,HDC hSprite,INT sx,INT sy);
BOOL AnnunMask(HDC hDC,INT x,INT y,INT w,INT h,LPBYTE pbyMask);	// which pixels of a rectangle take the ink of a transparent one

// DISPLAY.C
VOID RedrawLcdRect(const RECT *rc);				// the part of the LCD inside rc, a rectangle of the skin, in the window

#ifdef EMUPLUS_PORT_WEB
extern BOOL WebFaceAnnunciators(VOID);
extern VOID PaintWebFaceAnnunciators(VOID);
#endif
#ifdef EMUPLUS_PORT_WEB

#endif
#endif
