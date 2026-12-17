//
//   scalepix.c
//
//   Resizable KML window: the pixel side of a frame.  See scale.h.
//
//   The skin, button artwork and annunciators are resampled from the original
//   bitmap with a separable Lanczos filter (3 lobes).  A dot matrix is drawn
//   from its dot states with exact area coverage: an edge pixel takes the dot
//   colour in proportion to the part of the pixel the dot covers.
//
//   Free software, under the terms of the GNU General Public License as
//   published by the Free Software Foundation: version 2 of the License, or
//   (at your option) any later version.  It comes without any warranty.
//

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "SCALE.H"

#define ONE 8192								// filter weights in 1/8192
#define OVER 512								// how far a filtered line may leave 0..255 before the last step
#define FILTER_CHANGED 3                       // copy where a native layer changed a filter tap
#define FIXED 256								// grid positions in 1/256 client pixel

#define RED(c)   ((int) (((c) >> 16) & 0xFF))
#define GREEN(c) ((int) (((c) >>  8) & 0xFF))
#define BLUE(c)  ((int) ((c) & 0xFF))
#define BLACK 0x000000u
#define WHITE 0xFFFFFFu

static ScalePixel MakePixel(int r, int g, int b)
{
	return ((ScalePixel) r << 16) | ((ScalePixel) g << 8) | (ScalePixel) b;
}

static int Max(int a, int b) { return a > b ? a : b; }
static int Min(int a, int b) { return a < b ? a : b; }

static int FloorDiv(int a, int b)				// b > 0
{
	return a >= 0 ? a / b : -(((-a) + b - 1) / b);
}

static int Clamp(int v, int lo, int hi)
{
	return v < lo ? lo : (v > hi ? hi : v);
}

// num / den, rounded to the nearest integer, halves downwards (den > 0)
static int RoundDiv(int num, int den)
{
	int q = num / den;

	if (num < 0 && num % den != 0) --q;
	return q;
}

// d moved towards c by a / 255
static ScalePixel Mix(ScalePixel d, ScalePixel c, int a)
{
	return MakePixel(RED(d) + RoundDiv((RED(c) - RED(d)) * a + 127, 255),
					 GREEN(d) + RoundDiv((GREEN(c) - GREEN(d)) * a + 127, 255),
					 BLUE(d) + RoundDiv((BLUE(c) - BLUE(d)) * a + 127, 255));
}

// base with the sprite multiplied onto it, channel by channel
static ScalePixel Multiply(ScalePixel base, ScalePixel sprite)
{
	return MakePixel(ScaleMultiplyChannel(RED(base), RED(sprite)),
					 ScaleMultiplyChannel(GREEN(base), GREEN(sprite)),
					 ScaleMultiplyChannel(BLUE(base), BLUE(sprite)));
}

static ScalePixel *PixelAt(ScaleSurface *s, int x, int y)
{
	return s->pix + (ptrdiff_t) y * s->pitch + x;
}

static ScaleRect Rect(int x, int y, int w, int h)
{
	ScaleRect r;

	r.x = x;
	r.y = y;
	r.w = w;
	r.h = h;
	return r;
}

static ScaleRect SurfaceRect(const ScaleSurface *s)
{
	return Rect(0, 0, s->w, s->h);
}

//################
//#
//#    Lanczos resampling
//#
//################

typedef struct
{
	int n;										// destination indices i0 .. i0 + n - 1
	int *first;								// per index: first source pixel
	int *count;								// per index: number of source pixels
	int *start;								// per index: where its weights begin in weight[]
	int *weight;								// ONE is 1.0
} ScaleAxis;

static double Lanczos(double x)
{
	if (x < 0.0) x = -x;
	if (x < 1e-12) return 1.0;
	if (x >= 3.0) return 0.0;
	x *= 3.14159265358979323846;
	return 3.0 * sin(x) * sin(x / 3.0) / (x * x);
}

// Filter weights for the destination indices i0 .. i0 + n - 1 when d destination pixels cover s source pixels
static int MakeAxis(ScaleAxis *a, int i0, int n, int d, int s)
{
	double stretch = s > d ? (double) s / d : 1.0;
	double radius = 3.0 * stretch;
	int i, k, total = 0;
	int *weight;

	a->n = 0;
	a->first = (int *) malloc((size_t) n * sizeof(int));
	a->count = (int *) malloc((size_t) n * sizeof(int));
	a->start = (int *) malloc((size_t) n * sizeof(int));
	if (a->first == NULL || a->count == NULL || a->start == NULL) return 0;

	for (i = 0; i < n; ++i)
	{
		double center = ((double) (i0 + i) + 0.5) * (double) s / (double) d - 0.5;

		a->first[i] = Max((int) ceil(center - radius), 0);
		a->count[i] = Min((int) floor(center + radius), s - 1) - a->first[i] + 1;
		a->start[i] = total;
		total += a->count[i];
	}
	a->weight = weight = (int *) malloc((size_t) Max(1, total) * sizeof(int));
	if (weight == NULL) return 0;

	for (i = 0; i < n; ++i)
	{
		double center = ((double) (i0 + i) + 0.5) * (double) s / (double) d - 0.5;
		double sum = 0.0;

		weight = a->weight + a->start[i];
		for (k = 0; k < a->count[i]; ++k)
		{
			weight[k] = (int) floor(Lanczos(((double) (a->first[i] + k) - center) / stretch) * ONE + 0.5);
			sum += weight[k];
		}
		if (sum > 0.5)
		{
			// rounded weights that add up to exactly ONE, so that a constant stays constant
			int totalw = 0, best = 0;

			for (k = 0; k < a->count[i]; ++k)
			{
				weight[k] = (int) floor((double) weight[k] * ONE / sum + 0.5);
				totalw += weight[k];
				if (abs(weight[k]) > abs(weight[best])) best = k;
			}
			weight[best] += ONE - totalw;
		}
		else
		{
			// no usable weight: the source pixel nearest to the center
			int nearest = Clamp((int) floor(center + 0.5), 0, s - 1) - a->first[i];

			for (k = 0; k < a->count[i]; ++k) weight[k] = 0;
			weight[nearest] = ONE;
		}
	}
	a->n = n;
	return 1;
}

