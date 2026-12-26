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
#include "TERMFONT.H"							// the font of the screen of the HP-IL video device
#include "face/face_raster.h"
#include "third_party/terminus/TERMINUS.H"
#include "TERMKEY.H"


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
	ff->down = calloc(ff->keys ? ff->keys : 1, sizeof *ff->down);
	ff->tile = calloc(ff->keys ? ff->keys : 1, sizeof *ff->tile);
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
  ScaleRect lit_1;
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
	free(ff->termInk);
	ff->termInk = NULL;
	free(ff->pix);
	ff->pix = NULL;
	np_face_layout_free(&ff->layout);
	ff->w = ff->h = 0;
	ff->hintStrip = (memset(&lit_1, 0, sizeof lit_1), lit_1.x = 0, lit_1.y = 0, lit_1.w = 0, lit_1.h = 0, lit_1);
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
	for (i = 0; i < n; ++i) pix[i] &= 0xFFFFFF;	// opaque, as a pixel of a 32 bit DIB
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

static int FaceArtworkHeight(const FaceFrame *ff, int width, int height)
{
	if (!ff->viewHeight) return height;
	if (ff->bottomRim && !ff->rowsCropped)
	{
		int designWidth = np_face_design_width(ff->face);
		int proportional = ScaleMulDiv(ff->viewHeight,width,designWidth);

		// Take the proportional collapsed face from the same raster as the
		// full face. Rounding the shorter client height can change its scale.
		if (abs(height - proportional) <= 1)
		{
			int fullView = ff->designHeight - ff->rowsOmitted;
			int fullHeight = ScaleMulDiv(fullView,width,designWidth);
			return ScaleMulDiv(fullHeight,ff->designHeight,fullView);
		}
	}
	return ScaleMulDiv(height,ff->designHeight,ff->viewHeight);
}

static int FaceVisibleY(const FaceFrame *ff, int y)
{
	int removed;
	y -= ff->topPixels;
	removed = y - ff->omitAt;

	if (removed <= 0) return y;
	return y - (removed < ff->omitPixels ? removed : ff->omitPixels);
}

static ScaleRect FaceVisibleBox(const FaceFrame *ff, ScaleRect r)
{
	r.h = FaceVisibleY(ff,r.y + r.h) - FaceVisibleY(ff,r.y);
	r.y = FaceVisibleY(ff,r.y);
	return r;
}

const ScalePixel *FaceArtworkRow(const FaceFrame *ff, int y)
{
	int artY = y + ff->topPixels + (y >= ff->omitAt ? ff->omitPixels : 0);

	// In the collapsed view reuse the full face's bottom case artwork.
	if (ff->bottomRim && y >= ff->rimAt)
		artY = ff->rimSource + y - ff->rimAt;
	// Rounding the strip and the canvas can differ by one row.
	if (artY >= ff->h) artY = ff->h - 1;
	return ff->pix + (size_t) artY * ff->w;
}

static ScaleRect FaceHintStrip(const FaceFrame *ff, int height, int offset)
{
	const np_face_layout *layout = &ff->layout;
	ScaleRect r = Box(layout->display);
	int top = r.y + r.h;

	if (!offset) offset = 75;

	r.y = top + (int) lround(offset * layout->sy);
	r.h = top + (int) lround((offset + height) * layout->sy) - r.y;
	return r;
}

static void FaceFitTerminalAnnunciators(np_face_layout *layout, int stripY)
{
	// The glass trim reaches one design unit below the display. Leave a
	// pixel of bezel on each side, allowing for the artwork's rounding.
	int top = layout->display.h + (int)ceil(layout->sy + 0.5) + 1;
	int bottom = stripY - layout->display.y - 2;
	int height = bottom - top;

	int i;
	if (height < 1) return;
	for (i = 0; i < layout->ann_count; ++i)
	{
		np_face_box *box = &layout->ann[i];
		int center = box->y + box->h / 2;

		// A terminal skin can also have indicators elsewhere on its case.
		if (center < layout->display.h || center >= stripY - layout->display.y) continue;
		if (box->h > height)
		{
			layout->ann_yscale[i] *= (double) height / box->h;
			box->h = height;
		}
		box->y = (int) fmax(top, fmin(center - box->h / 2, bottom - box->h));
	}
}

ScaleRect FaceHintBounds(const FaceFrame *ff, int hint)
{
	ScaleRect r = ff->hintStrip;
	int start = r.w * (hint - 1) / 12;

	r.x += start;
	r.w = r.w * hint / 12 - start;
	return r;
}

typedef struct { double top, bottom; } HintInk;

