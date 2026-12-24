//
//   facewin.c
//
//   A .face skin in a KML script. KML.C calls this file as it reads the
//   script: the face a Global block names is loaded (FaceLoad), and once the
//   blocks are read it becomes the geometry of the script and its picture
//   (FaceApplyKML). SCALEWIN.C shows the face in the resizable window through
//   the frame of FACE.C.
//
//   The picture in hMainDC makes the fixed window, and everything else that
//   reads a skin's bitmap, work as they do for a bitmap skin: the face as
//   drawn at the size of the window, and below it the strip that the fixed
//   window takes the pressed keys and the annunciators from, where a bitmap
//   skin keeps its Down rectangles.
//
//   Free software, under the terms of the GNU General Public License as
//   published by the Free Software Foundation: version 2 of the License, or
//   (at your option) any later version.  It comes without any warranty.
//

#ifdef EMUPLUS_PORT_WEB
#include "emscripten/web-cache.h"
#endif
#include "pch.h"
#include "resource.h"
#include "scaleemu.h"
#include "kml.h"
#include "SCALE.H"
#include "scalewin.h"
#include "FACE.H"
#include "face/face_raster.h"
#include "FACEWIN.H"
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

extern VOID KmlLog(LPCTSTR szString);			// KML.C: a line of the log of the script

#if defined _WIN32
#define FACE_VSNPRINTF _vsnprintf
#else
#define FACE_VSNPRINTF vsnprintf
#endif

typedef struct { INT x, y, w, h; } FaceTile;

#if !defined MAX_PATH
#define MAX_PATH 260							// the tests leave it to the emulator's headers
#endif
// Each orientation owns its source artwork and resolved KML geometry. The
// active bitmap is selected in hMainDC and belongs to DISPLAY.C until swapped.
typedef struct {
	np_face *face;
	HBITMAP bitmap;
	UINT width, height, lcdX, lcdY, zoomX, zoomY;
	UINT count;
	KmlButton button[256];
	KmlAnnunciator ann[ARRAYSIZEOF(pAnnunciator)];
	INT keyOf[256];
	RECT cover[256];
#ifdef EMUPLUS_PORT_WEB
	np_face_layout layout;
	ScalePixel *pixels;
	INT atlasHeight;
	BOOL pressedTile[256];
#endif
} FaceSkin;

static FaceSkin skins[2], *shown = &skins[0], *other = &skins[1];
static KmlButton *liveButtons;
static ScaleRatio sPixelRatio;
static BOOL bFacePixelsInvalid, bFaceFailed, compact;
static FaceFrame *sFrameFace;
static BOOL terminal;							// the Global block: Terminal, after Face
static np_face *terminalTall;
static struct {
	np_face *face;
	int cols, rows;
} terminalSide[8];
static UINT terminalSideCount;
static TerminalStyle terminalStyle;
static UINT terminalCrop[3], terminalBottomRim, terminalTopCrop;
static INT nTermCols, nTermRows;				// the cells of the screen it shows
static TCHAR orientationKey[16];
#ifdef EMUPLUS_PORT_WEB
static TCHAR faceScript[MAX_PATH];
static INT faceScaleMul, faceScaleDiv;
static BOOL alternateReady;
#endif

//################
//#
//#    Helpers
//#
//################

// A line of the KML log from the face parser, which writes plain characters
static VOID FaceText(const char *szText)
{
	TCHAR szLine[512];
	INT i;

	for (i = 0; i < (INT) ARRAYSIZEOF(szLine) - 1 && szText[i]; ++i) szLine[i] = (TCHAR) (unsigned char) szText[i];
	szLine[i] = 0;
	KmlLog(szLine);
	return;
}

// The characters of the emulator as the file system has them in a file name
static BOOL Narrow(LPCTSTR szText, char *szNarrow, INT nSize)
{
	#if defined _UNICODE
	return WideCharToMultiByte(CP_ACP,0,szText,-1,szNarrow,nSize,NULL,NULL) != 0;
	#else
	size_t n = strlen(szText);
	if (n >= (size_t) nSize) return FALSE;
	memcpy(szNarrow,szText,n + 1);
	return TRUE;
	#endif
}

// The key of the face with code nCode, -1: none
static INT KeyOfCode(const np_face *face, INT nCode)
{
	INT k, code;

	for (k = 0; np_face_key(face,k,&code,NULL); ++k)
		if (code == nCode) return k;
	return -1;
}

// The annunciator of the face for entry nId of pAnnunciator[] (Annunciator nId + 1
// of a KML: the face numbers its annunciators as a KML does, from 1), -1: none
static INT AnnunciatorOf(const np_face_layout *layout, INT nId)
{
	INT j;

	for (j = 0; j < layout->ann_count; ++j)
		if (layout->ann_index[j] == nId + 1) return j;
	return -1;
}

// What is repainted when key k is pressed: its cover, or its box without one
static np_face_box KeyCover(const np_face_layout *layout, INT k)
{
	return layout->key_cover[k].w > 0 ? layout->key_cover[k] : layout->key[k];
}

// A tile of w x h in the strip below the face, which is nPicW wide: at (*px, *py), row by row
static FaceTile PlaceTile(INT w, INT h, INT *px, INT *py, INT *pRow, INT nPicW)
{
	FaceTile tile;

	if (*px + w > nPicW)
	{
		*py += *pRow;
		*px = 0;
		*pRow = 0;
	}
	tile.x = *px;
	tile.y = *py;
	tile.w = w;
	tile.h = h;
	*px += w;
	if (h > *pRow) *pRow = h;
	return tile;
}

