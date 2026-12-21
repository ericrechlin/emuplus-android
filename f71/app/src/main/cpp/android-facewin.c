// Keep both of the desktop renderer's prepared orientations. Its DIBs
// contain BGRX bytes, while the Android drawing surface consumes RGBA.
#define FaceApplyKML WindowsFaceApplyKML
#include "FACEWIN.C"
#undef FaceApplyKML

#include "android-hpil.h"

static ScaleRect Box(np_face_box b)
{
	ScaleRect r = { b.x, b.y, b.w, b.h };

	return r;
}

static int screenLongEdge;

void SetFaceResolution(int width, int height) {
    screenLongEdge = width > height ? width : height;
}

/* A face DIB is BGRX with the case's coverage in the X byte, inverted (0 is opaque, as a Windows
   DIB has it). The Android canvas takes premultiplied RGBA: the pixels outside the case stay
   transparent, so the theme shows through the rounded corners. */
static unsigned FaceDibToRgba(unsigned bgrx) {
    unsigned a = 255 - (bgrx >> 24), r = (bgrx >> 16) & 255, g = (bgrx >> 8) & 255, b = bgrx & 255;
    if (a == 0) return 0;
    if (a < 255) { r = (r * a + 127) / 255; g = (g * a + 127) / 255; b = (b * a + 127) / 255; }
    return (a << 24) | (b << 16) | (g << 8) | r;
}

static void convertFaceBitmap(HBITMAP bitmap) {
    if (!bitmap) return;
    uint32_t *pixels = (uint32_t *)bitmap->bitmapBits;
    size_t count = (size_t)bitmap->bitmapInfoHeader->biWidth * bitmap->bitmapInfoHeader->biHeight;
    for (size_t i = 0; i < count; i++) {
        pixels[i] = FaceDibToRgba(pixels[i]);
    }
}

// FacePixels can make the 1:1 source image only a few hundred pixels
// wide. Rasterize at an integral multiple of its LCD dots before fitting
// the skin to the screen. Limit the pair's memory footprint on large TVs.
static int screenScale(void) {
    const np_face *face = shown->face;
    int w = np_face_design_width(face), h = np_face_design_height(face);
    if (sPixelRatio.mul) {
        int cols, rows;
        np_face_layout layout = {0};
        if (!np_face_matrix(face,&cols,&rows) || !np_face_resolve(face,w,h,&layout)) return 1;
        int zx = layout.display.w / cols, zy = layout.display.h / rows;
        np_face_layout_free(&layout);
        if (!zx || !zy) return 1;
        ScaleRatio x = ScaleRatioMake(sPixelRatio.mul,zx);
        ScaleRatio y = ScaleRatioMake(sPixelRatio.div,zy);
        ScaleRatio ratio = ScaleRatioCmp(x,y) > 0 ? x : y;
        w = ScaleMulDiv(w,ratio.mul,ratio.div);
        h = ScaleMulDiv(h,ratio.mul,ratio.div);
    }
    int edge = w > h ? w : h, scale = 1;
    while (edge * scale < screenLongEdge && scale < 8 &&
           (int64_t)w * h * (scale + 1) * (scale + 1) <= 3200000)
        scale++;
    return scale;
}

//################
//#
//#    The Large Screen: a skin with a Terminal command
//#
//################

// The slot of the frame FACEWIN.C keeps for the scalable window: the view of
// the Large Screen makes the frame of the keyboard layout the user chose there
// (FaceTerminalFrame), as the window of the Windows program does.
FaceFrame **AndroidFrameSlot(void) { return &sFrameFace; }
FaceFrame *AndroidFrame(void) { return sFrameFace; }

// The scale of the picture: the long edge of the artwork reaches the long
// edge of the screen, within the same memory limit as the other faces
INT AndroidTerminalScale(void) {
    INT w = np_face_design_width(shown->face), h = np_face_design_height(shown->face);
    INT edge = w > h ? w : h, scale = 1;
    while (edge * scale < screenLongEdge && scale < 8 &&
           (int64_t)w * h * (scale + 1) * (scale + 1) <= 3200000)
        scale++;
    return scale;
}

