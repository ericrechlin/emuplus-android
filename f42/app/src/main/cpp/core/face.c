//
//   face.c
//
//   A .face skin in the resizable KML window: the frame. See face.h.
//
//   The face is resolved and rasterised once per client size (FaceFrameLayout).
//   A frame is the picture of the face at that size; FaceFramePaint() copies
//   the rectangle asked for from it, then draws over it the dot matrix, the
//   text of the annunciators that are on, blended in their ink, and the
//   buttons that are pressed. Nothing of the vectors is evaluated in a frame,
//   so a frame costs what its rectangle has in pixels, whatever the face.
//
//   Free software, under the terms of the GNU General Public License as
//   published by the Free Software Foundation: version 2 of the License, or
//   (at your option) any later version.  It comes without any warranty.
//

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "FACE.H"
#include "face/face_raster.h"


//################
//#
//#    The frame
//#
//################

FaceFrame *FaceFrameNew(const np_face *face, const int *keyOf, int nBtn, int nAnn)
{
	FaceFrame *ff = calloc(1, sizeof *ff);
	int i;

	if (ff == NULL) return NULL;
	ff->face = face;
	ff->keys = np_face_key_count(face);
	ff->nBtn = nBtn;
	ff->nAnn = nAnn;
	ff->btn = calloc(nBtn, sizeof *ff->btn);
	ff->view = calloc(nBtn, sizeof *ff->view);
	ff->ann = calloc(nAnn, sizeof *ff->ann);
	ff->down = calloc(ff->keys, sizeof *ff->down);
	ff->tile = calloc(ff->keys, sizeof *ff->tile);
	if (ff->btn == NULL || ff->view == NULL || ff->ann == NULL || ff->down == NULL || ff->tile == NULL)
	{
		FaceFrameFree(ff);
		return NULL;
	}
	for (i = 0; i < ff->keys; ++i) np_face_key(face, i, NULL, &ff->down[i]);
	for (i = 0; i < nBtn; ++i) ff->btn[i].key = keyOf != NULL ? keyOf[i] : -1;
	for (i = 0; i < nAnn; ++i) ff->ann[i].index = -1;
	return ff;
}

void FaceFrameFree(FaceFrame *ff)
{
	if (ff == NULL) return;
	FaceFrameInvalidate(ff);
	free(ff->btn);
	free(ff->view);
	free(ff->ann);
	free(ff->down);
	free(ff->tile);
	free(ff);
	return;
}

void FaceFrameInvalidate(FaceFrame *ff)
{
	int i;

	if (ff == NULL) return;
	for (i = 0; i < ff->keys && ff->tile != NULL; ++i)
	{
		free(ff->tile[i]);
		ff->tile[i] = NULL;
	}
	for (i = 0; i < ff->nAnn && ff->ann != NULL; ++i)
	{
		free(ff->ann[i].cov);
		ff->ann[i].cov = NULL;
	}
	free(ff->pix);
	ff->pix = NULL;
	np_face_layout_free(&ff->layout);
	ff->w = ff->h = 0;
	return;
}

int FaceFrameSizeValid(int w, int h)
{
	// Bound both render time and 32-bit pixel allocations.
	return w > 0 && h > 0 && w <= 16384 && h <= 16384 && w <= (64 * 1024 * 1024) / h;
}

// Resolve the face for a client area of w x h and rasterise it. 1 when the
// frame holds that size afterwards
static int FaceFrameResize(FaceFrame *ff, int w, int h)
{
	np_face_layout layout;
	ScalePixel *pix;
	size_t n, i;

	if (ff->pix != NULL && ff->w == w && ff->h == h) return 1;
	if (!FaceFrameSizeValid(w, h) || !np_face_resolve(ff->face, w, h, &layout)) return 0;
	n = (size_t) w * h;
	pix = malloc(n * sizeof *pix);
	if (pix == NULL || !np_face_paint(ff->face, &layout, (uint32_t *) pix))
	{
		free(pix);
		np_face_layout_free(&layout);
		return 0;
	}
#ifdef EMUPLUS_PORT_ANDROID
	for (i = 0; i < n; ++i) pix[i] = (pix[i] & 0xFFFFFF) | (~pix[i] & 0xFF000000);	// the case's coverage rides in the unused byte, inverted: 0 is opaque, as a DIB has it
#else
	for (i = 0; i < n; ++i) pix[i] &= 0xFFFFFF;	// opaque, as a pixel of a 32 bit DIB
#endif
	FaceFrameInvalidate(ff);
	ff->layout = layout;
	ff->pix = pix;
	ff->w = w;
	ff->h = h;
	return 1;
}