static void FaceIncludeHintInk(HintInk *ink, const np_raster_font *font, const char *text, double offset)
{
	double top, bottom;

	np_raster_text_vertical_bounds(font,text,&top,&bottom);
	ink->top = fmin(ink->top,top + offset);
	ink->bottom = fmax(ink->bottom,bottom + offset);
}

static double FaceHintEm(HintInk ink, int height, double preferred)
{
	// Leave room for fractional antialiasing at the line edges.
	double inkHeight = ink.bottom - ink.top;
	return inkHeight > 0 ? fmin(preferred,fmax(1,height - 1) / inkHeight) : preferred;
}

// The HP-71B's shifted cursor legends use the same chevrons as the primary
// legends, with a short bar on the side the key moves to.
static double FaceNavigationHints(const np_raster_font fonts[2], ScaleRect strip,
                                  int top, double preferred, np_face_draw *items, int *count)
{
  np_face_draw lit_2;
  np_face_draw lit_3;
  np_face_draw lit_4;
  np_face_draw lit_5;
	enum { NO_BAR, LEFT_BAR, RIGHT_BAR, TOP_BAR, BOTTOM_BAR };
	static const struct {
		const char *label, *arrow, *fallback;
		int bar;
	} hints[] = {
		{"Esc: ATTN",NULL,NULL,NO_BAR},
		{"Ctrl-Del: -LINE",NULL,NULL,NO_BAR},
		{"Ctrl-Enter: CMDS",NULL,NULL,NO_BAR},
		{"Home: ","\xee\x84\x80","|<",LEFT_BAR},
		{"End: ","\xee\x84\x81",">|",RIGHT_BAR},
		{"PgUp: ","\xee\x84\xa2","^",TOP_BAR},
		{"PgDn: ","\xee\x84\xa3","v",BOTTOM_BAR},
	};
	enum { countHints = sizeof hints / sizeof hints[0] };
	double labelWidth[countHints], arrowWidth[countHints], arrowY[countHints];
	bool hpGlyph[countHints];
	HintInk ink = {0,0};
	int height;
	double total, em, gap, x;
	double y;
	uint32_t blue;
	int i;
	
	
	
	
	
	
	height = strip.y + strip.h - top;
	total = 0;
	
	blue = 0xff234f78;

	for (i = 0; i < countHints; ++i)
	{
		int bar;
		hpGlyph[i] = hints[i].arrow && np_raster_covers(&fonts[NP_FACE_BOLD],hints[i].arrow);
		labelWidth[i] = np_raster_text_width(&fonts[NP_FACE_REGULAR],hints[i].label,1);
		FaceIncludeHintInk(&ink,&fonts[NP_FACE_REGULAR],hints[i].label,0);
		bar = hpGlyph[i] ? hints[i].bar : NO_BAR;
		arrowY[i] = bar == TOP_BAR ? 0.05 : bar == BOTTOM_BAR ? -0.05 : 0;
		arrowWidth[i] = 0;
		if (hints[i].arrow)
		{
			const char *arrow = hpGlyph[i] ? hints[i].arrow : hints[i].fallback;
			const np_raster_font *font = &fonts[hpGlyph[i] ? NP_FACE_BOLD : NP_FACE_REGULAR];

			arrowWidth[i] = np_raster_text_width(font,arrow,1);
			FaceIncludeHintInk(&ink,font,arrow,arrowY[i]);
		}
		if (hpGlyph[i] && (hints[i].bar == LEFT_BAR || hints[i].bar == RIGHT_BAR))
			arrowWidth[i] += 0.12;
		total += labelWidth[i] + arrowWidth[i];
	}
	// Include the endpoint bars drawn around the up and down chevrons.
	ink.top = fmin(ink.top,-0.36);
	ink.bottom = fmax(ink.bottom,0.38);
	em = FaceHintEm(ink,height,fmin(preferred,(strip.w - 4) / (total + countHints - 1)));
	y = top + (height - (ink.top + ink.bottom) * em) / 2;
	gap = (strip.w - 4 - total * em) / countHints;
	x = strip.x + 2 + gap / 2;
	for (i = 0; i < countHints; ++i)
	{
		double width = arrowWidth[i] * em;
		items[(*count)++] = (memset(&lit_2, 0, sizeof lit_2), lit_2.kind = NP_FACE_TEXT, lit_2.x = x, lit_2.y = y, lit_2.size = em, lit_2.fill = 0xff4e4137, lit_2.text = hints[i].label, lit_2);
		x += labelWidth[i] * em;
		if (hints[i].arrow)
		{
			int bar = hpGlyph[i] ? hints[i].bar : NO_BAR;
			double center = x + width / 2;
			items[(*count)++] = (memset(&lit_3, 0, sizeof lit_3), lit_3.kind = NP_FACE_TEXT, lit_3.x = center + (bar == LEFT_BAR ? 0.06 : bar == RIGHT_BAR ? -0.06 : 0) * em, lit_3.y = y + arrowY[i] * em, lit_3.size = em, lit_3.align = NP_FACE_ALIGN_CENTER, lit_3.bold = hpGlyph[i] ? NP_FACE_BOLD : NP_FACE_REGULAR, lit_3.fill = blue, lit_3.text = hpGlyph[i] ? hints[i].arrow : hints[i].fallback, lit_3);
			if (bar == LEFT_BAR || bar == RIGHT_BAR)
				items[(*count)++] = (memset(&lit_4, 0, sizeof lit_4), lit_4.kind = NP_FACE_RECT, lit_4.x = bar == LEFT_BAR ? x : x + width - em * 0.09, lit_4.y = y - em * 0.29, lit_4.w = em * 0.09, lit_4.h = em * 0.58, lit_4.fill = blue, lit_4);
			if (bar == TOP_BAR || bar == BOTTOM_BAR)
				items[(*count)++] = (memset(&lit_5, 0, sizeof lit_5), lit_5.kind = NP_FACE_RECT, lit_5.x = center - em * 0.32, lit_5.y = y + (bar == TOP_BAR ? -0.36 : 0.29) * em, lit_5.w = em * 0.64, lit_5.h = em * 0.09, lit_5.fill = blue, lit_5);
		}
		x += width + gap;
	}
	return em;
}