static void FreeAxis(ScaleAxis *a)
{
	free(a->first);
	free(a->count);
	free(a->start);
	free(a->weight);
	a->n = 0;
	a->first = a->count = a->start = NULL;
	a->weight = NULL;
	return;
}

// For a native composite, keep the live display at pixels where this layer
// changed none of the source samples. At integer phases all but one of
// the Lanczos weights are zero.
static int HasChangedTap(const unsigned char *changed, int pitch, const ScaleRect *sr,
						 const ScaleAxis *ax, int x, const ScaleAxis *ay, int y)
{
	int j, i;
	for (j = 0; j < ay->count[y]; ++j)
	{
		const unsigned char *row;
		if (!ay->weight[ay->start[y] + j]) continue;
		row = changed + (size_t) (sr->y + ay->first[y] + j) * pitch + (sr->x + ax->first[x]);
		for (i = 0; i < ax->count[x]; ++i)
			if (row[i] && ax->weight[ax->start[x] + i]) return 1;
	}
	return 0;
}

// Write the sr rectangle of src to the dr rectangle of dst, both with their
// corners in common; only the part of dr inside clip is computed.  mode is
// SCALE_MODE_OPAQUE: src replaces what is in dr; SCALE_MODE_TRANSPARENT:
// color is blended over dst by the filtered mask of the sprite, the bytes of
// mask where it is not NULL, one for every pixel of sr from its upper left
// corner, 0 where the pixel stays clear, else the pixels of src that differ
// from its upper left pixel; SCALE_MODE_BLEND: src is multiplied onto dst.
// FILTER_CHANGED uses a tile-relative change mask and the logical bounds
// of the full source image. Only the taps for clip must be in the tile.
static void Filter(ScaleSurface *dst, const ScaleRect *clip, const ScaleRect *dr,
				   const ScaleSurface *src, const ScaleRect *sr, int mode, ScalePixel color,
				   const unsigned char *mask)
{
	ScaleRect r = ScaleIntersect(ScaleIntersect(*dr, *clip), SurfaceRect(dst));
	ScaleAxis ax, ay;
	short *line;								// horizontally filtered source lines, a ring of them
	int *rowno;									// the source line held in each ring slot, -1 = none
	int *acc;									// the destination line being built
	int keyed = mode == SCALE_MODE_TRANSPARENT;
	int nch = keyed ? 1 : 3;
	ScalePixel key = 0;
	int x, y, k, ring, ok;

	memset(&ax, 0, sizeof(ax));
	memset(&ay, 0, sizeof(ay));
	if (ScaleIsEmpty(r) || sr->w <= 0 || sr->h <= 0) return;

	ok = MakeAxis(&ax, r.x - dr->x, r.w, dr->w, sr->w) && MakeAxis(&ay, r.y - dr->y, r.h, dr->h, sr->h);

	ring = 1;
	for (y = 0; ok && y < ay.n; ++y) ring = Max(ring, ay.count[y] + 2);

	line = (short *) malloc((size_t) ring * r.w * nch * sizeof(short));
	rowno = (int *) malloc((size_t) ring * sizeof(int));
	acc = (int *) malloc((size_t) r.w * nch * sizeof(int));
	ok = ok && line != NULL && rowno != NULL && acc != NULL;

	if (ok)
	{
		if (keyed && mask == NULL) key = src->pix[(ptrdiff_t) sr->y * src->pitch + sr->x];
		for (k = 0; k < ring; ++k) rowno[k] = -1;

		for (y = 0; y < ay.n; ++y)
		{
			int count = ay.count[y];
			const int *wy = ay.weight + ay.start[y];

			for (x = 0; x < r.w * nch; ++x) acc[x] = 0;

			for (k = 0; k < count; ++k)
			{
				int sy = ay.first[y] + k;
				int slot = sy % ring;
				short *ln = line + (size_t) slot * r.w * nch;

				if (rowno[slot] != sy)
				{
					// filter source line sy horizontally
					const ScalePixel *srow = src->pix + (ptrdiff_t) (sr->y + sy) * src->pitch;

					for (x = 0; x < ax.n; ++x)
					{
						const int *weight = ax.weight + ax.start[x];
						int sum0 = 0, sum1 = 0, sum2 = 0, t;

						for (t = 0; t < ax.count[x]; ++t)
						{
							ScalePixel p = srow[sr->x + ax.first[x] + t];
							int w = weight[t];

							if (keyed)
							{
								if (mask != NULL) sum0 += w * (mask[(size_t) sy * sr->w + ax.first[x] + t] ? 255 : 0);
								else sum0 += w * (p == key ? 0 : 255);
							}
							else
							{
								sum0 += w * RED(p);
								sum1 += w * GREEN(p);
								sum2 += w * BLUE(p);
							}
						}
						// a line filtered once may overshoot; the second pass needs that
						ln[x * nch] = (short) Clamp(RoundDiv(sum0, ONE), -OVER, 255 + OVER);
						if (!keyed)
						{
							ln[x * 3 + 1] = (short) Clamp(RoundDiv(sum1, ONE), -OVER, 255 + OVER);
							ln[x * 3 + 2] = (short) Clamp(RoundDiv(sum2, ONE), -OVER, 255 + OVER);
						}
					}
					rowno[slot] = sy;
				}

				// vertically filter the horizontally filtered lines
				for (x = 0; x < r.w * nch; ++x) acc[x] += wy[k] * ln[x];
			}

			// store the destination line
			for (x = 0; x < r.w; ++x)
			{
				ScalePixel *p = PixelAt(dst, r.x + x, r.y + y);

				if (mode == FILTER_CHANGED &&
					!HasChangedTap(mask, src->pitch, sr, &ax, x, &ay, y)) continue;
				if (keyed)
				{
					int a = Clamp(RoundDiv(acc[x], ONE), 0, 255);

					if (a > 0) *p = Mix(*p, color, a);
					continue;
				}
				{
					ScalePixel s = MakePixel(Clamp(RoundDiv(acc[x * 3], ONE), 0, 255),
											 Clamp(RoundDiv(acc[x * 3 + 1], ONE), 0, 255),
											 Clamp(RoundDiv(acc[x * 3 + 2], ONE), 0, 255));

					*p = mode == SCALE_MODE_BLEND ? Multiply(*p, s) : s;
				}
			}
		}
	}

	free(line);
	free(rowno);
	free(acc);
	FreeAxis(&ax);
	FreeAxis(&ay);
	return;
}