static ScalePixel *Pixel(const ScaleSurface *s, int x, int y)
{
	return s->pix + (ptrdiff_t) y * s->pitch + x;
}

static ScaleRect Box(np_face_box b)
{
	ScaleRect r;

	r.x = b.x;
	r.y = b.y;
	r.w = b.w;
	r.h = b.h;
	return r;
}

//################
//#
//#    What the frame shows of the script
//#
//################

void FaceImportButtons(ScaleButton *btn, int nBtn, const ScaleFrame *f)
{
	FaceFrame *ff = f->face;
	int i;

	for (i = 0; i < nBtn && i < ff->nBtn; ++i)
	{
		int k = ff->btn[i].key;
		ScaleRect pos;

		if (k < 0 || k >= ff->keys || ff->w != f->out->w || ff->h != f->out->h) continue;
		// a key mostly over the LCD follows the screen where the dots take whole pixels
		if (btn[i].onLcd && (ff->sourceW || f->layout.levelX)) pos = ScaleMapRect(&f->lcdMap, btn[i].pos);
		else pos = Box(ff->layout.key[k]);
		btn[i].pos = pos;
		btn[i].onLcd = 0;						// already in client pixels, including LCD softkeys
		ff->btn[i].pos = pos;
		btn[i].onLcd = 0;						// already in client pixels, including LCD softkeys
		ff->btn[i].cover = ff->layout.key_cover[k].w > 0 ? Box(ff->layout.key_cover[k]) : pos;
	}
	return;
}

void FaceImportAnnunciators(ScaleAnnunciator *ann, int nAnn, const ScaleFrame *f)
{
	FaceFrame *ff = f->face;
	int i, j;

	for (i = 0; i < nAnn && i < ff->nAnn; ++i)
	{
		ScaleRect none = { 0, 0, 0, 0 };
		np_face_box b;

		ff->ann[i].index = -1;
		// ann[i] is entry i of pAnnunciator[], Annunciator i + 1 of a script: the
		// face numbers its annunciators as a KML does, from 1
		for (j = 0; j < ff->layout.ann_count; ++j)
			if (ff->layout.ann_index[j] == i + (ff->layout.digit_count == 0)) break;
		if (j == ff->layout.ann_count || ff->w != f->out->w || ff->h != f->out->h)
		{
			ann[i].pos = none;
			continue;
		}
		if (f->lcd.segmentDigits != NULL && ff->segmentGlassW)
		{
			// Use design geometry even at tiny sizes: the face's minimum
			// text size would otherwise grow adjoining electrodes together.
			ScaleRect glyph = ScaleMapRect(&f->lcdMap, ann[i].pos);
			ScaleRatio scale = f->lcdMap.rx;
			if (i < 9 && f->segmentCell.w)
				glyph.x += (f->layout.x+128)/256 - ScaleMapX(&f->lcdMap,f->segmentCell.x);
			b.x = glyph.x - ff->layout.display.x - 1;
			b.y = glyph.y - ff->layout.display.y - 1;
			b.w = glyph.w + 2;
			b.h = glyph.h + 2;
			ff->layout.ann[j] = b;
			free(ff->ann[i].cov);
			ff->ann[i].cov = NULL;
			ff->layout.ann_yscale[j] = ff->ann[i].designYScale * f->lcdMap.ry.mul / f->lcdMap.ry.div
			                           * scale.div / scale.mul;
			ff->layout.ann_size[j] = ff->ann[i].designSize * scale.mul / scale.div;
		}
		b = ff->layout.ann[j];				// relative to the display origin
		ff->ann[i].box = Box(b);
		ff->ann[i].box.x += ff->layout.display.x;
		ff->ann[i].box.y += ff->layout.display.y;
		ff->ann[i].index = j;
		ann[i].pos = ff->ann[i].box;
	}
	return;
}

//################
//#
//#    Layout and painting
//#
//################