// The picture of a terminal skin, as BuildSkin() makes the one of a bitmap
// skin: the face of the frame of the Large Screen in the window at the scale
// of the screen, and below it the strip with every key as pressed and every
// annunciator. The glass is left to the view (android-terminal.c): it paints
// the screen of the HP-IL video device there.
static BOOL BuildTerminalSkin(FaceSkin *skin, INT scale)
{
	FaceFrame *ff = sFrameFace;
	KmlButton *pButton = skin->button;
	FaceTile aKey[256], aAnn[ARRAYSIZEOF(pAnnunciator)];
	ScalePixel *pix, *tile;
	np_face_box box;
	HBITMAP hBitmap;
	VOID *pvBits = NULL;
	BITMAPINFO bmi;
	INT nPicW, nFaceH, nPicH, nRow, nX, nY, nTile, i, k, code, y, n;
	bool bDown;

	if (ff == NULL || ff->face == NULL || scale < 1 || skin->count > ARRAYSIZEOF(skin->button)) return FALSE;
	// the view of the face at the scale of the screen: its frame is laid out for it
	nPicW = ScaleMulDiv(np_face_design_width(ff->face),scale,1);
	nFaceH = ScaleMulDiv(ff->viewHeight,nPicW,np_face_design_width(ff->face));
	if (!AndroidTerminalLayout(ff,nPicW,nFaceH)) return FALSE;

	// The buttons: the keys of the face in the view, and their tile below
	nY = nFaceH;
	nRow = 0;
	nX = 0;
	nTile = 1;
	for (i = 0; i < (INT) skin->count; ++i)
	{
		ScaleRect pos = ff->btn[i].pos, cover = ff->btn[i].cover;	// empty when the layout crops the key out

		pButton[i].nCx = pButton[i].nCy = 0;
		pButton[i].nDx = pButton[i].nDy = 0;
		SetRect(&skin->cover[i],0,0,0,0);
		if (ScaleIsEmpty(pos) || ScaleIsEmpty(cover)) continue;
		k = ff->btn[i].key;
		box = KeyCover(&ff->layout,k);
		if (box.w <= 0 || box.w > nPicW || box.h <= 0 || box.h > nFaceH) return FALSE;
		pButton[i].nOx = (UINT) pos.x;
		pButton[i].nOy = (UINT) pos.y;
		pButton[i].nCx = (UINT) pos.w;
		pButton[i].nCy = (UINT) pos.h;
		SetRect(&skin->cover[i],cover.x,cover.y,cover.x + cover.w,cover.y + cover.h);
		aKey[i] = PlaceTile(cover.w,cover.h,&nX,&nY,&nRow,nPicW);
		// Down: the key box inside its tile
		pButton[i].nDx = (UINT) (aKey[i].x + pos.x - cover.x);
		pButton[i].nDy = (UINT) (aKey[i].y + pos.y - cover.y);
		if (cover.w * cover.h > nTile) nTile = cover.w * cover.h;
	}

	// The annunciators: where the frame puts them (a strip of their own on the bezel), and a tile per one
	for (i = 0; i < (INT) ARRAYSIZEOF(pAnnunciator); ++i)
	{
		skin->ann[i].nCx = skin->ann[i].nCy = 0;
		skin->ann[i].nOx = skin->ann[i].nOy = 0;
		skin->ann[i].nDx = skin->ann[i].nDy = 0;
		if (i >= ff->nAnn || ff->ann[i].index < 0) continue;
		box = ff->layout.ann[ff->ann[i].index];
		if (box.w <= 0 || box.h <= 0) continue;
		if (box.w > nPicW || box.h > nFaceH) return FALSE;
		skin->ann[i].nOx = (UINT) ff->ann[i].box.x;
		skin->ann[i].nOy = (UINT) ff->ann[i].box.y;
		skin->ann[i].nCx = (UINT) box.w;
		skin->ann[i].nCy = (UINT) box.h;
		aAnn[i] = PlaceTile(box.w,box.h,&nX,&nY,&nRow,nPicW);
		skin->ann[i].nDx = (UINT) aAnn[i].x;
		skin->ann[i].nDy = (UINT) aAnn[i].y;
		if (box.w * box.h > nTile) nTile = box.w * box.h;
	}
	nPicH = nY + nRow;
	if (!FaceFrameSizeValid(nPicW,nPicH)) return FALSE;

	// The picture: the face as the frame shows it, then the strip
	n = nPicW * nPicH;
	pix = (ScalePixel *) malloc((size_t) n * sizeof(*pix));
	tile = (ScalePixel *) malloc((size_t) nTile * sizeof(*tile));
	if (pix == NULL || tile == NULL)
	{
		free(pix);
		free(tile);
		return FALSE;
	}
	ZeroMemory(pix,(size_t) n * sizeof(*pix));
	for (y = 0; y < nFaceH; ++y)
		CopyMemory(pix + (size_t) y * nPicW,FaceArtworkRow(ff,y),(size_t) nPicW * sizeof(ScalePixel));
	for (i = 0; i < (INT) skin->count; ++i)
	{
		if (skin->button[i].nCx == 0) continue;
		k = ff->btn[i].key;
		box = KeyCover(&ff->layout,k);
		np_face_key(ff->face,k,&code,&bDown);
		if (!np_face_paint_key(ff->face,&ff->layout,code,box,(uint32_t *) tile)) goto fail;
		if (!bDown)								// no artwork of its own: half the brightness, as Nonpareil presses a key
			for (n = 0; n < box.w * box.h; ++n) tile[n] = (tile[n] & 0xfefefe) >> 1;
		CopyTile(pix,nPicW,tile,(INT) box.w,(INT) box.h,aKey[i].x,aKey[i].y);
	}
	for (i = 0; i < (INT) ARRAYSIZEOF(pAnnunciator); ++i)
	{
		if (skin->ann[i].nCx == 0) continue;
		if (!np_face_paint_annunciator(ff->face,&ff->layout,ff->ann[i].index,(uint32_t *) tile)) goto fail;
		// the coverage of the ink as a byte: the view blends it in its own color
		for (n = 0; n < (INT) skin->ann[i].nCx * (INT) skin->ann[i].nCy; ++n)
		{
			INT g = 255 - (INT) (tile[n] >> 24);
			tile[n] = (ScalePixel) (g * 0x010101);
		}
		CopyTile(pix,nPicW,tile,(INT) skin->ann[i].nCx,(INT) skin->ann[i].nCy,(INT) skin->ann[i].nDx,(INT) skin->ann[i].nDy);
	}
	for (n = 0; n < nPicW * nPicH; ++n) pix[n] &= 0xFFFFFF;	// opaque, as a pixel of a DIB

	// A 32 bit DIB section, bottom up, as the main bitmap of the script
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
		goto fail;
	}
	for (y = 0; y < nPicH; ++y)
		CopyMemory((LPBYTE) pvBits + (size_t) (nPicH - 1 - y) * nPicW * sizeof(ScalePixel),
				   pix + (size_t) y * nPicW,(size_t) nPicW * sizeof(ScalePixel));
	skin->bitmap = hBitmap;

	// The glass is not a dot matrix here: the LCD rectangle is the glass of the face, one pixel per dot
	{
		ScaleRect display = Box(ff->layout.display);

		skin->width = (UINT) nPicW;
		skin->height = (UINT) nFaceH;
		skin->lcdX = (UINT) display.x;
		skin->lcdY = (UINT) (display.y - ff->topPixels);
		skin->zoomX = skin->zoomY = 1;
	}
	free(pix);
	free(tile);
	return TRUE;