// Rasterize the Heros outlines once at the current device scale.
static void FaceRasterHints(FaceFrame *ff, ScaleRect strip)
{
  np_face_draw lit_6;
  np_face_draw lit_7;
  ScaleRect lit_8;
#define FUNCTION_HINTS(label, code, shiftedLabel, shiftedCode) {label, shiftedLabel},
	static const char *const labels[][2] = { TERMINAL_FUNCTION_KEYS(FUNCTION_HINTS) };
#undef FUNCTION_HINTS
	static const char *const numbers[] = {"F1","F2","F3","F4","F5","F6","F7","F8","F9","F10","F11","F12"};
	static const uint32_t colors[] = {0xff4e4137,0xff201c18,0xff7f3e23};
	static const int weights[] = {NP_FACE_REGULAR,NP_FACE_BOLD,NP_FACE_REGULAR};
	np_raster_font fonts[2];
	np_face_draw items[12 * 4 + 7 + 4 * 2];
	HintInk ink[3] = {{0,0}};
	double em, anchor[3];
	uint32_t *pixels;
	int count = 0, functionHeight;

	int navCount;
	int i;
	int line_9;
	int line_10;
	if (strip.w < 48 || strip.h < 8 || strip.y + strip.h > ff->h) return;
	for (i = 0; i < 2; ++i)
		fonts[i].data = np_face_font_data(ff->face,i,&fonts[i].size);
	if (!fonts[NP_FACE_REGULAR].data) return;
	if (!fonts[NP_FACE_BOLD].data) fonts[NP_FACE_BOLD] = fonts[NP_FACE_REGULAR];
	pixels = malloc((size_t) strip.w * strip.h * sizeof(*pixels));
	if (!pixels) return;

	ff->hintStrip = strip;
	functionHeight = strip.h * 3 / 4;
	ff->hintStrip.h = functionHeight;
	em = functionHeight * 0.31;
	for (i = 0; i < 12; ++i)
	{
		ScaleRect slot = FaceHintBounds(ff,i + 1);
		const char *text[3];
		int line;
		text[0] = numbers[i];
		text[1] = labels[i][0];
		text[2] = labels[i][1];

		for (line = 0; line < 3; ++line)
		{
			double width = np_raster_text_width(&fonts[weights[line]],text[line],1);
			if (width > 0) em = fmin(em,fmax(slot.w - 4,slot.w * 0.8) / width);
			FaceIncludeHintInk(&ink[line],&fonts[weights[line]],text[line],0);
		}
	}
	for (line_9 = 0; line_9 < 3; ++line_9)
	{
		int top = functionHeight * line_9 / 3, bottom = functionHeight * (line_9 + 1) / 3;
		em = FaceHintEm(ink[line_9],bottom - top,em);
	}
	navCount = 12 * 4;
	em = FaceNavigationHints(fonts,strip,strip.y + functionHeight,em,items,&navCount);
	for (line_10 = 0; line_10 < 3; ++line_10)
	{
		int top = functionHeight * line_10 / 3, bottom = functionHeight * (line_10 + 1) / 3;
		anchor[line_10] = strip.y + (top + bottom - (ink[line_10].top + ink[line_10].bottom) * em) / 2;
	}
	for (i = 0; i < 12; ++i)
	{
		ScaleRect slot = FaceHintBounds(ff,i + 1);
		const char *text[3];
		int line;
		text[0] = numbers[i];
		text[1] = labels[i][0];
		text[2] = labels[i][1];

		items[count++] = (memset(&lit_6, 0, sizeof lit_6), lit_6.kind = NP_FACE_RECT, lit_6.x = slot.x + 1, lit_6.y = strip.y + 1, lit_6.w = slot.w - 2, lit_6.h = functionHeight - 2, lit_6.radius = ff->layout.s * 5, lit_6.fill = 0xffe2d3bf, lit_6);
		for (line = 0; line < 3; ++line)
		{
			items[count++] = (memset(&lit_7, 0, sizeof lit_7), lit_7.kind = NP_FACE_TEXT, lit_7.x = slot.x + slot.w * 0.5, lit_7.y = anchor[line], lit_7.fill = colors[line], lit_7.size = em, lit_7.align = NP_FACE_ALIGN_CENTER, lit_7.bold = weights[line], lit_7.text = text[line], lit_7);
		}
	}
	if (np_raster_paint(fonts,items,navCount,0xffd9c8b1,pixels,strip.w,strip.h,strip.x,strip.y))
	{
		int y;
		for (y = 0; y < strip.h; ++y)
			memcpy(ff->pix + (size_t) (strip.y + y) * ff->w + strip.x,
			       pixels + (size_t) y * strip.w,(size_t) strip.w * sizeof(*pixels));
	}
	else ff->hintStrip = (memset(&lit_8, 0, sizeof lit_8), lit_8.x = 0, lit_8.y = 0, lit_8.w = 0, lit_8.h = 0, lit_8);
	free(pixels);
}
//################
//#
//#    What the frame shows of the script
//#
//################