void FaceFrameLayout(ScaleFrame *f, int smooth)
{
  ScaleRect lit_1;
  ScaleRect lit_2;
	FaceFrame *ff = f->face;
	ScaleLcdLayout *l = &f->layout;
	ScaleRect none = { 0, 0, 0, 0 }, matrix;

	l->levelX = l->levelY = 0;
	l->area = l->rect = none;
	l->x = l->y = l->stepX = l->stepY = l->pitch = 0;
	f->lcdMap = f->map;						// a softkey follows the window unless the dots do not
	if (!FaceFrameResize(ff, f->out->w, f->out->h)) return;
	if (f->lcd.kind == SCALE_LCD_ART)
	{
		ScaleRect glass = Box(ff->layout.display);
		if (ff->segmentGlassW > 0 && ff->segmentGlassH > 0)
		{
			ScaleLayoutSegments(f,glass,ff->segmentGlassW,ff->segmentGlassH);
		}
		else if (!ScaleIsEmpty(f->lcd.src))
		{
			ScaleRatio x = ScaleRatioMake(glass.w, f->lcd.src.w);
			ScaleRatio y = ScaleRatioMake(glass.h, f->lcd.src.h);
			ScaleRatio scale = ScaleRatioCmp(x, y) < 0 ? x : y;
			int w = ScaleMulDiv(f->lcd.src.w, scale.mul, scale.div);
			int h = ScaleMulDiv(f->lcd.src.h, scale.mul, scale.div);

			l->area = l->rect = (memset(&lit_1, 0, sizeof lit_1), lit_1.x = glass.x + (glass.w - w) / 2, lit_1.y = glass.y + (glass.h - h) / 2, lit_1.w = w, lit_1.h = h, lit_1);
		}
		return;
	}
	matrix = f->stretchPixels ? Box(ff->layout.display) : Box(ff->layout.dm_matrix);
	if (ff->sourceW > 0)
	{
		ScaleRect display = Box(ff->layout.display);
		ScaleRatio x = ScaleRatioMake(ff->w, ff->sourceW);
		ScaleRatio y = ScaleRatioMake(ff->h, ff->sourceH);
		ScaleRatio scale = ScaleRatioCmp(x, y) < 0 ? x : y;
		ScaleRatio pixel = ScaleRatioMake(f->lcd.zoomX, f->lcd.zoomY);
		int units = f->lcd.zoomX / pixel.mul;
		int level = ScaleMulDiv(units, scale.mul, scale.div);
		int exact = level > 0 &&
		            ff->w == ScaleMulDiv(ff->sourceW, level, units) &&
		            ff->h == ScaleMulDiv(ff->sourceH, level, units);
		int w, h;

		// Reverse the window-size rounding at whole LCD zooms.
		if (exact) scale = ScaleRatioMake(level, units);
		if (!f->stretchPixels || exact) x = y = scale;
		w = ScaleMulDiv(f->lcd.cols * f->lcd.zoomX, x.mul, x.div);
		h = ScaleMulDiv(f->lcd.rows * f->lcd.zoomY, y.mul, y.div);

		// Center the scaled matrix in the glass. Derive its size from the
		// source LCD pixels so a smaller exact level (e.g. 2 x 3 from 8 x 12)
		// still works, and a variant can use a different aspect than the glass.
		// Rounded artwork edges can leave the glass one pixel short.
		if (w > display.w + exact) w = display.w;
		if (h > display.h + exact) h = display.h;
		matrix = (memset(&lit_2, 0, sizeof lit_2), lit_2.x = display.x + (display.w - w) / 2, lit_2.y = display.y + (display.h - h) / 2, lit_2.w = w, lit_2.h = h, lit_2);
	}
	if (ScaleIsEmpty(matrix))
		ScaleLayoutMatrix(f, Box(ff->layout.display), smooth);
	else
	{
		ScaleLayoutMatrix(f, matrix, smooth);
		l->area = ScaleUnion(Box(ff->layout.display), matrix);
		f->lcdMap.rx = ScaleRatioMake(l->rect.w, f->lcd.src.w);
		f->lcdMap.ry = ScaleRatioMake(l->rect.h, f->lcd.src.h);
		f->lcdMap.srcX = f->lcd.src.x;
		f->lcdMap.srcY = f->lcd.src.y;
		f->lcdMap.clientX = l->rect.x;
		f->lcdMap.clientY = l->rect.y;
	}
	return;
}