void ScaleResample(ScaleSurface *dst, const ScaleRect *clip, const ScaleRect *dr,
				   const ScaleSurface *src, const ScaleRect *sr)
{
	Filter(dst, clip ? clip : dr, dr, src, sr, SCALE_MODE_OPAQUE, 0, NULL);
	return;
}

void ScaleBlendMask(ScaleSurface *dst, const ScaleRect *clip, const ScaleRect *dr,
					const ScaleSurface *src, const ScaleRect *sr, ScalePixel color)
{
	Filter(dst, clip ? clip : dr, dr, src, sr, SCALE_MODE_TRANSPARENT, color, NULL);
	return;
}

void ScaleMultiply(ScaleSurface *dst, const ScaleRect *clip, const ScaleRect *dr,
				   const ScaleSurface *src, const ScaleRect *sr)
{
	Filter(dst, clip ? clip : dr, dr, src, sr, SCALE_MODE_BLEND, 0, NULL);
	return;
}

//################
//#
//#    Dot matrix
//#
//################

void ScaleDrawGrid(ScaleSurface *dst, const ScaleRect *clip, int x, int y, int stepX, int stepY,
				   int cols, int rows, const unsigned char *dots, int stride, int maxLevel,
				   ScalePixel on, ScalePixel off, int opaque)
{
	ScaleRect g;
	int i, j;

	if (cols <= 0 || rows <= 0 || stepX <= 0 || stepY <= 0 || maxLevel <= 0) return;

	// the client rectangle the grid touches
	g.x = x / FIXED;							// the first pixel the grid touches
	g.y = y / FIXED;
	g.w = (x + cols * stepX + FIXED - 1) / FIXED - g.x;	// up to the last one
	g.h = (y + rows * stepY + FIXED - 1) / FIXED - g.y;
	g = ScaleIntersect(ScaleIntersect(g, *clip), SurfaceRect(dst));
	if (ScaleIsEmpty(g)) return;

	for (j = 0; j < g.h; ++j)
	{
		int py0 = (g.y + j) * FIXED;
		int py1 = py0 + FIXED;
		int iy0 = Max(0, FloorDiv(py0 - y, stepY));
		int iy1 = Min(rows - 1, FloorDiv(py1 - 1 - y, stepY));
		ScalePixel *p = PixelAt(dst, g.x, g.y + j);

		for (i = 0; i < g.w; ++i, ++p)
		{
			int px0 = (g.x + i) * FIXED;
			int px1 = px0 + FIXED;
			int ix0 = Max(0, FloorDiv(px0 - x, stepX));
			int ix1 = Min(cols - 1, FloorDiv(px1 - 1 - x, stepX));
			int ix, iy, acc = 0, wsum = 0, a;

			for (iy = iy0; iy <= iy1; ++iy)
			{
				int oy = Min(py1, y + (iy + 1) * stepY) - Max(py0, y + iy * stepY);

				if (oy <= 0) continue;
				for (ix = ix0; ix <= ix1; ++ix)
				{
					int ox = Min(px1, x + (ix + 1) * stepX) - Max(px0, x + ix * stepX);

					if (ox <= 0) continue;
					acc += dots[ix + iy * stride] * ox * oy;
					wsum += ox * oy;
				}
			}
			if (wsum <= 0) continue;

			a = (int) ((long long) acc * 255 / ((long long) FIXED * FIXED * maxLevel));
			if (opaque) *p = Mix(off, on, a);
			else if (a > 0) *p = Mix(*p, on, a);
		}
	}
	return;
}