// Copy a tile of w x h pixels to (x, y) of a picture nPicW wide
static VOID CopyTile(ScalePixel *pix, INT nPicW, const ScalePixel *tile, INT w, INT h, INT x, INT y)
{
	INT i;

	for (i = 0; i < h; ++i)
		CopyMemory(pix + (size_t) (y + i) * nPicW + x,tile + (size_t) i * w,(size_t) w * sizeof(*pix));
	return;
}

//################
//#
//#    The KML script
//#
//################

// The Global block: Face "name.face"
BOOL FaceLoad(LPCTSTR szFilename)
{
	char szPath[MAX_PATH], szMsg[MAX_PATH + 512], szError[512];

	if (shown->face != NULL || bFaceFailed)			// a second Face command
	{
		KmlLog(_T("Please put only one Face command in the Global block."));
		return TRUE;
	}
	if (!Narrow(szFilename,szPath,ARRAYSIZEOF(szPath)))
	{
		bFaceFailed = TRUE;
		KmlLog(_T("Cannot convert the face path to the system code page."));
		return FALSE;
	}
	shown->face = np_face_load(szPath,szError,sizeof(szError));
	if (shown->face == NULL)
	{
		bFaceFailed = TRUE;
		strcpy(szMsg,"Cannot load Face: ");
		strncat(szMsg,szError,sizeof(szMsg) - strlen(szMsg) - 1);
		FaceText(szMsg);
		return FALSE;
	}
	return TRUE;
}

VOID FaceLoadAlternate(LPCTSTR filename)
{
	char path[MAX_PATH], error[512];
	if (other->face || !Narrow(filename,path,ARRAYSIZEOF(path)))
	{
		KmlLog(_T("Invalid or duplicate AlternateFace."));
		return;
	}
	other->face = np_face_load(path,error,sizeof(error));
	if (!other->face) FaceText(error);
}

// The Global block: Compact, after Face. The script shows the compact rectangle
// of the face, its display and keyboard without the bezel ("compact X Y W H" in
// the face). A face without one is shown whole, and the log says so
BOOL FaceCompact(VOID)
{
	if (shown->face == NULL)
	{
		KmlLog(_T("Compact comes after the Face command: ignored."));
		return TRUE;
	}
	if (!np_face_has_compact(shown->face))
	{
		KmlLog(_T("The face has no compact rectangle: it is shown whole."));
		return TRUE;
	}
	np_face_set_compact(shown->face,TRUE);
	compact = TRUE;
	return TRUE;
}

VOID FacePixels(UINT nWidth, UINT nHeight)
{
	if (!nWidth || !nHeight || nWidth > INT_MAX || nHeight > INT_MAX)
	{
		KmlLog(_T("FacePixels requires positive width and height."));
		bFacePixelsInvalid = TRUE;
		return;
	}
	sPixelRatio = ScaleRatioMake((INT) nWidth,(INT) nHeight);
}

// The Global block: Terminal COLS ROWS, after Face. Instead of the dots of the
// LCD, the glass of the face shows the screen of the HP-IL video device of the
// loop (HPILVID.C), COLS x ROWS characters
VOID FaceTerminal(UINT nCols, UINT nRows)
{
	if (shown->face == NULL)
	{
		KmlLog(_T("Terminal comes after the Face command: ignored."));
		return;
	}
	if (!nCols || !nRows || nCols > TERMINAL_MAX_COLS || nRows > TERMINAL_MAX_ROWS)
	{
		KmlLog(_T("Terminal requires 1 to 132 columns and 1 to 66 rows: ignored."));
		return;
	}
	nTermCols = (INT) nCols;
	nTermRows = (INT) nRows;
	terminal = TRUE;
	return;
}

// The Terminal command of the script: TRUE, with the cells of its screen
BOOL FaceTerminalSize(INT *pnCols, INT *pnRows)
{
	*pnCols = nTermCols;
	*pnRows = nTermRows;
	return terminal;
}

// The script's parser has checked and packed the six components (KML.C)
void FaceTerminalColors(UINT ink, UINT glass)
{
	terminalStyle.ink = ink;
	terminalStyle.glass = glass;
	terminalStyle.hasColors = TRUE;
}

void FaceTerminalZoom(UINT divisions)
{
	if (divisions < 1 || divisions > 64)
	{
		KmlLog(_T("TerminalZoom expects 1 to 64 divisions."));
		return;
	}
	terminalStyle.zoom = (int) divisions;
}

void FaceTerminalHintOffset(UINT offset)
{
	if (!offset || offset > 256)
	{
		KmlLog(_T("TerminalHintOffset expects an offset from 1 to 256 units."));
		return;
	}
	terminalStyle.hintOffset = (int) offset;
}

void FaceTerminalCrop(UINT partial, UINT collapsed, UINT hints)
{
	if (partial >= collapsed || collapsed > NP_FACE_MAX_SIZE || hints > 256)
	{
		KmlLog(_T("TerminalCrop expects ascending crop heights and a hint strip up to 256 units."));
		return;
	}
	terminalCrop[TERMINAL_PARTIAL] = partial;
	terminalCrop[TERMINAL_COLLAPSED] = collapsed;
	terminalStyle.hintHeight = (int) hints;
}

void FaceTerminalTopCrop(UINT height)
{
	if (height > 256)
	{
		KmlLog(_T("TerminalTopCrop expects a height up to 256 units."));
		return;
	}
	terminalTopCrop = height;
}

void FaceTerminalBottomRim(UINT height)
{
	if (height > 256)
	{
		KmlLog(_T("TerminalBottomRim expects a height up to 256 units."));
		return;
	}
	terminalBottomRim = height;
}