// The ink of annunciator i of the script, rasterised at this size the first
// time it is lit. 1 when it is there
static int FaceAnnunciatorInk(FaceFrame *ff, int i)
{
	FaceAnnunciator *a = &ff->ann[i];
	uint32_t *ink;
	size_t n, p;

	if (a->cov == NULL)
	{
		if (!FaceFrameSizeValid(a->box.w, a->box.h)) return 0;
		n = (size_t) a->box.w * a->box.h;
		ink = malloc(n * sizeof *ink);
		a->cov = malloc(n);
		if (ink == NULL || a->cov == NULL)
		{
			free(ink);
			free(a->cov);
			a->cov = NULL;
			return 0;
		}
		// the text as black ink whose alpha is its coverage: kept as a byte per pixel
		if (!np_face_paint_annunciator(ff->face, &ff->layout, a->index, ink))
		{
			free(ink);
			free(a->cov);
			a->cov = NULL;
			return 0;
		}
		for (p = 0; p < n; ++p) a->cov[p] = (unsigned char) (ink[p] >> 24);
		a->stride = a->box.w;
		free(ink);
	}
	return 1;
}

// The cover of key k with the key pressed, rasterised at this size the first
// time it is pressed. 1 when it is there
static int FaceKeyTile(FaceFrame *ff, int k)
{
	np_face_box cover;
	ScaleRect c = ff->btn[0].cover;
	int i, code;
	ScalePixel *tile;

	for (i = 0; i < ff->nBtn; ++i)
		if (ff->btn[i].key == k) c = ff->btn[i].cover;
	cover.x = c.x;
	cover.y = c.y;
	cover.w = c.w;
	cover.h = c.h;
	if (!FaceFrameSizeValid(cover.w, cover.h)) return 0;
	tile = malloc((size_t) cover.w * cover.h * sizeof *tile);
	if (tile == NULL) return 0;
	np_face_key(ff->face, k, &code, NULL);
	if (!np_face_paint_key(ff->face, &ff->layout, code, cover, (uint32_t *) tile))
	{
		free(tile);
		return 0;
	}
	ff->tile[k] = tile;
	return 1;
}

static void FacePaintAnnunciator(FaceFrame *ff, const ScaleFrame *f, int i, int offset, ScalePixel color, const ScaleRect *r)
{
	FaceAnnunciator *a = &ff->ann[i];

	ScaleRect box = a->box;
	box.x += offset;
	if (a->index < 0 || ScaleIsEmpty(ScaleIntersect(box, *r))) return;
	if (!FaceAnnunciatorInk(ff, i)) return;
	ScaleBlendInk(f->out, r, box.x, box.y, a->cov, a->stride, box.w, box.h, color);
	return;
}

static void FacePaintButton(FaceFrame *ff, const ScaleFrame *f, int i, const ScaleRect *r)
{
	const ScaleButton *b = &f->btn[i];
	FaceButton *k = &ff->btn[i];
	ScaleRect all;
	all.x = 0;
	all.y = 0;
	all.w = f->out->w;
	all.h = f->out->h;

	if (b->type != 0)
	{
		// the KML button types over the picture: the frame as PaintButton()
		// reads it, with the buttons and the skin in client pixels
		ScaleSurface raster;
		ScaleFrame view = *f;
		int j;

		for (j = 0; j < ff->nBtn; ++j)
		{
			ff->view[j] = f->btn[j];
			ff->view[j].onLcd = 0;
		}
		raster.pix = ff->pix;
		raster.w = ff->w;
		raster.h = ff->h;
		raster.pitch = ff->w;
		view.map.rx = view.map.ry = ScaleRatioMake(1, 1);
		view.map.srcX = view.map.srcY = view.map.clientX = view.map.clientY = 0;
		view.bg = &raster;
		view.bgRect = all;
		view.sprites = NULL;
		view.btn = ff->view;
		view.face = NULL;
		ScalePaintButton(&view, i, r);
		return;
	}

	// Type 0, the key of a bitmap script: the artwork of its Down rectangle.
	// A key with "when key" items has its pressed artwork, painted as the
	// whole face paints it; any other is pressed as Nonpareil presses a key:
	// half the brightness of what lies there
	if (k->key >= 0 && ff->down[k->key])
	{
		ScaleRect c = ScaleIntersect(k->cover, *r);
		int y;

		if (ScaleIsEmpty(c)) return;
		if (ff->tile[k->key] == NULL && !FaceKeyTile(ff, k->key)) return;
		for (y = c.y; y < c.y + c.h; ++y)
			memcpy(Pixel(f->out, c.x, y),
				   ff->tile[k->key] + (size_t) (y - k->cover.y) * k->cover.w + c.x - k->cover.x,
				   (size_t) c.w * sizeof(ScalePixel));
		return;
	}
	{
		ScaleRect c = ScaleIntersect(k->cover, *r);
		int x, y;

		for (y = c.y; y < c.y + c.h; ++y)
		{
			ScalePixel *p = Pixel(f->out, c.x, y);

			for (x = 0; x < c.w; ++x, ++p) *p = (*p & 0xfefefe) >> 1;
		}
	}
	return;
}