//################
//#
//#    Rectangles
//#
//################

static void FillRect(ScaleSurface *dst, ScaleRect r, ScalePixel color)
{
	int x, y;

	r = ScaleIntersect(r, SurfaceRect(dst));
	for (y = 0; y < r.h; ++y)
	{
		ScalePixel *p = PixelAt(dst, r.x, r.y + y);

		for (x = 0; x < r.w; ++x) p[x] = color;
	}
	return;
}

static void InvertRect(ScaleSurface *dst, ScaleRect r)
{
	int x, y;

	r = ScaleIntersect(r, SurfaceRect(dst));
	for (y = 0; y < r.h; ++y)
	{
		ScalePixel *p = PixelAt(dst, r.x, r.y + y);

		for (x = 0; x < r.w; ++x) p[x] = MakePixel(255 - RED(p[x]), 255 - GREEN(p[x]), 255 - BLUE(p[x]));
	}
	return;
}

static unsigned int ISqrt(unsigned long long n)
{
	unsigned int r = (unsigned int) sqrt((double) n);

	while (r > 0 && (unsigned long long) r * r > n) --r;
	while ((unsigned long long) (r + 1) * (r + 1) <= n) ++r;
	return r;
}

// A brighter circle of radius min(w, h) / 2 inside the rectangle full, as KML button Type 5 draws it
static void BrightenCircle(ScaleSurface *dst, ScaleRect full, const ScaleRect *clip)
{
	#define HIGHADJ 0x80							// colour increase at the center
	#define LOWADJ  0x10							// colour increase at the border

	ScaleRect r = ScaleIntersect(ScaleIntersect(full, *clip), SurfaceRect(dst));
	int rad = Min(full.w, full.h) / 2;
	int cx = full.w / 2, cy = full.h / 2;
	int rr = rad * rad;
	unsigned long long rrc = (unsigned long long) (rad - 1) * (rad - 1);
	int x, y;

	if (ScaleIsEmpty(r) || rad < 2) return;

	for (y = 0; y < r.h; ++y)
	{
		ScalePixel *p = PixelAt(dst, r.x, r.y + y);

		for (x = 0; x < r.w; ++x, ++p)
		{
			int dx = r.x + x - full.x - cx;
			int dy = r.y + y - full.y - cy;
			unsigned long long dist = (unsigned long long) (dx * dx + dy * dy);
			int byOff, c;

			if (dist >= (unsigned long long) rr) continue;
			byOff = HIGHADJ - (int) (unsigned char) ISqrt(dist * (HIGHADJ - LOWADJ) * (HIGHADJ - LOWADJ) / rrc);
			for (c = 0; c < 3; ++c)
			{
				// B, G, R: the bytes of a pixel
				int v = (int) ((unsigned char *) p)[c] + byOff;

				v = -(v >> 8) | v;				// saturate at 0xFF
				((unsigned char *) p)[c] = (unsigned char) v;
			}
		}
	}

	#undef HIGHADJ
	#undef LOWADJ
	return;
}

//################
//#
//#    The frame
//#
//################

// The background colour over the dot rows r0 .. r1 - 1 of the matrix: a pixel
// line inside the band takes it, one that the band covers in part by that part
static void FillBand(ScaleSurface *dst, const ScaleLcdLayout *l, const ScaleRect *clip, int r0, int r1, ScalePixel color)
{
	int y0 = l->y + r0 * l->stepY, y1 = l->y + r1 * l->stepY;
	ScaleRect band;
	int y;

	band.x = l->rect.x;
	band.w = l->rect.w;
	band.y = y0 / FIXED;
	band.h = (y1 + FIXED - 1) / FIXED - band.y;
	band = ScaleIntersect(ScaleIntersect(band, *clip), SurfaceRect(dst));
	for (y = 0; y < band.h; ++y)
	{
		int py = band.y + y;
		int cover = Min((py + 1) * FIXED, y1) - Max(py * FIXED, y0);
		ScalePixel *p = PixelAt(dst, band.x, py);
		int x;

		for (x = 0; x < band.w; ++x) p[x] = cover >= FIXED ? color : Mix(p[x], color, RoundDiv(cover * 255, FIXED));
	}
	return;
}