fail:
	free(pix);
	free(tile);
	return FALSE;
}

// A skin with a Terminal command after WindowsFaceApplyKML(): its picture is
// the view of the Large Screen instead of the fixed face. The geometry of the
// script (its buttons, their IDs) is the one WindowsFaceApplyKML() made of
// the whole face; the rectangles come from the frame of the view.
BOOL AndroidTerminalApplyKML(INT scale)
{
	HDC dc;
	HBITMAP oldBitmap;
	BOOL ok;

	if (!AndroidTerminalStart()) return FALSE;
	// The Large Screen has no second orientation: its keyboard layouts take the place of one
	if (other->face)
	{
		if (other->bitmap) DeleteObject(other->bitmap);
		other->bitmap = NULL;
	}
	ok = BuildTerminalSkin(shown,scale);
	if (!ok) return FALSE;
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
	convertFaceBitmap((HBITMAP)GetCurrentObject(hMainDC,OBJ_BITMAP));
	InstallGeometry(FALSE);
	AndroidTerminalSkinChanged();
	return TRUE;
}

BOOL FaceApplyKML(LPCTSTR filename, KmlButton *buttons, UINT *count, INT *mul, INT *div) {
    INT cols, rows;
    BOOL terminal = FaceTerminalSize(&cols,&rows);
    INT scale;
    if (shown->face && !*mul) { *mul = terminal ? AndroidTerminalScale() : screenScale(); *div = 1; }
    scale = *mul;
    // The base geometry of a terminal skin is read at its source size; its picture is made below at the scale of the screen
    if (terminal) *mul = *div = 1;
    BOOL ok = WindowsFaceApplyKML(filename,buttons,count,mul,div);
    if (ok && terminal) {
        *mul = scale;
        ok = AndroidTerminalApplyKML(scale);
    }
    // AndroidTerminalApplyKML() converted the picture of a Large Screen skin already; a second
    // conversion would swap its red and blue again (the f and g keys, the glass colors)
    if (ok && shown->face && !terminal) {
        convertFaceBitmap((HBITMAP)GetCurrentObject(hMainDC,OBJ_BITMAP));
        convertFaceBitmap(other->bitmap);
    }
    return ok;
}