// The face as it was rasterised for the frame's size, with the renderer's own alpha (the straight alpha of the
// case's coverage: transparent outside it), or NULL when there is none of this size.
const ScalePixel *FaceFrameBase(const ScaleFrame *f)
{
	FaceFrame *ff = f->face;

	if (ff == NULL || ff->pix == NULL || f->out == NULL || ff->w != f->out->w || ff->h != f->out->h) return NULL;
	return ff->pix;
}

void FaceFramePaint(const ScaleFrame *f, const ScaleRect *client)
{
	FaceFrame *ff = f->face;
	ScaleSurface *out = f->out;
	ScaleRect all;
	ScaleRect r;
	int i, y;
	all.x = 0;
	all.y = 0;
	all.w = out->w;
	all.h = out->h;
	r = ScaleIntersect(*client, all);
	

	if (ScaleIsEmpty(r) || ff->pix == NULL || ff->w != out->w || ff->h != out->h) return;

	// the face as it was rasterised for this size
	for (y = r.y; y < r.y + r.h; ++y)
		memcpy(Pixel(out, r.x, y), ff->pix + (size_t) y * ff->w + r.x, (size_t) r.w * sizeof(ScalePixel));

	// over it, as WM_PAINT draws a bitmap skin: the LCD, the annunciators
	// that are on, the buttons that are pressed
	if (f->lcd.kind == SCALE_LCD_DOTS && f->lcd.dots != NULL && f->lcd.cells <= 1)
	{
		ScaleLcdLayout lcd = f->layout;
		// The glass uses one contrast colour even when the matrix occupies only part of it.
		if (f->lcd.rowOn == NULL && (ff->sourceW > 0 || !ScaleIsEmpty(Box(ff->layout.dm_matrix))))
			lcd.rect = lcd.area;
		ScalePaintDots(out, &r, &f->lcd, &lcd);
	}
	else if (f->lcd.kind == SCALE_LCD_ART && f->lcd.segmentDigits != NULL)
	{
		ScaleRatio scale = f->lcdMap.rx;
		ScaleRect clip = ScaleIntersect(r, f->layout.area);
		for (i = 0; i < f->nAnn; ++i)
		{
			unsigned digits = f->lcd.segmentDigits[i];
			int d;
			for (d = 0; digits; ++d, digits >>= 1)
				if (digits & 1)
					FacePaintAnnunciator(ff, f, i, f->segmentCell.w ? (d*f->layout.pitch+128)/256 : ScaleMulDiv(d * f->lcd.cellPitch, scale.mul, scale.div),
					                     f->lcd.on, &clip);
		}
	}
	else if (f->lcd.kind == SCALE_LCD_ART && f->lcd.art != NULL)
	{
		ScaleRect source;
		source.x = 0;
		source.y = 0;
		source.w = f->lcd.art->w;
		source.h = f->lcd.art->h;
		ScaleResample(out, &r, &f->layout.area, f->lcd.art, &source);
	}
	for (i = 0; i < f->nAnn; ++i)
	{
		if (f->ann[i].on) FacePaintAnnunciator(ff, f, i, 0, f->ann[i].color, &r);
	}
	for (i = 0; i < f->nBtn; ++i)
	{
		if (f->btn[i].pressed && f->btn[i].type != 2) FacePaintButton(ff, f, i, &r);
	}
	return;
}

//################
//#
//#    The window
//#
//################

ScaleRect FaceLcdRect(const ScaleFrame *f, ScaleRect skin)
{
	ScaleRect out;
	const np_face_layout *L = &f->face->layout;

	if (f->lcd.kind == SCALE_LCD_ART) return f->layout.area;
	if (f->face->sourceW > 0 || f->layout.levelX || !ScaleIsEmpty(Box(L->dm_matrix)))
		return ScaleMapRect(&f->lcdMap, skin);
	out.x = (int) lround(L->ox + skin.x * L->sx);
	out.y = (int) lround(L->oy + skin.y * L->sy);
	out.w = (int) lround(L->ox + (skin.x + skin.w) * L->sx) - out.x;
	out.h = (int) lround(L->oy + (skin.y + skin.h) * L->sy) - out.y;
	return out;
}