// Bert photo skins supply a composed bitmap. Sample the digit cells
// separately from the sign and status strip when their spacing changes.
static void PaintSegmentPart(const ScaleFrame *f, const ScaleRect *clip, ScaleRect source, int xOffset)
{
	ScaleRect dest;
	source = ScaleIntersect(source,f->lcd.src);
	if (ScaleIsEmpty(source)) return;
	dest = ScaleMapRect(&f->lcdMap,source);
	dest.x += xOffset;
	source.x -= f->lcd.src.x;
	source.y -= f->lcd.src.y;
	ScaleResample(f->out,clip,&dest,f->lcd.art,&source);
}

static void PaintSegmentPhoto(const ScaleFrame *f, const ScaleRect *clip)
{
	ScaleRect source = f->lcd.src, cell = f->segmentCell;
	int pitch = f->lcd.cellPitch;
	int first = ScaleMapX(&f->lcdMap,cell.x);
	int end = cell.x + 11*pitch + cell.w;
	int bottom = cell.y + cell.h;
	// Keep one filter grid at the original spacing.
	if (!cell.w || pitch <= 0 ||
	    (abs(f->layout.x-first*FIXED) < FIXED/2 &&
	     abs(f->layout.pitch-ScaleMulDiv(pitch*FIXED,f->lcdMap.rx.mul,f->lcdMap.rx.div)) <= 1))
	{
		ScaleRect all = SurfaceRect(f->lcd.art);
		ScaleResample(f->out,clip,&f->layout.rect,f->lcd.art,&all);
		return;
	}
	PaintSegmentPart(f,clip,Rect(source.x,source.y,source.w,cell.y-source.y),0);
	PaintSegmentPart(f,clip,Rect(source.x,bottom,source.w,source.y+source.h-bottom),0);
	PaintSegmentPart(f,clip,Rect(source.x,cell.y,cell.x-source.x,cell.h),0);
	PaintSegmentPart(f,clip,Rect(end,cell.y,source.x+source.w-end,cell.h),0);
	for (int d = 0; d < 12; ++d, cell.x += pitch)
	{
		int x = (f->layout.x+d*f->layout.pitch+FIXED/2)/FIXED;
		PaintSegmentPart(f,clip,cell,x-ScaleMapX(&f->lcdMap,cell.x));
	}
}

static void PaintLcd(const ScaleFrame *f, const ScaleRect *clip)
{
	const ScaleLcd *lcd = &f->lcd;
	const ScaleLcdLayout *l = &f->layout;

	switch (lcd->kind)
	{
	case SCALE_LCD_ART:
		// The window can repaint before its first composed LCD, or while
		// resizing it. The segment coordinates describe the complete LCD.
		if (lcd->art != NULL && lcd->art->pix != NULL &&
		    lcd->art->w == lcd->src.w && lcd->art->h == lcd->src.h)
			PaintSegmentPhoto(f,clip);
		break;
	case SCALE_LCD_DOTS:
		if (lcd->dots == NULL) break;
		if (lcd->cells <= 1)
		{
			ScalePaintDots(f->out, clip, lcd, l);
		}
		else
		{
			int c;

			for (c = 0; c < lcd->cells; ++c)
			{
				ScaleDrawGrid(f->out, clip, l->x + c * l->pitch, l->y, l->stepX, l->stepY,
							  lcd->cellCols, lcd->cellRows, lcd->dots + c * lcd->cellCols, lcd->stride, lcd->maxLevel,
							  lcd->on, lcd->off, lcd->opaqueCells);
			}
		}
		break;
	}
	return;
}

void ScalePaintDots(ScaleSurface *dst, const ScaleRect *clip, const ScaleLcd *lcd, const ScaleLcdLayout *l)
{
	int r0 = 0;

	if (lcd->rowOn == NULL)
	{
		if (lcd->hasOff) FillRect(dst, ScaleIntersect(l->rect, *clip), lcd->off);
		ScaleDrawGrid(dst, clip, l->x, l->y, l->stepX, l->stepY,
					  lcd->cols, lcd->rows, lcd->dots, lcd->stride, lcd->maxLevel,
					  lcd->on, lcd->off, 0);
		return;
	}
	// Drive only the bands enabled by the display. The skin shows through
	// every disabled row, in both bitmap and vector face windows.
	while (r0 < lcd->rows)
	{
		int driven = lcd->rowOn[r0] != 0, r1 = r0 + 1;

		while (r1 < lcd->rows && (lcd->rowOn[r1] != 0) == driven) ++r1;
		if (driven)
		{
			if (lcd->hasOff) FillBand(dst, l, clip, r0, r1, lcd->off);
			ScaleDrawGrid(dst, clip, l->x, l->y + r0 * l->stepY, l->stepX, l->stepY,
						  lcd->cols, r1 - r0, lcd->dots + r0 * lcd->stride, lcd->stride,
						  lcd->maxLevel, lcd->on, lcd->off, 0);
		}
		r0 = r1;
	}
	return;
}