void FaceTerminalTallFace(LPCTSTR filename)
{
	char path[MAX_PATH], error[512];
	if (terminalTall || !Narrow(filename,path,ARRAYSIZEOF(path))) return;
	terminalTall = np_face_load(path,error,sizeof(error));
	if (!terminalTall) FaceText(error);
}

void FaceTerminalSideFace(UINT cols, UINT rows, LPCTSTR filename)
{
	char path[MAX_PATH], error[512];
	np_face *face;

	if (!cols || cols > TERMINAL_MAX_COLS || !rows || rows > TERMINAL_MAX_ROWS ||
	    terminalSideCount == ARRAYSIZEOF(terminalSide) ||
	    !Narrow(filename,path,ARRAYSIZEOF(path)))
	{
		KmlLog(_T("Invalid TerminalSideFace."));
		return;
	}
	face = np_face_load(path,error,sizeof(error));
	if (!face)
	{
		FaceText(error);
		return;
	}
	terminalSide[terminalSideCount].face = face;
	terminalSide[terminalSideCount].cols = (int) cols;
	terminalSide[terminalSideCount++].rows = (int) rows;
}

BOOL FaceTerminalKeyboardAvailable(int keyboard)
{
	if (keyboard == TERMINAL_FULL) return TRUE;
	if (keyboard == TERMINAL_PARTIAL) return terminalSideCount != 0 || terminalCrop[TERMINAL_COLLAPSED] != 0;
	return keyboard == TERMINAL_COLLAPSED && terminalCrop[TERMINAL_COLLAPSED] != 0;
}

const TerminalStyle *FaceTerminalStyle(void)
{
	return &terminalStyle;
}

BOOL FaceTerminalFrame(FaceFrame **frame, int cols, int rows, int keyboard, BOOL hints)
{
	np_face *art = terminalTall && (rows > 25 || cols <= 40) ? terminalTall : shown->face;
	int keys[ARRAYSIZEOF(shown->keyOf)];
	FaceFrame *next;
	int crop = (int) terminalCrop[keyboard];
	int width, height;
	int top = keyboard == TERMINAL_COLLAPSED ? (int) terminalTopCrop : 0;
	int omit = hints ? 0 : terminalStyle.hintHeight;
	// Remove part of the blank bezel after the hint strip. Keep enough of
	// it to preserve the straight edge where it meets the rounded corners.
	BOOL compactSide;
	if (omit && terminalStyle.hintOffset > 1) omit += (terminalStyle.hintOffset - 1) / 2;
	compactSide = FALSE;

	if (keyboard == TERMINAL_PARTIAL && terminalSideCount)
	{
		// A custom grid uses the side face with the closest glass aspect.
		UINT best = 0;
		double distance = TERMINAL_MAX_ROWS * TERMINAL_MAX_COLS;

		UINT i;
		for (i = 0; i < terminalSideCount; ++i)
		{
			double delta = (double) abs(terminalSide[i].rows * cols - rows * terminalSide[i].cols) /
			               terminalSide[i].cols;
			if (terminalSide[i].cols == cols && terminalSide[i].rows == rows)
			{
				best = i;
				break;
			}
			if (delta >= distance) continue;
			distance = delta;
			best = i;
		}
		art = terminalSide[best].face;
		crop = 0;
		compactSide = np_face_has_compact(art);
	}
	if (compactSide)
	{
		np_face_set_compact(art,!hints);
		omit = 0;
	}
	width = np_face_design_width(art);
	height = np_face_design_height(art);
	next = NULL;
	if (top + crop + omit < height && FaceFrameSizeValid(width,height))
	{
		UINT i;
		for (i = 0; i < shown->count; ++i)
			keys[i] = KeyOfCode(art,(INT) liveButtons[i].nId);
		next = FaceFrameNew(art,keys,shown->count,ARRAYSIZEOF(pAnnunciator));
	}
	if (!next)
	{
		if (compactSide && *frame && (*frame)->face == art)
			np_face_set_compact(art,!(*frame)->sideWithHints);
		return FALSE;
	}
	next->sideWithHints = compactSide && hints;
	next->designHeight = height;
	next->bottomRim = keyboard == TERMINAL_COLLAPSED && terminalBottomRim < (UINT)crop ?
	                  (int) terminalBottomRim : 0;
	next->rowsCropped = top;
	next->viewHeight = height - top - crop - omit + next->bottomRim;
	next->rowsOmitted = omit;
	next->bitmapZoom = FaceBitmapZoom(next,width,cols,rows,terminalStyle.hasColors);
	FaceFrameFree(sFrameFace);
	*frame = sFrameFace = next;
	nBackgroundW = (UINT) width;
	nBackgroundH = (UINT) next->viewHeight;
	return TRUE;
}

VOID FaceFree(VOID)
{
	int i;
	UINT i_1;
	FaceFrameFree(sFrameFace);					// ScaleKmlStop() let it go; a failed InitKML() may not have come that far
	sFrameFace = NULL;
	for (i = 0; i < 2; ++i)
	{
#ifdef EMUPLUS_PORT_WEB
		np_face_layout_free(&skins[i].layout);
#endif
		np_face_free(skins[i].face);
		if (skins[i].bitmap) DeleteObject(skins[i].bitmap);
	}
	np_face_free(terminalTall);
	terminalTall = NULL;
	for (i_1 = 0; i_1 < terminalSideCount; ++i_1) np_face_free(terminalSide[i_1].face);
	terminalSideCount = 0;
	ZeroMemory(&terminalStyle,sizeof(terminalStyle));
	ZeroMemory(terminalCrop,sizeof(terminalCrop));
	terminalBottomRim = terminalTopCrop = 0;
	ZeroMemory(skins,sizeof(skins));
	shown = &skins[0];
	other = &skins[1];
	liveButtons = NULL;
#ifdef EMUPLUS_PORT_WEB
	alternateReady = FALSE;
#endif
	bFaceFailed = bFacePixelsInvalid = compact = terminal = FALSE;
	sPixelRatio.mul = sPixelRatio.div = 0;
	return;
}

