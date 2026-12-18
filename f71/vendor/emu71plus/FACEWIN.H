//
//   facewin.h
//
//   A .face skin in a KML script: what KML.C calls (FACEWIN.C). SCALEWIN.C
//   shows the skin through FACE.H.
//
//   Free software, under the terms of the GNU General Public License as
//   published by the Free Software Foundation: version 2 of the License, or
//   (at your option) any later version.  It comes without any warranty.
//

#if !defined _FACEWIN_H
#define _FACEWIN_H

// KML.H has no include guard: whoever includes this file includes KML.H once, before it.

// The Global block: Face "name.face". The file lies beside the KML, as a
// Bitmap does, with its fonts. FALSE when it cannot be read; the KML log
// says why
BOOL FaceLoad(LPCTSTR szFilename);
VOID FaceLoadAlternate(LPCTSTR szFilename);
// The Global block: Compact, after Face. The script shows the compact rectangle
// of the face, its display and keyboard without the bezel. TRUE; the KML log
// says when there is no face yet or the face has no such rectangle
BOOL FaceCompact(VOID);
// The Global block: FacePixels WIDTH HEIGHT, the ratio of one LCD pixel.
VOID FacePixels(UINT nWidth, UINT nHeight);
// The Global block: Terminal COLS ROWS, after Face. The glass of the face shows
// the screen of the HP-IL video device, COLS x ROWS characters, instead of the
// dots of the LCD. The KML log says when there is no face yet
#include "TERMINAL.H"
void FaceTerminalColors(UINT ink, UINT glass);
void FaceTerminalZoom(UINT divisions);
void FaceTerminalHintOffset(UINT offset);
void FaceTerminalCrop(UINT partial, UINT collapsed, UINT hints);
void FaceTerminalTopCrop(UINT height);
void FaceTerminalBottomRim(UINT height);
void FaceTerminalTallFace(LPCTSTR filename);
void FaceTerminalSideFace(UINT cols, UINT rows, LPCTSTR filename);
BOOL FaceTerminalKeyboardAvailable(int keyboard);
const TerminalStyle *FaceTerminalStyle(void);
struct FaceFrame;
BOOL FaceTerminalFrame(struct FaceFrame **frame, int cols, int rows, int keyboard, BOOL hints);
VOID FaceTerminal(UINT nCols, UINT nRows);
// The Terminal command of the script: TRUE, with the cells of its screen
BOOL FaceTerminalSize(INT *pnCols, INT *pnRows);
// InitKML(), after the blocks and before the script is used. TRUE, with
// nothing changed, for a script without a face. Otherwise the face is the
// geometry of the script: its size is the Background block (Offset 0 0), its
// display the Lcd block (a dot of matrix COLS ROWS takes W / COLS x H / ROWS
// pixels), every button a key of the face (those of the script in its order,
// then the keys without a block) and every annunciator of the script one of
// the face (Annunciator N is annunciator N of the face). With Compact before,
// the compact rectangle of the face takes the place of the whole face. And the
// face is drawn into hMainDC as a bitmap skin's picture:
// below it, what the fixed window takes from the bitmap, each key as it
// looks pressed and the text of each annunciator. At its source size while the window can
// be scaled, else at the Scale of the script, which is then taken away
// (*pnScaleMul, *pnScaleDiv): the picture is that size already
BOOL FaceApplyKML(LPCTSTR filename, KmlButton *pButton, UINT *pnButtons, INT *pnScaleMul, INT *pnScaleDiv);
// The fixed window repaints the artwork cover while hit-testing the key box.
#ifdef EMUPLUS_PORT_WEB
BOOL FacePreparePressedKey(UINT id);
#endif
BOOL FaceFixedKeyBounds(UINT nId, RECT *bounds);
// KillKML()
VOID FaceFree(VOID);

#endif