static void PaintButton(const ScaleFrame *f, int i, const ScaleRect *clip)
{
	const ScaleButton *b = &f->btn[i];
	const ScaleMap *m = b->onLcd ? &f->lcdMap : &f->map;
	ScaleRect r = ScaleMapRect(m, b->pos);
	ScaleSurface *dst = f->out;

	if (!b->pressed || b->type == 2) return;
	// inverted, or the skin over the display: the rectangle as the LCD has
	// its own (ScaleMapExact()), so that a button which covers the LCD in
	// the script covers every pixel of it
	if (b->type == 3 || b->type == 4) r = ScaleMapExact(m, b->pos);
	if (ScaleIsEmpty(ScaleIntersect(r, *clip))) return;

	switch (b->type)
	{
	case 1:										// the skin inside, moved by a pixel, in a frame
		{
			ScaleRect edge;

			if (b->pos.w > 5 && b->pos.h > 5)
			{
				ScaleRect art, in;

				art.x = b->pos.x + 2;				// the skin, one pixel inside the frame
				art.y = b->pos.y + 2;
				art.w = b->pos.w - 5;
				art.h = b->pos.h - 5;
				in.x = ScaleMapX(m, b->pos.x + 3);
				in.y = ScaleMapY(m, b->pos.y + 3);
				in.w = ScaleMapX(m, b->pos.x + b->pos.w - 2) - in.x;
				in.h = ScaleMapY(m, b->pos.y + b->pos.h - 2) - in.y;
				Filter(dst, clip, &in, f->bg, &art, SCALE_MODE_OPAQUE, 0, NULL);
			}
			edge = r;								// top row black
			edge.h = 1;
			FillRect(dst, ScaleIntersect(edge, *clip), BLACK);
			edge = r;								// left column black
			edge.w = 1;
			FillRect(dst, ScaleIntersect(edge, *clip), BLACK);
			edge = r;								// right column white
			edge.x = r.x + r.w - 1;
			edge.w = 1;
			FillRect(dst, ScaleIntersect(edge, *clip), WHITE);
			edge = r;								// bottom row white
			edge.y = r.y + r.h - 1;
			edge.h = 1;
			FillRect(dst, ScaleIntersect(edge, *clip), WHITE);
		}
		break;
	case 3:										// inverted, even over the LCD
		InvertRect(dst, ScaleIntersect(r, *clip));
		break;
	case 4:										// the skin only, which hides the LCD
		Filter(dst, clip, &r, f->bg, &b->pos, SCALE_MODE_OPAQUE, 0, NULL);
		break;
	case 5:										// a brighter circle
		BrightenCircle(dst, r, clip);
		break;
	default:									// black
		FillRect(dst, ScaleIntersect(r, *clip), BLACK);
		break;
	}
	return;
}

void ScalePaintButton(const ScaleFrame *f, int i, const ScaleRect *clip)
{
	PaintButton(f, i, clip);
	return;
}

void ScaleBlendInk(ScaleSurface *dst, const ScaleRect *clip, int x, int y,
				   const unsigned char *cov, int stride, int w, int h, ScalePixel color)
{
	ScaleRect r;
	int i, j;

	r.x = x;
	r.y = y;
	r.w = w;
	r.h = h;
	r = ScaleIntersect(ScaleIntersect(r, *clip), SurfaceRect(dst));
	for (j = r.y; j < r.y + r.h; ++j)
	{
		ScalePixel *p = PixelAt(dst, r.x, j);

		for (i = 0; i < r.w; ++i, ++p)
		{
			int a = cov[(j - y) * stride + r.x + i - x];

			if (a > 0) *p = Mix(*p, color, a);
		}
	}
	return;
}

// A snapped LCD can have its own origin and scale on either axis. Otherwise
// use the exact dimensions that the background resampler uses, including the
// rounding of the client height at a preferred fraction.
static ScaleRect ArtworkViewport(const ScaleFrame *f, int onLcd)
{
	ScaleRect view = SurfaceRect(f->out);

	if (onLcd)
	{
		ScaleRect lcd = ScaleMapRect(&f->lcdMap, f->bgRect);
		if (f->layout.levelX) { view.x = lcd.x; view.w = lcd.w; }
		if (f->layout.levelY) { view.y = lcd.y; view.h = lcd.h; }
	}
	return view;
}

// Client pixels whose filter can read a source rectangle. A rectangle
// narrower than a client pixel can still contribute to the resulting image.
ScaleRect ScaleArtworkBounds(const ScaleFrame *f, ScaleRect pos, int onLcd)
{
	ScaleRect view = ArtworkViewport(f, onLcd);
	ScaleMap map = f->map;
	ScaleRect r;
	int radiusX, radiusY;

	pos = ScaleIntersect(pos, f->bgRect);
	if (ScaleIsEmpty(pos) || ScaleIsEmpty(view)) return Rect(0, 0, 0, 0);
	map.clientX = view.x; map.clientY = view.y;
	map.srcX = f->bgRect.x; map.srcY = f->bgRect.y;
	map.rx = ScaleRatioMake(view.w, f->bgRect.w);
	map.ry = ScaleRatioMake(view.h, f->bgRect.h);
	// Include the widened filter footprint on each reduced axis.
	radiusX = Max(3, (int) ceil(3.0 * f->bgRect.w / view.w));
	radiusY = Max(3, (int) ceil(3.0 * f->bgRect.h / view.h));
	pos.x -= radiusX; pos.y -= radiusY;
	pos.w += 2 * radiusX; pos.h += 2 * radiusY;
	r = ScaleMapRect(&map, pos);
	return ScaleIntersect(r, SurfaceRect(f->out));
}