// A line for the KML log from a printf format and plain characters
#ifdef _MSC_VER
static VOID __cdecl FaceFormat(
#else
static VOID FaceFormat(
#endif
	char *szText, INT nSize, const char *szFormat, ...)
{
	va_list arglist;

	va_start(arglist,szFormat);
	FACE_VSNPRINTF(szText,(size_t) nSize,szFormat,arglist);
	va_end(arglist);
	szText[nSize - 1] = 0;
	return;
}

#ifdef EMUPLUS_PORT_WEB
static BOOL BuildSkin(FaceSkin *skin, const KmlButton *script, UINT nButtons, INT scaleMul, INT scaleDiv, LPCTSTR filename, BOOL raster)
#else
static BOOL BuildSkin(FaceSkin *skin, const KmlButton *script, UINT nButtons, INT scaleMul, INT scaleDiv)
#endif
{
	KmlButton *pButton = skin->button;
	FaceTile aKey[256], aAnn[ARRAYSIZEOF(pAnnunciator)];
	np_face_layout layout;
	np_face_box box;
	ScaleLcd lcd;
	ScaleRatio artScale = { 1, 1 };
	ScalePixel *pix, *tile;
	INT aUsed[NP_FACE_MAX_KEYS];
	UINT nOut, i, n;
	INT nKeys, k, code, cols, rows, y, g;
	INT nMul = 1, nDiv = 1;
#ifdef EMUPLUS_PORT_WEB
	INT nPicW, nPicH, nFaceH, nZoomX, nZoomY, designW, designH, renderLevel = 1;
#else
	INT nPicW, nPicH, nFaceH, nZoomX, nZoomY, designW, designH;
#endif
	INT nX = 0, nY, nRow, nTile = 1;
	bool bDown;
	HBITMAP hBitmap;
	VOID *pvBits = NULL;
	BITMAPINFO bmi;
	char szText[256];

	if (nButtons > ARRAYSIZEOF(skin->button)) return FALSE;
	CopyMemory(skin->ann,pAnnunciator,sizeof(skin->ann));

	if (!np_face_matrix(skin->face,&cols,&rows))
	{
		KmlLog(_T("The face has no matrix COLS ROWS: it does not describe a dot matrix display."));
		return FALSE;
	}

	designW = np_face_design_width(skin->face);
	designH = np_face_design_height(skin->face);
	if (sPixelRatio.mul)
	{
		ScaleRatio scaleX, scaleY;

		if (!np_face_resolve(skin->face,designW,designH,&layout))
		{
			KmlLog(_T("Cannot resolve the design dimensions for FacePixels."));
			return FALSE;
		}
		nZoomX = layout.display.w / cols;
		nZoomY = layout.display.h / rows;
		np_face_layout_free(&layout);
		if (nZoomX < 1 || nZoomY < 1 ||
			sPixelRatio.mul > NP_FACE_MAX_SIZE / cols || sPixelRatio.div > NP_FACE_MAX_SIZE / rows)
		{
			KmlLog(_T("FacePixels requires a valid LCD matrix within the face size limit."));
			return FALSE;
		}
		// Use one artwork scale, large enough for the new matrix on both axes.
#ifdef EMUPLUS_PORT_WEB
		if (sPixelRatio.mul == 1 && sPixelRatio.div == 1)
			renderLevel = max(nZoomX,nZoomY);
#endif
#ifdef EMUPLUS_PORT_WEB
		scaleX = ScaleRatioMake(renderLevel * sPixelRatio.mul,nZoomX);
		scaleY = ScaleRatioMake(renderLevel * sPixelRatio.div,nZoomY);
#else
		scaleX = ScaleRatioMake(sPixelRatio.mul,nZoomX);
		scaleY = ScaleRatioMake(sPixelRatio.div,nZoomY);
#endif
		artScale = ScaleRatioCmp(scaleX,scaleY) > 0 ? scaleX : scaleY;
	}

	// The picture is the face at its source size while the window can be scaled. With the
	// window fixed it is the face at the Scale of the script, drawn at that
	// size: ResizeMainBitmap() has nothing to resample then
	if (!terminal && !bAllowScaling && scaleMul > 0 && scaleDiv > 0)
	{
		nMul = scaleMul;
		nDiv = scaleDiv;
	}

	// Round up so the scaled glass can hold every pixel of the 1x matrix.
	nPicW = (designW * artScale.mul + artScale.div - 1) / artScale.div;
	nFaceH = (designH * artScale.mul + artScale.div - 1) / artScale.div;
	if (!FaceFrameSizeValid(nPicW,nFaceH))
	{
		KmlLog(_T("FacePixels requests an invalid or excessively large face."));
		return FALSE;
	}
	np_face_set_source_size(skin->face,nPicW,nFaceH);
	nPicW = ScaleMulDiv(nPicW,nMul,nDiv);
	nFaceH = ScaleMulDiv(nFaceH,nMul,nDiv);
	if (!FaceFrameSizeValid(nPicW,nFaceH))
	{
		KmlLog(_T("The Scale command requests an invalid or excessively large face."));
		return FALSE;
	}
	ZeroMemory(&layout,sizeof(layout));
	if (!np_face_resolve(skin->face,nPicW,nFaceH,&layout))
	{
		KmlLog(_T("The face cannot be drawn at the size of its Scale command."));
		return FALSE;
	}

	// The LCD: the display rectangle of the face, as the Lcd block would give
	// it. A dot takes W / COLS x H / ROWS pixels, the Zoomxy of a bitmap skin.
	// It must be the matrix of this calculator
	nZoomX = layout.display.w / cols;
	nZoomY = layout.display.h / rows;
	if (sPixelRatio.mul)
	{
		// The fixed-window DIB also uses whole dots at the selected aspect.
#ifdef EMUPLUS_PORT_WEB
		INT level = ScaleMulDiv(renderLevel,nMul,nDiv);
#else
		INT level = ScaleMulDiv(1,nMul,nDiv);
#endif
		INT fitX = nZoomX / sPixelRatio.mul;
		INT fitY = nZoomY / sPixelRatio.div;

		if (level > fitX) level = fitX;
		if (level > fitY) level = fitY;

		nZoomX = level * sPixelRatio.mul;
		nZoomY = level * sPixelRatio.div;
	}
	skin->zoomX = (UINT) nZoomX;
	skin->zoomY = (UINT) nZoomY;
	GetScaledLcd(&lcd);
	if (nZoomX < 1 || nZoomY < 1)
	{
		KmlLog(_T("A dot of the face's matrix would be smaller than a pixel at this size."));
		goto fail;
	}
	if (lcd.cols != cols || lcd.rows != rows)
	{
		FaceFormat(szText,sizeof(szText),"The face has a matrix of %d x %d dots; this calculator has %d x %d.",cols,rows,lcd.cols,lcd.rows);
		FaceText(szText);
		goto fail;
	}
	skin->lcdX = (UINT) (layout.display.x + (layout.display.w - cols * nZoomX) / 2);
	skin->lcdY = (UINT) (layout.display.y + (layout.display.h - rows * nZoomY) / 2);

	// The Background block is the face
	if (nBackgroundH != 0 && ((INT) nBackgroundX != 0 || (INT) nBackgroundY != 0 ||
							  (INT) nBackgroundW != nPicW || (INT) nBackgroundH != nFaceH))
		KmlLog(_T("Background block ignored: the size of the script is the size of its face."));
	if (layout.compact)							// the Compact command: what the script shows of the face
		KmlLog(_T("Compact: the display and the keyboard of the face, without the bezel."));
	skin->width = nPicW;
	skin->height = nFaceH;

	// The buttons: those of the script that are keys of the face, in the order
	// of the script; then the keys of the face without a block, which send no key
	ZeroMemory(aUsed,sizeof(aUsed));
	nKeys = np_face_key_count(skin->face);
	nOut = 0;
	for (i = 0; i < nButtons; ++i)
	{
		k = KeyOfCode(skin->face,(INT) script[i].nId);
		if (k < 0)
		{
			FaceFormat(szText,sizeof(szText),"Button %u has no key in the face: ignored.",script[i].nId);
			FaceText(szText);
			continue;
		}
		aUsed[k] = 1;
		skin->keyOf[nOut] = k;
		pButton[nOut++] = script[i];
	}
	for (k = 0; k < nKeys; ++k)
	{
		if (aUsed[k]) continue;
		if (nOut == ARRAYSIZEOF(skin->keyOf))
		{
			KmlLog(_T("Too many buttons and keys in this face."));
			goto fail;
		}
		np_face_key(skin->face,k,&code,NULL);
		ZeroMemory(&pButton[nOut],sizeof(pButton[nOut]));
		pButton[nOut].nId = (UINT) code;
		skin->keyOf[nOut++] = k;
		FaceFormat(szText,sizeof(szText),"Key %d of the face has no Button block: it sends no key.",code);
		FaceText(szText);
	}
	nButtons = nOut;

	// Their rectangles, and below the face a tile per key: the key as pressed
	nY = nFaceH;
	nRow = 0;
	for (i = 0; i < nButtons; ++i)
	{
		k = skin->keyOf[i];
		box = KeyCover(&layout,k);
		if (box.w <= 0 || box.w > nPicW || box.h <= 0 || box.h > nFaceH)
		{
			KmlLog(_T("A face key has an invalid size at this scale."));
			goto fail;
		}
		pButton[i].nOx = (UINT) layout.key[k].x;
		pButton[i].nOy = (UINT) layout.key[k].y;
		pButton[i].nCx = (UINT) layout.key[k].w;
		pButton[i].nCy = (UINT) layout.key[k].h;
		SetRect(&skin->cover[i],box.x,box.y,box.x + box.w,box.y + box.h);
		aKey[i] = PlaceTile(box.w,box.h,&nX,&nY,&nRow,nPicW);
		// Down: the key box inside its tile, where a bitmap skin keeps the pressed key
		pButton[i].nDx = (UINT) (aKey[i].x + layout.key[k].x - box.x);
		pButton[i].nDy = (UINT) (aKey[i].y + layout.key[k].y - box.y);
		if (box.w * box.h > nTile) nTile = box.w * box.h;
	}

	// The annunciators of the script that the face has, and a tile per one: its text
	for (i = 0; i < ARRAYSIZEOF(pAnnunciator); ++i)
	{
		k = AnnunciatorOf(&layout,(INT) i);
		skin->ann[i].nCx = skin->ann[i].nCy = 0;
		skin->ann[i].nOx = skin->ann[i].nOy = 0;
		skin->ann[i].nDx = skin->ann[i].nDy = 0;
		if (k < 0) continue;
		box = layout.ann[k];					// relative to the display
		if (box.w <= 0 || box.h <= 0) continue;	// too small to show
		if (box.w > nPicW || box.h > nFaceH)
		{
			KmlLog(_T("A face annunciator has an invalid size at this scale."));
			goto fail;
		}
		skin->ann[i].nOx = (UINT) (layout.display.x + box.x);
		skin->ann[i].nOy = (UINT) (layout.display.y + box.y);
		skin->ann[i].nCx = (UINT) box.w;
		skin->ann[i].nCy = (UINT) box.h;
		aAnn[i] = PlaceTile(box.w,box.h,&nX,&nY,&nRow,nPicW);
		skin->ann[i].nDx = (UINT) aAnn[i].x;
		skin->ann[i].nDy = (UINT) aAnn[i].y;
		if (box.w * box.h > nTile) nTile = box.w * box.h;
	}
	nPicH = nY + nRow;
	if (!FaceFrameSizeValid(nPicW,nPicH))
	{
		KmlLog(_T("The face and its pressed-key images are too large to draw."));
		goto fail;
	}

#ifdef EMUPLUS_PORT_WEB
	// The alternate's geometry is enough to offer rotation on the web.
	if (!raster)
	{
		skin->count = nButtons;
		np_face_layout_free(&layout);
		return TRUE;
	}

#endif
#ifdef EMUPLUS_PORT_WEB
	{
		ZeroMemory(&bmi,sizeof(bmi));
		bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		bmi.bmiHeader.biWidth = nPicW;
		bmi.bmiHeader.biHeight = nPicH;
		bmi.bmiHeader.biPlanes = 1;
		bmi.bmiHeader.biBitCount = 32;
		bmi.bmiHeader.biCompression = BI_RGB;
		hBitmap = CreateDIBSection(hWindowDC,&bmi,DIB_RGB_COLORS,&pvBits,NULL,0);
		if (hBitmap == NULL || pvBits == NULL)
		{
			if (hBitmap != NULL) DeleteObject(hBitmap);
			KmlLog(_T("Cannot make the picture of the face."));
			goto fail;
		}
		if (emuLoadFacePixels(filename,skin == &skins[1],nPicW,nPicH,pvBits))
		{
			skin->bitmap = hBitmap;
			skin->count = nButtons;
			skin->layout = layout;
			skin->pixels = pvBits;
			skin->atlasHeight = nPicH;
			return TRUE;
		}
	}
#endif
	// The picture: the face, then the strip
	n = (UINT) nPicW * nPicH;
#ifdef EMUPLUS_PORT_WEB
	pix = (ScalePixel *) calloc(n, sizeof(*pix));
#else
	pix = (ScalePixel *) malloc((size_t) n * sizeof(*pix));
#endif
	tile = (ScalePixel *) malloc((size_t) nTile * sizeof(*tile));
	if (pix == NULL || tile == NULL || !np_face_paint(skin->face,&layout,(uint32_t *) pix))
	{
		KmlLog(_T("Not enough memory for the picture of the face."));
		goto oom;
	}
#ifndef EMUPLUS_PORT_WEB
	for (i = 0; i < nButtons; ++i)
	{
		k = skin->keyOf[i];
		box = KeyCover(&layout,k);
		np_face_key(skin->face,k,&code,&bDown);
		if (!np_face_paint_key(skin->face,&layout,code,box,(uint32_t *) tile))
		{
			KmlLog(_T("The face cannot draw a key as pressed."));
			goto oom;
		}
		if (!bDown)								// no artwork of its own: half the brightness, as Nonpareil presses a key
#if defined(EMUPLUS_PORT_WEB) || defined(EMUPLUS_PORT_ANDROID)
			for (n = 0; n < (UINT) box.w * box.h; ++n) tile[n] = (tile[n] & 0xff000000u) | ((tile[n] & 0xfefefeu) >> 1);
#else
			for (n = 0; n < (UINT) box.w * box.h; ++n) tile[n] = (tile[n] & 0xfefefe) >> 1;
#endif
		CopyTile(pix,nPicW,tile,box.w,box.h,aKey[i].x,aKey[i].y);
	}
#endif
	for (i = 0; i < ARRAYSIZEOF(pAnnunciator); ++i)
	{
		if (skin->ann[i].nCx == 0) continue;
		if (!np_face_paint_annunciator(skin->face,&layout,AnnunciatorOf(&layout,(INT) i),(uint32_t *) tile))
		{
			KmlLog(_T("The face cannot draw an annunciator."));
			goto oom;
		}
		// white, with the text in black: a transparent annunciator of a bitmap skin
		for (n = 0; n < (UINT) skin->ann[i].nCx * skin->ann[i].nCy; ++n)
		{
			g = 255 - (INT) (tile[n] >> 24);
#if defined(EMUPLUS_PORT_WEB) || defined(EMUPLUS_PORT_ANDROID)
			tile[n] = 0xff000000u | (ScalePixel) (g * 0x010101);
#else
			tile[n] = (ScalePixel) (g * 0x010101);
#endif
		}
		CopyTile(pix,nPicW,tile,(INT) skin->ann[i].nCx,(INT) skin->ann[i].nCy,aAnn[i].x,aAnn[i].y);
	}
#ifdef EMUPLUS_PORT_WEB
	for (n = 0; n < (UINT) nPicW * nPicH; ++n) pix[n] = (pix[n] & 0xff00ff00u) | ((pix[n] & 0xffu) << 16) | ((pix[n] >> 16) & 0xffu);	// premultiplied RGBA, as the canvas takes it
#elif defined(EMUPLUS_PORT_ANDROID)
	for (n = 0; n < (UINT) nPicW * nPicH; ++n) pix[n] = (pix[n] & 0xFFFFFF) | (~pix[n] & 0xFF000000);	// the case's coverage rides in the unused byte, inverted: 0 is opaque, as the DIB of a Windows face has it
#else
	for (n = 0; n < (UINT) nPicW * nPicH; ++n) pix[n] &= 0xFFFFFF;	// opaque, as a pixel of a DIB
#endif

	// A 32 bit DIB section, bottom up, as the main bitmap of the script
#ifndef EMUPLUS_PORT_WEB
	ZeroMemory(&bmi,sizeof(bmi));
	bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth = nPicW;
	bmi.bmiHeader.biHeight = nPicH;
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 32;
	bmi.bmiHeader.biCompression = BI_RGB;
	hBitmap = CreateDIBSection(hWindowDC,&bmi,DIB_RGB_COLORS,&pvBits,NULL,0);
	if (hBitmap == NULL || pvBits == NULL)
	{
		if (hBitmap != NULL) DeleteObject(hBitmap);
		KmlLog(_T("Cannot make the picture of the face."));
		goto oom;
	}
#endif
	for (y = 0; y < nPicH; ++y)					// the last line of a bottom up DIB is the top one
		CopyMemory((LPBYTE) pvBits + (size_t) (nPicH - 1 - y) * nPicW * sizeof(ScalePixel),
				   pix + (size_t) y * nPicW,(size_t) nPicW * sizeof(ScalePixel));
#ifdef EMUPLUS_PORT_WEB
	emuRememberFacePixels(filename,skin == &skins[1],nPicW,nPicH,pvBits);
#endif
	skin->bitmap = hBitmap;

	free(pix);
	free(tile);
	#ifdef EMUPLUS_PORT_WEB
	skin->layout = layout;
	skin->pixels = pvBits;
	skin->atlasHeight = nPicH;
#else
	np_face_layout_free(&layout);
#endif
	skin->count = nButtons;
	return TRUE;

oom:
	free(pix);
	free(tile);
fail:
	np_face_layout_free(&layout);
	return FALSE;
}

static void InstallGeometry(BOOL switching)
{
	UINT i;
	nBackgroundX = nBackgroundY = 0;
	nBackgroundW = shown->width;
	nBackgroundH = shown->height;
	nLcdX = shown->lcdX;
	nLcdY = shown->lcdY;
	nLcdZoom = shown->zoomX;
	nLcdyZoom = shown->zoomY;
	CopyMemory(pAnnunciator,shown->ann,sizeof(shown->ann));
	if (!switching)
	{
		CopyMemory(liveButtons,shown->button,shown->count * sizeof(*liveButtons));
		return;
	}
	for (i = 0; i < shown->count; ++i)
	{
		const KmlButton *geometry = &shown->button[i];
		liveButtons[i].nOx = geometry->nOx;
		liveButtons[i].nOy = geometry->nOy;
		liveButtons[i].nCx = geometry->nCx;
		liveButtons[i].nCy = geometry->nCy;
		liveButtons[i].nDx = geometry->nDx;
		liveButtons[i].nDy = geometry->nDy;
	}
}

static void SwapSkins(void)
{
	FaceSkin *previous = shown;
	shown = other;
	other = previous;
}

BOOL FaceApplyKML(LPCTSTR filename, KmlButton *buttons, UINT *count, INT *mul, INT *div)
{
	HDC dc;
	HBITMAP oldBitmap;
	TCHAR preference[2] = {0};
	char error[512];

	if (!shown->face) return !bFaceFailed;
#ifdef EMUPLUS_PORT_WEB
	if (bFacePixelsInvalid) return FALSE;
	// The authored raster establishes the LCD's integer dot pitch and the
	// positions of the annunciators. The web viewport scales the result.
	if (!BuildSkin(shown,buttons,*count,*mul,*div,filename,TRUE)) return FALSE;
#ifdef EMUPLUS_PORT_WEB
	_tcscpy(faceScript,filename);
	faceScaleMul = *mul;
	faceScaleDiv = *div;
	const BOOL rasterAlternate = FALSE;
#else
	const BOOL rasterAlternate = TRUE;
#endif
#else
	if (bFacePixelsInvalid || !BuildSkin(shown,buttons,*count,*mul,*div)) return FALSE;
#endif
	if (other->face)
	{
		np_face_set_compact(other->face,compact);
		if (!np_face_compatible(shown->face,other->face,error,sizeof(error)))
			FaceText(error);
		else if ((!compact || np_face_has_compact(other->face)) &&
#ifdef EMUPLUS_PORT_WEB
		         BuildSkin(other,shown->button,shown->count,*mul,*div,filename,rasterAlternate) &&
#else
		         BuildSkin(other,shown->button,shown->count,*mul,*div) &&
#endif
		         ((shown->width > shown->height && other->width < other->height) ||
		          (shown->width < shown->height && other->width > other->height)) &&
		         shown->zoomX == other->zoomX && shown->zoomY == other->zoomY)
		{
			ScaleSkinSettingsKey(filename,orientationKey);
			ReadSettingsString(_T("Orientation"),orientationKey,_T(""),preference,ARRAYSIZEOF(preference));
#ifdef EMUPLUS_PORT_WEB
			alternateReady = TRUE;
#endif
#ifdef EMUPLUS_PORT_WEB
			if (preference[0] == (other->width > other->height ? _T('L') : _T('P')))
			{
				if (rasterAlternate || BuildSkin(other,shown->button,shown->count,*mul,*div,filename,TRUE))
					SwapSkins();
			}
#else
			if (preference[0] == (other->width > other->height ? _T('L') : _T('P'))) SwapSkins();
#endif
		}
		else
		{
			KmlLog(_T("AlternateFace needs the opposite orientation and matching LCD dots and compact layout."));
			if (other->bitmap) DeleteObject(other->bitmap);
			other->bitmap = NULL;
		}
	}

	dc = CreateCompatibleDC(hWindowDC);
	if (!dc) return FALSE;
	oldBitmap = (HBITMAP) SelectObject(dc,shown->bitmap);
	if (GetCurrentObject(dc,OBJ_BITMAP) != shown->bitmap)
	{
		DeleteDC(dc);
		return FALSE;
	}
	DestroyMainBitmap();
	SetMainBitmap(dc,oldBitmap);
	shown->bitmap = NULL;
	if (hAnnunDC) DestroyAnnunBitmap();
	liveButtons = buttons;
	InstallGeometry(FALSE);
	*count = shown->count;
	if (!bAllowScaling) *mul = *div = 0;
	return TRUE;
}
#ifdef EMUPLUS_PORT_WEB

#endif
#ifdef EMUPLUS_PORT_WEB
BOOL FacePreparePressedKey(UINT id)
{
	np_face_box box;
	INT code;
	bool authored;
	ScalePixel *tile;
	BOOL ok;
	if (id >= shown->count || !shown->pixels) return FALSE;
	if (shown->pressedTile[id]) return TRUE;
	box = KeyCover(&shown->layout, shown->keyOf[id]);
	
	
	np_face_key(shown->face,shown->keyOf[id],&code,&authored);
	tile = malloc((size_t) box.w * box.h * sizeof (*tile));
	if (!tile) return FALSE;
	ok = np_face_paint_key(shown->face, &shown->layout, code, box, (uint32_t *) tile);
	if (ok)
	{
		// BuildSkin laid out this slot in the bottom-up DIB.
		const KmlButton *button = &shown->button[id];
		INT x0 = box.x + (INT)button->nDx - (INT)button->nOx;
		INT y0 = box.y + (INT)button->nDy - (INT)button->nOy;
		INT y;
		for (y = 0; y < box.h; ++y)
		{
			ScalePixel *dst = shown->pixels + (size_t)(shown->atlasHeight - 1 - y0 - y) * shown->width + x0;
			INT x;
			for (x = 0; x < box.w; ++x)
			{
				ScalePixel pixel = tile[(size_t)y * box.w + x];
				if (!authored) pixel = (pixel & 0xff000000u) | ((pixel & 0xfefefeu) >> 1);
				dst[x] = (pixel & 0xff00ff00u) | ((pixel & 0xffu) << 16) | ((pixel >> 16) & 0xffu);
			}
		}
		shown->pressedTile[id] = TRUE;
	}
	free(tile);
	return ok;
}
#endif

BOOL FaceFixedKeyBounds(UINT nId, RECT *bounds)
{
	if (nId >= shown->count) return FALSE;
	*bounds = shown->cover[nId];
	return TRUE;
}

BOOL FaceSkinActive(VOID)
{
	return shown->face != NULL;
}

BOOL FaceAlternateSize(INT *width, INT *height)
{
	#ifdef EMUPLUS_PORT_WEB
	if (!liveButtons || !alternateReady) return FALSE;
#else
	if (!liveButtons || !other->bitmap) return FALSE;
#endif
	if (width) *width = other->width;
	if (height) *height = other->height;
	return TRUE;
}

static FaceFrame *NewFrame(const FaceSkin *skin)
{
	FaceFrame *frame = FaceFrameNew(skin->face,skin->keyOf,skin->count,ARRAYSIZEOF(pAnnunciator));
	if (frame && (sPixelRatio.mul || skin->zoomX != (UINT) ScaleRatioMake(skin->zoomX,skin->zoomY).mul))
	{
		frame->sourceW = skin->width;
		frame->sourceH = skin->height;
	}
	return frame;
}

FaceFrame *FaceSkinStart(VOID)
{
	sFrameFace = NewFrame(shown);
	return sFrameFace;
}

BOOL FaceSwitchOrientation(FaceFrame **frame)
{
	FaceFrame *next = NULL;
	HBITMAP previous;
	if (!FaceAlternateSize(NULL,NULL)) return FALSE;
#ifdef EMUPLUS_PORT_WEB
	if (!other->bitmap && !BuildSkin(other,shown->button,shown->count,faceScaleMul,faceScaleDiv,faceScript,TRUE))
		return FALSE;
#endif
	if (*frame && !(next = NewFrame(other))) return FALSE;
	previous = (HBITMAP) SelectObject(hMainDC,other->bitmap);
	if (!previous)
	{
		FaceFrameFree(next);
		return FALSE;
	}
	shown->bitmap = previous;
	other->bitmap = NULL;
	SwapSkins();
	InstallGeometry(TRUE);
	FaceFrameFree(sFrameFace);
	*frame = sFrameFace = next;
	WriteSettingsString(_T("Orientation"),orientationKey,shown->width > shown->height ? _T("L") : _T("P"));
	return TRUE;
}

VOID FaceSkinStop(VOID)
{
	FaceFrameFree(sFrameFace);
	sFrameFace = NULL;
}