void FaceImportButtons(ScaleButton *btn, int nBtn, const ScaleFrame *f)
{
  ScaleRect lit_11;
  ScaleRect lit_12;
	FaceFrame *ff = f->face;
	int i;

	for (i = 0; i < nBtn && i < ff->nBtn; ++i)
	{
		int k = ff->btn[i].key;
		ScaleRect pos;

		if (k < 0 || k >= ff->keys || ff->w != f->out->w || ff->h < f->out->h)
		{
			if (f->term) btn[i].pos = ff->btn[i].pos = ff->btn[i].cover = (memset(&lit_11, 0, sizeof lit_11), lit_11.x = 0, lit_11.y = 0, lit_11.w = 0, lit_11.h = 0, lit_11);
			continue;
		}
		// a key mostly over the LCD follows the screen where the dots take whole pixels
		if (btn[i].onLcd && !ScaleIsEmpty(f->layout.rect)) pos = ScaleMapRect(&f->lcdMap, btn[i].pos);
		else pos = FaceVisibleBox(ff,Box(ff->layout.key[k]));
		if (f->term && (pos.y < 0 || pos.y + pos.h > (ff->bottomRim ? ff->rimAt : f->out->h)))
		{
			btn[i].pos = ff->btn[i].pos = ff->btn[i].cover = (memset(&lit_12, 0, sizeof lit_12), lit_12.x = 0, lit_12.y = 0, lit_12.w = 0, lit_12.h = 0, lit_12);
			continue;
		}
		btn[i].pos = pos;
		ff->btn[i].pos = pos;
		ff->btn[i].cover = ff->layout.key_cover[k].w > 0 ?
		                   FaceVisibleBox(ff,Box(ff->layout.key_cover[k])) : pos;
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
			if (ff->layout.ann_index[j] == i + 1) break;
		// These arrows report hidden LCD text. The HP-IL screen has its own cursor.
		if ((f->term && (i + 1 == 4 || i + 1 == 29)) ||
		    j == ff->layout.ann_count || ff->w != f->out->w || ff->h < f->out->h)
		{
			ann[i].pos = none;
			continue;
		}
		b = ff->layout.ann[j];				// relative to the display origin
		ff->ann[i].box = Box(b);
		ff->ann[i].box.x += ff->layout.display.x;
		ff->ann[i].box.y += ff->layout.display.y - ff->topPixels;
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
  ScaleRect lit_13;
	FaceFrame *ff = f->face;
	ScaleLcdLayout *l = &f->layout;
	ScaleRect none = { 0, 0, 0, 0 }, matrix;

	int artHeight;
	l->levelX = l->levelY = 0;
	l->area = l->rect = none;
	l->x = l->y = l->stepX = l->stepY = l->pitch = 0;
	f->lcdMap = f->map;						// a softkey follows the window unless the dots do not
	artHeight = FaceArtworkHeight(ff, f->out->w, f->out->h);
	if (!FaceFrameResize(ff, f->out->w, artHeight)) return;
	if (f->term)
	{
		ScaleRect strip = FaceHintStrip(ff,f->termStyle.hintHeight,f->termStyle.hintOffset);

		if (f->termStyle.hintOffset) FaceFitTerminalAnnunciators(&ff->layout,strip.y);
		ff->topPixels = (int) lround(ff->rowsCropped * ff->layout.sy);
		if (ff->bottomRim)
		{
			int rimPixels = (int)lround(ff->bottomRim * ff->layout.sy);
			ff->rimAt = f->out->h - rimPixels;
			ff->rimSource = ff->h - rimPixels;
		}
		if (ff->rowsOmitted)
		{
			// The artwork can antialias above the rounded hint rectangle.
			ff->omitAt = strip.y - ff->topPixels - 1;
			ff->omitPixels = (int) lround(ff->rowsOmitted * ff->layout.sy);
		}
		else if (f->termStyle.hints && ff->hintStrip.w == 0)
		{
			FaceRasterHints(ff,strip);
			ff->hintStrip.y -= ff->topPixels;
		}
	}
	matrix = Box(f->stretchPixels ? ff->layout.display : ff->layout.dm_matrix);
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
		matrix = (memset(&lit_13, 0, sizeof lit_13), lit_13.x = display.x + (display.w - w) / 2, lit_13.y = display.y + (display.h - h) / 2, lit_13.w = w, lit_13.h = h, lit_13);
	}
	if (ScaleIsEmpty(matrix)) matrix = Box(ff->layout.display);
	ScaleLayoutMatrix(f, matrix, smooth);
	l->area = ScaleUnion(Box(ff->layout.display), matrix);
	if (!ScaleIsEmpty(f->lcd.src))
	{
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
	cover.y = c.y + ff->topPixels;
	if (ff->omitPixels && c.y >= ff->omitAt) cover.y += ff->omitPixels;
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

static void FacePaintAnnunciator(FaceFrame *ff, const ScaleFrame *f, int i, const ScaleRect *r)
{
	FaceAnnunciator *a = &ff->ann[i];

	if (a->index < 0 || ScaleIsEmpty(ScaleIntersect(a->box, *r))) return;
	if (!FaceAnnunciatorInk(ff, i)) return;
	ScaleBlendInk(f->out, r, a->box.x, a->box.y, a->cov, a->stride, a->box.w, a->box.h,
	              f->term ? 0xf6dfbc : f->ann[i].color);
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

//################
//#
//#    The screen of the HP-IL video device
//#
//################

// What a skin with a Terminal command shows in the glass of its face: the
// characters the HP-71B sent to the video device of the loop, in a green
// phosphor on the dark of the screen, instead of the dots of the LCD
// The glyphs of TERMFONT.H are 8 x 16; each cell of the screen
// takes one, scaled to the cell as the window is, with the coverage of a
// pixel the share of it that the glyph covers. The coverages are made once
// for a cell size; a frame then blends them, as it blends an annunciator.

#define TERMINAL_INK	0x66FF33				// RGB(51,255,102)
#define TERMINAL_GLASS	0x061004				// RGB(4,16,6)

// The internal screen of the HP-71B, the line under the loop display that Emu71/DOS
// has too, is white on the dark of the glass; a skin with colours of its own gets a
// colour that it does not use for the loop display
static int FaceTermDistance(ScalePixel a, ScalePixel b)
{
	int c, sum = 0;

	for (c = 0; c < 24; c += 8)
	{
		int d = (int) ((a >> c) & 255) - (int) ((b >> c) & 255);

		sum += d * d;
	}
	return sum;
}

// The candidate that differs most from the ink of the loop display
static ScalePixel FaceTermLcdInk(ScalePixel ink, ScalePixel paper)
{
	static const ScalePixel onDark[] = { 0xF4F4F4, 0xFFB000, 0x40E0FF }, onLight[] = { 0x202020, 0x0050B0, 0xB00000 };
	int light = ((paper >> 16) & 255) * 30 + ((paper >> 8) & 255) * 59 + (paper & 255) * 11 >= 128 * 100;
	const ScalePixel *pick = light ? onLight : onDark;
	ScalePixel best = pick[0];
	int i;

	for (i = 1; i < 3; ++i)
		if (FaceTermDistance(pick[i],ink) > FaceTermDistance(best,ink)) best = pick[i];
	return best;
}

#define TERM_SAMPLES	4						// samples per pixel axis for the coverage of a glyph
#include "ilvideo/glyphs.h"
enum {
	TERM_MONITOR_FIRST = TERMFONT_COUNT + TERMFONT_EXTRA,
	TERM_ROMAN8_FIRST = TERM_MONITOR_FIRST + 32,
	TERM_GLYPHS = TERM_ROMAN8_FIRST + 96
};

// The atlas starts with the selected font's ASCII glyphs and HP-71B
// symbols, followed by ILVideo80's control symbols and Roman-8 glyphs.
static int FaceTermGlyph(int ch, int monitor, int roman8)
{
	if (ch >= TERMFONT_FIRST && ch < TERMFONT_FIRST + TERMFONT_COUNT) return ch - TERMFONT_FIRST;
	if (roman8 && ch >= 160) return TERM_ROMAN8_FIRST + ch - 160;
	if (!monitor && ch == 12) return TERMFONT_COUNT + TERMFONT_MU;
	if (!monitor && ch == 28) return TERMFONT_COUNT + TERMFONT_SIGMA;
	if (ch < 32) return TERM_MONITOR_FIRST + ch;
	return -1;
}

// The coverage of every glyph in cells of w x h pixels, made the first time
// a size needs them: termInk holds a byte per pixel of each, a glyph after
// the one before. 1 when they are there
static int FaceTermInk(FaceFrame *ff, const TerminalStyle *style,
                       int width, int height, int cols, int rows, int glyphCount)
{
	double cellW = (double) width / cols, cellH = (double) height / rows;
	int w = (width + cols - 1) / cols, h = (height + rows - 1) / rows;
	int g, i, j, a, b;
	unsigned char *ink;

	if (ff->termInk != NULL && ff->termW == cellW && ff->termH == cellH &&
		ff->termFontChoice == style->font && ff->termFont == style->fontData &&
		ff->termGlyphCount >= glyphCount) return 1;
	free(ff->termInk);
	ff->termInk = NULL;
	ff->termW = ff->termH = 0;
	ink = malloc((size_t) glyphCount * w * h);
	if (ink == NULL) return 0;
	for (g = 0; g < glyphCount; ++g)
	{
		const unsigned char *bitmap;
		unsigned char *cov = ink + (size_t) g * w * h;

		if (g >= TERM_ROMAN8_FIRST) bitmap = roman8Glyphs[g - TERM_ROMAN8_FIRST];
		else if (g >= TERM_MONITOR_FIRST) bitmap = monitorGlyphs[g - TERM_MONITOR_FIRST];
		else if (style->font == TERMINAL_TERMINUS) bitmap = terminusGlyphs[g];
		else bitmap = g < TERMFONT_COUNT ? byTermFont[g] : byTermExtra[g - TERMFONT_COUNT];

		memset(cov,0,(size_t) w * h);
		// a pixel takes the share of it that the glyph covers: TERM_SAMPLES x TERM_SAMPLES points in it
		for (j = 0; j < h; ++j)
		{
			for (b = 0; b < TERM_SAMPLES; ++b)
			{
				int sy = (int) (((ScaleInt64) (2 * (j * TERM_SAMPLES + b) + 1) * TERMFONT_HEIGHT) / (2 * (ScaleInt64) h * TERM_SAMPLES));
				unsigned char bits = bitmap[sy < TERMFONT_HEIGHT ? sy : TERMFONT_HEIGHT - 1];

				for (i = 0; i < w; ++i)
				{
					for (a = 0; a < TERM_SAMPLES; ++a)
					{
						int sx = (int) (((ScaleInt64) (2 * (i * TERM_SAMPLES + a) + 1) * TERMFONT_WIDTH) / (2 * (ScaleInt64) w * TERM_SAMPLES));

						cov[j * w + i] = (unsigned char) (cov[j * w + i] + ((bits >> (7 - (sx < TERMFONT_WIDTH ? sx : TERMFONT_WIDTH - 1))) & 1));
					}
				}
			}
		}
		for (i = 0; i < w * h; ++i) cov[i] = (unsigned char) (cov[i] * 255 / (TERM_SAMPLES * TERM_SAMPLES));
	}
	if (style->fontData)
	{
		int codepoints[TERM_MONITOR_FIRST];
		np_raster_font font;
		font.data = style->fontData;
		font.size = style->fontSize;

		for (g = 0; g < TERMFONT_COUNT; ++g) codepoints[g] = TERMFONT_FIRST + g;
		codepoints[TERMFONT_COUNT + TERMFONT_MU] = 956;
		codepoints[TERMFONT_COUNT + TERMFONT_SIGMA] = 931;
		codepoints[TERMFONT_COUNT + TERMFONT_ARROW] = 8592;
		np_raster_mono_atlas(&font,codepoints,TERM_MONITOR_FIRST,cellW,cellH,ink);
		if (glyphCount == TERM_GLYPHS)
			np_raster_mono_atlas(&font,roman8Codepoints + 32,96,cellW,cellH,
			                     ink + (size_t) TERM_ROMAN8_FIRST * w * h);
	}
	ff->termGlyphCount = glyphCount;
	ff->termFontChoice = style->font;
	ff->termFont = style->fontData;
	ff->termInk = ink;
	ff->termW = cellW;
	ff->termH = cellH;
	return 1;
}

// The screen in the glass of the face, as far as it is in the rectangle r
static int TerminalInset(int width)
{
	return width * 12 / 1000;
}

static int BitmapCellWidth(int width, int height, int cols, int rows, int inset)
{
	int pad = inset ? TerminalInset(width) * 2 : 0;
	int x = (width - pad) / cols;
	int y = (height - pad) / rows;
	return inset && x > y / 2 ? y / 2 : x;
}

// Find the proportional window size that first fits the native glyphs.
ScaleRatio FaceBitmapZoom(const FaceFrame *ff, int width, int cols, int rows, int inset)
{
	int lo = 1, hi = NP_FACE_MAX_SIZE;

	while (lo < hi)
	{
		int clientW = lo + (hi - lo) / 2;
		int clientH = ScaleMulDiv(ff->viewHeight,clientW,width);
		int artH = FaceArtworkHeight(ff,clientW,clientH);
		np_face_layout layout;
		int cell = 0;

		// Only the display is asked for: not the full layout, which paints every annunciator to measure it.
		if (clientW >= NP_FACE_MIN_SIZE && artH >= NP_FACE_MIN_SIZE && artH <= NP_FACE_MAX_SIZE &&
			np_face_resolve_preview(ff->face,clientW,artH,&layout))
		{
			cell = BitmapCellWidth(layout.display.w,layout.display.h,cols,rows,inset);
			if (!inset && layout.display.h / rows < TERMFONT_HEIGHT) cell = 0;
			np_face_layout_free(&layout);
		}
		if (cell >= TERMFONT_WIDTH) hi = clientW;
		else lo = clientW + 1;
	}
	return ScaleRatioMake(lo,width);
}

static void FacePaintTerminal(const ScaleFrame *f, const ScaleRect *r)
{
	FaceFrame *ff = f->face;
	const Terminal *t = f->term;
	ScaleRect display = Box(ff->layout.display);
	ScaleRect glass;
	int gridW, gridH, atlasW, atlasH, x0, y0, cx, cy, x, y;
	int glyphCount;
	ScalePixel ink;
	ScalePixel paper;
	int padding;
	ScalePixel lcdInk;
	display.y -= ff->topPixels;
	glass = ScaleIntersect(display, *r);
	
	glyphCount = t->roman8 ? TERM_GLYPHS : t->monitorChars ? TERM_ROMAN8_FIRST : TERM_MONITOR_FIRST;
	ink = f->termStyle.hasColors ? f->termStyle.ink : TERMINAL_INK;
	paper = f->termStyle.hasColors ? f->termStyle.glass : TERMINAL_GLASS;
	padding = f->termStyle.hasColors ? TerminalInset(ff->layout.display.w) : 0;
	lcdInk = FaceTermLcdInk(ink, paper);

	if (ScaleIsEmpty(glass)) return;

	// the dark of the screen
	for (y = glass.y; y < glass.y + glass.h; ++y)
	{
		ScalePixel *p = Pixel(f->out, glass.x, y);

		for (x = 0; x < glass.w; ++x) p[x] = paper;
	}

	gridW = ff->layout.display.w - 2 * padding;
	gridH = ff->layout.display.h - 2 * padding;
	if (f->termStyle.fontData)
	{
		// Keep fractional cell advances and distribute pixel rounding across
		// the grid. Each outline uses the same unrounded dimensions.
		if (f->termStyle.hasColors)
		{
			if ((ScaleInt64) 2 * gridW * t->rows > (ScaleInt64) gridH * t->cols)
				gridW = (int) ((ScaleInt64) gridH * t->cols / (2 * t->rows));
			else
				gridH = (int) ((ScaleInt64) 2 * gridW * t->rows / t->cols);
		}
	}
	else
	{
		int w = BitmapCellWidth(display.w,display.h,t->cols,t->rows,f->termStyle.hasColors);
		int h = f->termStyle.hasColors ? w * 2 : gridH / t->rows;
		gridW = w * t->cols;
		gridH = h * t->rows;
	}
	if (gridW < t->cols || gridH < t->rows ||
	    !FaceTermInk(ff,&f->termStyle,gridW,gridH,t->cols,t->rows,glyphCount)) return;
	atlasW = (gridW + t->cols - 1) / t->cols;
	atlasH = (gridH + t->rows - 1) / t->rows;
	x0 = ff->layout.display.x + (ff->layout.display.w - gridW) / 2;
	y0 = display.y + (display.h - gridH) / 2;

	for (cy = 0; cy < t->rows; ++cy)
	{
		int top = y0 + ScaleMulDiv(gridH,cy,t->rows);
		int bottom = y0 + ScaleMulDiv(gridH,cy + 1,t->rows);
		ScaleRect line;
		const unsigned char *characters;
		ScalePixel rowInk;
		line.x = x0;
		line.y = top;
		line.w = gridW;
		line.h = bottom - top;
		characters = TerminalRow(t, cy);
		rowInk = cy >= t->rows - t->lcdRows ? lcdInk : ink;

		if (ScaleIsEmpty(ScaleIntersect(line,glass))) continue;
		for (cx = 0; cx < t->cols; ++cx)
		{
			int left = x0 + ScaleMulDiv(gridW,cx,t->cols);
			int right = x0 + ScaleMulDiv(gridW,cx + 1,t->cols);
			ScaleRect cell;
			ScaleRect clip;
			int cursor;
			int ch;
			int reverse;
			int glyph;
			cell.x = left;
			cell.y = top;
			cell.w = right - left;
			cell.h = bottom - top;
			clip = ScaleIntersect(cell, glass);
			cursor = t->cursorOn && !f->termStyle.blinkOff && cx == t->x && cy == t->y;
			ch = characters[cx];
			reverse = (ch == 127 || (!t->roman8 && ch >= 128 && ch < 255)) ^ (cursor && !t->insert);
			glyph = FaceTermGlyph(t->roman8 ? ch : ch & 127, t->monitorChars, t->roman8);

			if (ScaleIsEmpty(clip)) continue;
			if (reverse)
			{
				for (y = clip.y; y < clip.y + clip.h; ++y)
				{
					ScalePixel *p = Pixel(f->out,clip.x,y);

					for (x = 0; x < clip.w; ++x) p[x] = rowInk;
				}
			}
			if (cursor && t->insert) glyph = TERMFONT_COUNT + TERMFONT_ARROW;
			if (glyph >= 0 && glyph < glyphCount)
				ScaleBlendInk(f->out,&clip,left,top,ff->termInk + (size_t) glyph * atlasW * atlasH,
				              atlasW,atlasW,atlasH,reverse ? paper : rowInk);
		}
	}
	return;
}

static void FacePaintPressedHint(const ScaleFrame *f, ScaleRect dirty)
{
	const FaceFrame *ff = f->face;
	ScaleRect r = ScaleIntersect(FaceHintBounds(ff,ff->hintPressed),dirty);

	int y;
	int x;
	for (y = r.y; y < r.y + r.h; ++y)
		for (x = r.x; x < r.x + r.w; ++x)
		{
			ScalePixel *p = Pixel(f->out,x,y);
			*p = ((*p & 0xfcfcfc) >> 2) * 3;
		}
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
	

	if (ScaleIsEmpty(r) || ff->pix == NULL || ff->w != out->w || ff->h < out->h) return;

	// the face as it was rasterised for this size
	for (y = r.y; y < r.y + r.h; ++y)
		memcpy(Pixel(out,r.x,y),FaceArtworkRow(ff,y) + r.x,(size_t) r.w * sizeof(ScalePixel));

	// over it, as WM_PAINT draws a bitmap skin: the LCD, the annunciators
	// that are on, the buttons that are pressed
	if (f->term != NULL)
	{
		FacePaintTerminal(f,&r);
		if (ff->hintPressed) FacePaintPressedHint(f,r);
	}
	else if (f->lcd.kind == SCALE_LCD_DOTS && f->lcd.dots != NULL && f->lcd.cells <= 1 && f->lcd.rowOn == NULL)
	{
		ScaleLcdLayout lcd = f->layout;
		// The glass uses one contrast colour even when the matrix occupies only part of it.
		if (ff->sourceW > 0 || !ScaleIsEmpty(Box(ff->layout.dm_matrix))) lcd.rect = lcd.area;
		ScalePaintDots(out, &r, &f->lcd, &lcd);
	}
	for (i = 0; i < f->nAnn; ++i)
	{
		if (f->ann[i].on) FacePaintAnnunciator(ff, f, i, &r);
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

	if (!ScaleIsEmpty(f->lcd.src) && !ScaleIsEmpty(f->layout.rect))
		return ScaleMapRect(&f->lcdMap, skin);
	out.x = (int) lround(L->ox + skin.x * L->sx);
	out.y = (int) lround(L->oy + skin.y * L->sy);
	out.w = (int) lround(L->ox + (skin.x + skin.w) * L->sx) - out.x;
	out.h = (int) lround(L->oy + (skin.y + skin.h) * L->sy) - out.y;
	return out;
}