// The source indices needed by Filter for [first, end) in its destination.
// Include all taps that MakeAxis allocates, even the zero weights.
static void SourceSpan(int first, int end, int d, int s, int *lo, int *hi)
{
	double ratio = (double) s / d;
	double radius = 3.0 * (ratio > 1.0 ? ratio : 1.0);
	*lo = Max(0, (int) floor((first + 0.5) * ratio - 0.5 - radius));
	*hi = Min(s, (int) ceil((end - 0.5) * ratio - 0.5 + radius) + 1);
}

// Compose the native layer directly from the immutable atlas. The native
// tile and the sprite can have different origins and signed pitches.
static void CopyArtwork(ScaleSurface *tile, ScaleRect pos,
						const ScaleSurface *atlas, ScaleRect down, int mode,
						ScalePixel color, const unsigned char *mask, unsigned char *changed)
{
	ScaleRect r = ScaleIntersect(SurfaceRect(tile), pos);
	ScalePixel key = 0;
	int x, y;

	if (ScaleIsEmpty(r) || pos.w <= 0 || pos.h <= 0 ||
		down.x < 0 || down.y < 0 || down.x > atlas->w - pos.w || down.y > atlas->h - pos.h) return;
	if (mode == SCALE_MODE_TRANSPARENT && mask == NULL)
		key = atlas->pix[(ptrdiff_t) down.y * atlas->pitch + down.x];
	for (y = r.y; y < r.y + r.h; ++y)
	{
		int sx = r.x - pos.x, sy = y - pos.y;
		const ScalePixel *src = atlas->pix + (ptrdiff_t) (down.y + sy) * atlas->pitch + down.x + sx;
		ScalePixel *dst = PixelAt(tile, r.x, y);

		for (x = 0; x < r.w; ++x)
		{
			ScalePixel before = dst[x];
			if (mode == SCALE_MODE_OPAQUE) dst[x] = src[x];
			else if (mode == SCALE_MODE_BLEND) dst[x] = Multiply(before, src[x]);
			else if (mask ? mask[(size_t) sy * pos.w + sx + x] != 0 : src[x] != key) dst[x] = color;
			if (changed && ((before ^ dst[x]) & WHITE))
				changed[(size_t) y * tile->w + r.x + x] = 1;
		}
	}
}

// Convert either client viewport to coordinates inside the native tile.
// Equal viewports give an exact 1:1 translation.
static ScaleMap TileMap(ScaleRect bg, ScaleRect layer, ScaleRect view, int left, int top)
{
	ScaleMap m;
	m.srcX = bg.x; m.srcY = bg.y;
	m.rx = ScaleRatioMake(layer.w, view.w);
	m.ry = ScaleRatioMake(layer.h, view.h);
	m.clientX = ScaleMulDiv(layer.x-view.x, bg.w, view.w) - left;
	m.clientY = ScaleMulDiv(layer.y-view.y, bg.h, view.h) - top;
	return m;
}

// Keep a snapped dot grid (and the spacing between digit cells) where the
// window laid it out. Continuous axes use the authored 1x layout.
static void TileLcd(const ScaleFrame *f, ScaleFrame *native, ScaleRect view, int left, int top)
{
	ScaleLcdLayout *l = &native->layout;
	const ScaleLcdLayout *live = &f->layout;
	ScaleRect bg = f->bgRect;
	ScaleLayoutFrame(native, 1);
	if (live->levelX)
	{
		l->x = ScaleMulDiv(live->x - view.x*FIXED, bg.w, view.w) - left*FIXED;
		l->stepX = ScaleMulDiv(live->stepX, bg.w, view.w);
		l->pitch = ScaleMulDiv(live->pitch, bg.w, view.w);
		l->rect.x = FloorDiv(l->x, FIXED);
		l->rect.w = -FloorDiv(-(l->x + (f->lcd.cells > 1 ?
			(f->lcd.cells-1)*l->pitch + f->lcd.cellCols*l->stepX : f->lcd.cols*l->stepX)), FIXED) - l->rect.x;
	}
	if (live->levelY)
	{
		int rows = f->lcd.cells > 1 ? f->lcd.cellRows : f->lcd.rows;
		l->y = ScaleMulDiv(live->y - view.y*FIXED, bg.h, view.h) - top*FIXED;
		l->stepY = ScaleMulDiv(live->stepY, bg.h, view.h);
		l->rect.y = FloorDiv(l->y, FIXED);
		l->rect.h = -FloorDiv(-(l->y + rows*l->stepY), FIXED) - l->rect.y;
	}
}

// Render the filter footprint of one changed layer. Include the 1x layers
// underneath it in script order so masks and multiply see the original RGB.
// Filter then samples this tile on the whole background's grid.
static void PaintArtwork(const ScaleFrame *f, const ScaleRect *clip, int nAnn, int nBtn)
{
	const ScaleButton *key = nBtn ? &f->btn[nBtn - 1] : NULL;
	ScaleRect pos = key ? key->pos : f->ann[nAnn - 1].pos;
	int onLcd = key && key->onLcd;
	ScaleRect view = ArtworkViewport(f, onLcd);
	ScaleRect r = ScaleIntersect(*clip, ScaleArtworkBounds(f, pos, onLcd));
	ScaleFrame native = *f;
	ScaleRect area, local, sr;
	ScaleSurface tile;
	unsigned char *changed;
	int left, top, right, bottom, i;

	r = ScaleIntersect(r, view);
	if (ScaleIsEmpty(r)) return;
	SourceSpan(r.x-view.x, r.x+r.w-view.x, view.w, f->bgRect.w, &left, &right);
	SourceSpan(r.y-view.y, r.y+r.h-view.y, view.h, f->bgRect.h, &top, &bottom);
	area = Rect(f->bgRect.x + left, f->bgRect.y + top, right-left, bottom-top);
	tile.pitch = tile.w = area.w;
	tile.h = area.h;
	tile.pix = (ScalePixel *) malloc((size_t) tile.w * tile.h * sizeof(*tile.pix));
	changed = (unsigned char *) calloc((size_t) tile.w, tile.h);
	if (tile.pix == NULL || changed == NULL) { free(tile.pix); free(changed); return; }
	native.out = &tile;
	native.map = TileMap(f->bgRect, SurfaceRect(f->out), view, left, top);
	local = SurfaceRect(&tile);
	if (native.map.rx.mul == native.map.rx.div && native.map.ry.mul == native.map.ry.div &&
		native.map.clientX == -left && native.map.clientY == -top)
	{
		for (i = 0; i < tile.h; ++i)
			memcpy(PixelAt(&tile, 0, i), f->bg->pix + (ptrdiff_t) (area.y+i) * f->bg->pitch + area.x,
				   (size_t) tile.w * sizeof(*tile.pix));
	}
	else
	{
		ScaleRect skin = ScaleMapRect(&native.map, f->bgRect);
		FillRect(&tile, local, BLACK);
		ScaleResample(&tile, &local, &skin, f->bg, &f->bgRect);
	}
	TileLcd(f, &native, view, left, top);
	native.lcdMap = TileMap(f->bgRect, ArtworkViewport(f, 1), view, left, top);
	PaintLcd(&native, &local);
	for (i = 0; i < nAnn; ++i)
	{
		const ScaleAnnunciator *a = &f->ann[i];
		ScaleRect at = ScaleMapRect(&native.map, a->pos);
		if (!a->on) continue;
		if (at.w == a->pos.w && at.h == a->pos.h)
			CopyArtwork(&tile, at, f->sprites ? f->sprites : f->bg, a->down,
						a->mode, a->color, a->mask, !key && i+1 == nAnn ? changed : NULL);
		else Filter(&tile, &local, &at, f->sprites ? f->sprites : f->bg,
					&a->down, a->mode, a->color, a->mask);
	}
	for (i = 0; i < nBtn; ++i)
	{
		const ScaleButton *b = &f->btn[i];
		if (!b->pressed) continue;
		if (b->type == 0)
		{
			ScaleRect at = ScaleMapRect(b->onLcd ? &native.lcdMap : &native.map, b->pos);
			if (at.w == b->pos.w && at.h == b->pos.h)
				CopyArtwork(&tile, at, f->bg, b->down, SCALE_MODE_OPAQUE, 0, NULL,
							i+1 == nBtn ? changed : NULL);
			else
			{
				ScaleRect art = Rect(b->down.x, b->down.y, b->pos.w, b->pos.h);
				ScaleResample(&tile, &local, &at, f->bg, &art);
			}
		}
		else PaintButton(&native, i, &local);
	}
	sr = Rect(-left, -top, f->bgRect.w, f->bgRect.h);
	Filter(f->out, &r, &view, &tile, &sr, FILTER_CHANGED, 0, changed);
	free(changed);
	free(tile.pix);
}

void ScalePaint(const ScaleFrame *f, const ScaleRect *client)
{
	ScaleRect all = SurfaceRect(f->out);
	ScaleRect r = ScaleIntersect(*client, SurfaceRect(f->out));
	int i;

	if (ScaleIsEmpty(r)) return;

	// the same order as WM_PAINT: skin, LCD, annunciators, pressed buttons
	Filter(f->out, &r, &all, f->bg, &f->bgRect, SCALE_MODE_OPAQUE, 0, NULL);
	PaintLcd(f, &r);
	for (i = 0; i < f->nAnn; ++i)
	{
		if (f->ann[i].on) PaintArtwork(f, &r, i + 1, 0);
	}
	for (i = 0; i < f->nBtn; ++i)
	{
		if (!f->btn[i].pressed) continue;
		if (f->btn[i].type == 0) PaintArtwork(f, &r, f->nAnn, i + 1);
		else PaintButton(f, i, &r);
	}
	return;
}
