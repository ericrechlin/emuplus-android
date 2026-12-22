//
//   scale.c
//
//   Resizable KML window: geometry that does not depend on Windows.  See
//   scale.h.  SCALEPIX.C holds the pixel side of the frame.
//
//   Free software, under the terms of the GNU General Public License as
//   published by the Free Software Foundation: version 2 of the License, or
//   (at your option) any later version.  It comes without any warranty.
//

#include <math.h>
#include <stdlib.h>

#include "SCALE.H"

#define FIXED 256								// grid positions in 1/256 client pixel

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

//################
//#
//#    Geometry
//#
//################

// p / div to the nearest, halves away from zero (div > 0)
static int RoundDiv(ScaleInt64 p, int div)
{
	if (p >= 0) return (int) ((p + div / 2) / div);
	return (int) -(((-p) + div / 2) / div);
}

int ScaleMulDiv(int v, int mul, int div)
{
	return RoundDiv((ScaleInt64) v * mul, div);
}

static int Gcd(int a, int b)
{
	while (b)
	{
		int t = a % b;
		a = b;
		b = t;
	}
	return a;
}

ScaleRatio ScaleRatioMake(int mul, int div)
{
	ScaleRatio r;
	int g;

	if (div <= 0) div = 1;
	if (mul < 0) mul = 0;
	g = Gcd(mul, div);
	if (g > 1)
	{
		mul /= g;
		div /= g;
	}
	r.mul = mul;
	r.div = div;
	return r;
}

int ScaleRatioCmp(ScaleRatio a, ScaleRatio b)
{
	ScaleInt64 d = (ScaleInt64) a.mul * b.div - (ScaleInt64) b.mul * a.div;

	return d > 0 ? 1 : (d < 0 ? -1 : 0);
}

int ScaleMapX(const ScaleMap *m, int src)
{
	return m->clientX + ScaleMulDiv(src - m->srcX, m->rx.mul, m->rx.div);
}

int ScaleMapY(const ScaleMap *m, int src)
{
	return m->clientY + ScaleMulDiv(src - m->srcY, m->ry.mul, m->ry.div);
}

ScaleRect ScaleMapRect(const ScaleMap *m, ScaleRect r)
{
	int x0 = ScaleMapX(m, r.x);
	int y0 = ScaleMapY(m, r.y);
	int x1 = ScaleMapX(m, r.x + r.w);
	int y1 = ScaleMapY(m, r.y + r.h);
	ScaleRect out;

	out.x = x0;
	out.y = y0;
	out.w = x1 - x0;
	out.h = y1 - y0;
	return out;
}

// The rectangle r of the skin at the scale of the map with the size the scale
// gives it: round(w * ratio) by round(h * ratio) client pixels, whole ones
// wherever the scale gives them, at whatever client pixel its origin falls.
// ScaleMapRect() rounds the two edges of an axis each on their own, so that
// rectangles that touch in the skin touch in the client; the width between
// those edges, round((x + w) * ratio) - round(x * ratio), is then one short
// or one too many where x * ratio has a fraction, and the LCD, which has a
// size of its own, loses a column or a row of pixels and its dots are no
// longer square.  The rectangle lies with its centre on the client pixel
// nearest to the centre of the scaled one, so that neither of its edges is
// further from its place in the skin than half a pixel and half of what the
// rounding of the size moved.
ScaleRect ScaleMapExact(const ScaleMap *m, ScaleRect r)
{
	ScaleInt64 centreX = 2 * (ScaleInt64) (r.x - m->srcX) + r.w;		// twice the centre of r, from the origin of the map, in source pixels
	ScaleInt64 centreY = 2 * (ScaleInt64) (r.y - m->srcY) + r.h;
	ScaleRect out;

	out.w = ScaleMulDiv(r.w, m->rx.mul, m->rx.div);
	out.h = ScaleMulDiv(r.h, m->ry.mul, m->ry.div);
	out.x = m->clientX + RoundDiv(centreX * m->rx.mul - (ScaleInt64) out.w * m->rx.div, 2 * m->rx.div);
	out.y = m->clientY + RoundDiv(centreY * m->ry.mul - (ScaleInt64) out.h * m->ry.div, 2 * m->ry.div);
	return out;
}

ScaleRect ScaleIntersect(ScaleRect a, ScaleRect b)
{
	int x0 = Max(a.x, b.x);
	int y0 = Max(a.y, b.y);
	int x1 = Min(a.x + a.w, b.x + b.w);
	int y1 = Min(a.y + a.h, b.y + b.h);
	ScaleRect out;

	out.x = x0;
	out.y = y0;
	out.w = Max(0, x1 - x0);
	out.h = Max(0, y1 - y0);
	return out;
}

ScaleRect ScaleUnion(ScaleRect a, ScaleRect b)
{
	int x0 = Min(a.x, b.x);
	int y0 = Min(a.y, b.y);
	int x1 = Max(a.x + a.w, b.x + b.w);
	int y1 = Max(a.y + a.h, b.y + b.h);
	ScaleRect out;

	out.x = x0;
	out.y = y0;
	out.w = Max(0, x1 - x0);
	out.h = Max(0, y1 - y0);
	return out;
}

int ScaleIsEmpty(ScaleRect r)
{
	return r.w <= 0 || r.h <= 0;
}

//################
//#
//#    Snap to whole LCD pixels
//#
//#    Below the size of the script a point is a scale at which an axis of the
//#    LCD takes whole client pixels per dot; from the size of the script up
//#    it is a whole multiple of the script.  The rule of the bands is in
//#    SCALE.H.
//#
//################

// A point is m / den, den the least common multiple of the zooms.  Below the
// size of the script, m < den, m is a multiple of den / zoomX or of
// den / zoomY: the scale k / zoomX resp. k / zoomY, at which that axis takes
// k client pixels per dot.  From the size of the script up, m is a multiple
// of den, unless only the points up to the size of the script count (below).
static int IsSnapPoint(const ScaleSnap *s, int m)
{
	if (m < 1) return 0;
	if (m > s->den && s->below) return 0;
	if (m >= s->whole) return m % s->whole == 0;
	return m % (s->den / s->zoomX) == 0 || m % (s->den / s->zoomY) == 0;
}

static int IsPoint(const ScaleSnap *s, int m)
{
	return (!s->limit || m < s->limit) && IsSnapPoint(s, m);
}

static int NextPoint(const ScaleSnap *s, int m)		// the first point above m
{
	do
	{
		++m;
		if (s->below && m > s->den) return m;	// no point above the size of the script: it ends the band of the last one
	}
	while (!IsSnapPoint(s, m));
	return m;
}

static int PrevPoint(const ScaleSnap *s, int m)		// the last point up to m, 0 below the first one
{
	if (s->limit) m = Min(m, s->limit - 1);
	while (m >= 1 && !IsPoint(s, m)) --m;
	return m;
}

// The reach of the band of the point m towards the point other, in tenths of
// a den-th: a tenth of the scale, or half the distance to that point where
// the points lie nearer together than that.  Two bands never overlap; where
// they meet, it is halfway between their points.
static int Band(const ScaleSnap *s, int m, int other)
{
	return Min(s->den, 5 * (other > m ? other - m : m - other));
}

// Where the scale r lies towards the band of the point m: below it, in it,
// or above it.  The band reaches towards the next point above and towards
// the previous point below; the first point has no previous one and reaches
// down as far as up.
static int Place(ScaleRatio r, const ScaleSnap *s, int m)
{
	ScaleInt64 d = 10 * ((ScaleInt64) r.mul * s->den - (ScaleInt64) m * r.div);
	int prev = PrevPoint(s, m - 1);
	int towards = d >= 0 || prev <= 0 ? NextPoint(s, m) : prev;
	ScaleInt64 band = (ScaleInt64) Band(s, m, towards) * r.div;

	return d < -band ? -1 : (d > band ? 1 : 0);
}

// The point whose band holds the scale; where two bands meet in it, the
// nearer one, the lower one exactly in the middle.  0 in no band.
static int PointAt(const ScaleSnap *s, ScaleRatio r)
{
	int a = PrevPoint(s, (int) ((ScaleInt64) r.mul * s->den / r.div));	// the last point up to the scale
	int b = NextPoint(s, a);
	int inA = a > 0 && Place(r, s, a) == 0;
	int inB = IsPoint(s, b) && Place(r, s, b) == 0;	// above the size of the script there is no point with below

	if (inA != inB) return inA ? a : b;
	return inA ? (ScaleRatioCmp(r, ScaleRatioMake(a + b, 2 * s->den)) > 0 ? b : a) : 0;
}

void ScaleSnapStart(ScaleSnap *s, ScaleRatio now, int zoomX, int zoomY)
{
	s->zoomX = Max(1, zoomX);
	s->zoomY = Max(1, zoomY);
	s->den = s->zoomX / Gcd(s->zoomX, s->zoomY) * s->zoomY;
	s->whole = s->den;
	s->limit = 0;
	s->last = now;
	s->locked = 0;
	s->below = 0;
	if (now.mul > 0 && (ScaleInt64) now.mul * s->den % now.div == 0)
	{
		int m = (int) ((ScaleInt64) now.mul * s->den / now.div);

		s->locked = IsPoint(s, m) ? m : 0;		// a window that rests at a point holds it
	}
	return;
}

// For faces the whole-dot step is 1/units of the source. Keep the existing
// fractional points below it, and exclude points beyond the monitor's range.
static void SetFaceSnap(ScaleSnap *s, int whole, int limit)
{
	s->whole = whole;
	s->limit = limit;
	s->locked = 0;
	if ((ScaleInt64) s->last.mul * s->den % s->last.div == 0)
	{
		int m = (int) ((ScaleInt64) s->last.mul * s->den / s->last.div);
		if (IsPoint(s, m)) s->locked = m;
	}
}

void ScaleSnapFace(ScaleSnap *s, int units, ScaleRatio maxZoom)
{
	int whole = s->den / units;
	int limit = 1 + (int) ((ScaleInt64) maxZoom.mul * s->den / maxZoom.div);

	if (s->whole != whole || s->limit != limit) SetFaceSnap(s, whole, limit);
}

void ScaleSnapFaceStep(ScaleSnap *s, ScaleRatio step, ScaleRatio maxZoom)
{
	int limit = 1 + (int) ((ScaleInt64) maxZoom.mul * step.div / maxZoom.div);

	if (s->den == step.div && s->whole == step.mul && s->limit == limit &&
	    s->zoomX == 1 && s->zoomY == 1) return;
	s->den = step.div;
	s->zoomX = s->zoomY = 1;
	SetFaceSnap(s, step.mul, limit);
}

ScaleRatio ScaleSnapApply(ScaleSnap *s, ScaleRatio raw)
{
	int held = s->locked, found, m;
	ScaleRatio lo = s->last, hi = raw;

	if (held && Place(raw, s, held) == 0) return ScaleRatioMake(held, s->den);
	s->locked = 0;

	// The band the scale is in now, which the drag did not rest in unsnapped:
	// the one a point was held in and the drag left it for, where two bands
	// meet, or the one the drag came into.
	found = PointAt(s, raw);
	if (found && !held && Place(s->last, s, found) == 0) found = 0;

	// Or a band the drag passed over in one jump: every point whose band
	// lies between the last and the current scale.
	if (!found)
	{
		if (ScaleRatioCmp(raw, s->last) < 0)
		{
			lo = raw;
			hi = s->last;
		}
		for (m = Max(FloorDiv((int) (((ScaleInt64) 10 * lo.mul - lo.div) * s->den), 10 * lo.div), 1);
			 m <= (int) (((ScaleInt64) 10 * hi.mul + hi.div) * s->den / (10 * hi.div)); ++m)
		{
			int before, after;

			if (s->limit && m >= s->limit) break;
			if (!IsPoint(s, m)) continue;
			before = Place(s->last, s, m);
			after = Place(raw, s, m);
			if (!(before < 0 && after >= 0) && !(before > 0 && after <= 0)) continue;
			found = m;						// the drag reached the band from below, or from above
			if (ScaleRatioCmp(raw, s->last) < 0) break;	// coming down: the band next to raw
		}
	}
	s->locked = found;
	s->last = raw;
	return found ? ScaleRatioMake(found, s->den) : raw;
}

//################
//#
//#    Window size
//#
//################

// zoomX and zoomY: the source pixels per dot of the LCD, which tell the snap where the whole pixels per dot are
void ScaleSizeStart(ScaleSizeState *st, ScaleRatio nowX, ScaleRatio nowY, int clientW, int clientH,
					int zoomX, int zoomY)
{
	ScaleSnapStart(&st->snapX, nowX, zoomX, zoomY);
	ScaleSnapStart(&st->snapY, nowY, zoomX, zoomY);
	st->maxPixels = SCALE_MAX_PIXELS;
	st->startW = clientW;
	st->startH = clientH;
	return;
}

// The least window side ScaleSizeLimit() allows. 32, as always, until a skin
// needs more: a vector face is resolved from NP_FACE_MIN_SIZE, 64 (FACE.C)
static int MinSide = 32;

void ScaleSizeLimit(int srcW, int srcH, int *pnMinW, int *pnMinH)
{
	*pnMinW = Max(MinSide, srcW / 10);			// a tenth of the original, MinSide pixel at least
	*pnMinH = Max(MinSide, srcH / 10);
	return;
}

void ScaleMinSide(int px)
{
	MinSide = Max(32, px);
	return;
}

// at most SCALE_MAX_PIXELS client pixels at locked proportions
static ScaleRatio Capped(ScaleRatio r, int srcW, int srcH, int maxPixels)
{
	int w, h;
	ScaleRatio cap = ScaleRatioMake(SCALE_MAX_SIDE, Max(srcW, srcH));

	if (ScaleRatioCmp(r, cap) > 0) r = cap;
	w = ScaleMulDiv(srcW, r.mul, r.div);
	h = ScaleMulDiv(srcH, r.mul, r.div);
	if ((ScaleInt64) w * h > maxPixels)
	{
		double most = sqrt((double) maxPixels / ((double) srcW * srcH));
		int units = (int) (most * 10000.0);
		do
		{
			r = ScaleRatioMake(units--, 10000);
			w = ScaleMulDiv(srcW, r.mul, r.div);
			h = ScaleMulDiv(srcH, r.mul, r.div);
		} while ((ScaleInt64) w * h > maxPixels);
	}
	return r;
}

void ScaleSizeFit(const ScaleSettings *set, ScaleSizeState *st, int srcW, int srcH,
				  int reqW, int reqH, int drive,
				  ScaleRatio *outX, ScaleRatio *outY, int *pnClientW, int *pnClientH)
{
	int minW, minH, clientW, clientH;
	// Scale Screen Continuously off without Snap to Integer: only the points
	// up to the size of the script, where a screen that takes whole pixels per
	// dot is drawn as the script has it; above it it is, at any scale
	int below = !set->snapToInteger && !set->smoothScreen;
	int snap = set->snapToInteger || below;

	st->snapX.below = st->snapY.below = below;
	if (below)
	{
		if (st->snapX.locked > st->snapX.den) st->snapX.locked = 0;	// a whole multiple above the size of the script is no point then
		if (st->snapY.locked > st->snapY.den) st->snapY.locked = 0;
	}

	ScaleSizeLimit(srcW, srcH, &minW, &minH);
	reqW = Clamp(reqW, minW, SCALE_MAX_SIDE);
	reqH = Clamp(reqH, minH, SCALE_MAX_SIDE);

	if (set->lockProportions)
	{
		ScaleRatio r;

		if (drive < 0)
		{
			// the axis that moved further, relative to the size it began at
			ScaleInt64 dx = (ScaleInt64) (reqW > st->startW ? reqW - st->startW : st->startW - reqW) * srcH;
			ScaleInt64 dy = (ScaleInt64) (reqH > st->startH ? reqH - st->startH : st->startH - reqH) * srcW;
			drive = dx >= dy ? 0 : 1;
		}
		r = drive == 0 ? ScaleRatioMake(reqW, srcW) : ScaleRatioMake(reqH, srcH);
		r = Capped(r, srcW, srcH, st->maxPixels);
		if (snap)
		{
			ScaleRatio snapped = ScaleSnapApply(&st->snapX, r);
			if (ScaleRatioCmp(snapped, Capped(snapped, srcW, srcH, st->maxPixels)) == 0)
				r = snapped;
			else
				st->snapX.locked = 0;
		}
		*outX = *outY = r;
	}
	else
	{
		ScaleRatio rx = ScaleRatioMake(reqW, srcW);
		ScaleRatio ry = ScaleRatioMake(reqH, srcH);

		if (snap)
		{
			rx = ScaleSnapApply(&st->snapX, rx);
			ry = ScaleSnapApply(&st->snapY, ry);
		}
		*outX = rx;
		*outY = ry;
	}

	clientW = ScaleMulDiv(srcW, outX->mul, outX->div);
	clientH = ScaleMulDiv(srcH, outY->mul, outY->div);
	if (!set->lockProportions && (ScaleInt64) clientW * clientH > st->maxPixels)
	{
		// too many pixels: the axis the user is not dragging gives way
		if (drive == 1)
		{
			clientW = st->maxPixels / clientH;
			*outX = ScaleRatioMake(clientW, srcW);
			st->snapX.locked = 0;
		}
		else
		{
			clientH = st->maxPixels / clientW;
			*outY = ScaleRatioMake(clientH, srcH);
			st->snapY.locked = 0;
		}
	}
	*pnClientW = clientW;
	*pnClientH = clientH;
	return;
}

void ScalePlaceDragged(ScaleWinRect *r, int hEdge, int vEdge, int frameW, int frameH, int w, int h)
{
	if (hEdge == SCALE_EDGE_LOW) r->left = r->right - w - frameW;
	else						r->right = r->left + w + frameW;
	if (vEdge == SCALE_EDGE_LOW) r->top = r->bottom - h - frameH;
	else						r->bottom = r->top + h + frameH;
	return;
}

void ScaleSizeMaximize(int srcW, int srcH, int availW, int availH, int *pnW, int *pnH)
{
	int k = Min(availW / srcW, availH / srcH);

	k = Max(k, 1);
	*pnW = k * srcW;
	*pnH = k * srcH;
	return;
}

//################
//#
//#    Preferred zoom levels
//#
//################

// The whole multiples of srcW x srcH the window takes, 4 at the most
static int WholeLevels(int srcW, int srcH)
{
	int k = Min((int) sqrt((double) SCALE_MAX_PIXELS / ((double) srcW * (double) srcH)),
				Min(SCALE_MAX_SIDE / Max(1,srcW),SCALE_MAX_SIDE / Max(1,srcH)));

	return Clamp(k, 1, 4);
}

// A point of the snap below the size of srcW x srcH that the window takes: a
// scale whose client area would be below the smallest one is no level, as the
// window never has it.  So 1/12 of Zoomxy 8 12 is none, below the tenth of
// every script
static int IsLevel(const ScaleSnap *s, int srcW, int srcH, int m)
{
	int nMinW, nMinH;

	if (!IsPoint(s, m)) return 0;
	ScaleSizeLimit(srcW, srcH, &nMinW, &nMinH);
	return ScaleMulDiv(srcW, m, s->den) >= nMinW && ScaleMulDiv(srcH, m, s->den) >= nMinH;
}

// The zoom levels a user picks from, from the smallest: below the size of the
// script every scale at which a dot of the LCD takes whole pixels, the points
// of the snap there that the window takes, then the whole multiples as far as
// the window takes them and up to four.  zoomX, zoomY: the source pixels per
// dot of the LCD, 1 without a dot matrix
int ScaleZoomCount(int zoomX, int zoomY, int srcW, int srcH)
{
	ScaleSnap s;
	int m, n = 0;

	ScaleSnapStart(&s, ScaleRatioMake(0, 1), zoomX, zoomY);
	for (m = 1; m < s.den; ++m)
	{
		if (IsLevel(&s, srcW, srcH, m)) ++n;
	}
	return n + WholeLevels(srcW, srcH);
}

// The ratio of level i, 0 to ScaleZoomCount() - 1
ScaleRatio ScaleZoomLevel(int zoomX, int zoomY, int srcW, int srcH, int i)
{
	ScaleSnap s;
	int m;

	ScaleSnapStart(&s, ScaleRatioMake(0, 1), zoomX, zoomY);
	for (m = 1; m < s.den; ++m)
	{
		if (IsLevel(&s, srcW, srcH, m) && i-- == 0) return ScaleRatioMake(m, s.den);
	}
	return ScaleRatioMake(Clamp(i + 1, 1, WholeLevels(srcW, srcH)), 1);
}

// Keep an exact choice even if two nearby levels round to similar sizes.
// A dragged client can be one pixel off on each axis. Prefer the closest
// rounded size (and the smaller level on a tie).
int ScaleZoomIndex(int zoomX, int zoomY, int srcW, int srcH, ScaleRatio nowX, ScaleRatio nowY)
{
	int i, n = ScaleZoomCount(zoomX, zoomY, srcW, srcH);
	int w = ScaleMulDiv(srcW,nowX.mul,nowX.div), h = ScaleMulDiv(srcH,nowY.mul,nowY.div);
	int nearest = -1, distance = 3;

	for (i = 0; i < n; ++i)
	{
		ScaleRatio r = ScaleZoomLevel(zoomX,zoomY,srcW,srcH,i);
		int dx = abs(ScaleMulDiv(srcW,r.mul,r.div) - w);
		int dy = abs(ScaleMulDiv(srcH,r.mul,r.div) - h);

		if (ScaleRatioCmp(r,nowX) == 0 && ScaleRatioCmp(r,nowY) == 0) return i;
		if (dx <= 1 && dy <= 1 && dx + dy < distance)
		{
			nearest = i;
			distance = dx + dy;
		}
	}
	return nearest;
}

// The level Zoom In (nDirection above 0) or Zoom Out (below 0) goes to from
// the window of nowX x nowY: from a level its neighbour; from between two
// levels the next one above, or below, the window.  -1 when there is none
int ScaleZoomStep(int zoomX, int zoomY, int srcW, int srcH, ScaleRatio nowX, ScaleRatio nowY, int nDirection)
{
	int i, n = ScaleZoomCount(zoomX, zoomY, srcW, srcH);

	if (n <= 0) return -1;
	i = ScaleZoomIndex(zoomX, zoomY, srcW, srcH, nowX, nowY);
	if (i >= 0) return nDirection > 0 ? (i + 1 < n ? i + 1 : -1) : (i > 0 ? i - 1 : -1);

	// between two levels: with free proportions the window can lie between
	// the two with one axis and beyond with the other; Zoom In goes from the
	// larger scale and Zoom Out from the smaller one
	{
		int cmp = ScaleRatioCmp(nowX,nowY);
		ScaleRatio r = nDirection > 0 ? (cmp > 0 ? nowX : nowY) : (cmp < 0 ? nowX : nowY);

		if (nDirection > 0)
		{
			for (i = 0; i < n; ++i)
			{
				if (ScaleRatioCmp(ScaleZoomLevel(zoomX, zoomY, srcW, srcH, i),r) > 0) return i;
			}
		}
		else
		{
			for (i = n - 1; i >= 0; --i)
			{
				if (ScaleRatioCmp(ScaleZoomLevel(zoomX, zoomY, srcW, srcH, i),r) < 0) return i;
			}
		}
	}
	return -1;
}

// The level a window opens at: -1 when a window of the scale nowX x nowY, with
// extraW x extraH of window around its client area, fits into availW x
// availH; else the largest level whose window does, or the smallest one when
// none does
int ScaleZoomFitMenu(int zoomX, int zoomY, int srcW, int srcH, int extraW, int extraH,
				 int availW, int availH, ScaleRatio nowX, ScaleRatio nowY, int limitToOne, int (*menuHeight)(int))
{
	int i = ScaleZoomCount(zoomX, zoomY, srcW, srcH) - 1;
	int w = ScaleMulDiv(srcW, nowX.mul, nowX.div);

	if (w + extraW <= availW
		&& ScaleMulDiv(srcH, nowY.mul, nowY.div) + extraH + (menuHeight ? menuHeight(w) : 0) <= availH) return -1;
	if (limitToOne) i -= WholeLevels(srcW,srcH) - 1;
	for (; i > 0; --i)
	{
		ScaleRatio r = ScaleZoomLevel(zoomX, zoomY, srcW, srcH, i);

		w = ScaleMulDiv(srcW, r.mul, r.div);
		if (w + extraW <= availW
			&& ScaleMulDiv(srcH, r.mul, r.div) + extraH + (menuHeight ? menuHeight(w) : 0) <= availH) break;
	}
	return i;
}

int ScaleZoomFit(int zoomX, int zoomY, int srcW, int srcH, int extraW, int extraH,
				 int availW, int availH, ScaleRatio nowX, ScaleRatio nowY)
{
	return ScaleZoomFitMenu(zoomX,zoomY,srcW,srcH,extraW,extraH,availW,availH,nowX,nowY,0,NULL);
}

//################
//#
//#    Face zoom sizing
//#
//################

static int FaceOuterHeight(int w, int h, const ScaleFaceViewport *view)
{
	return h + view->frameH + (view->menuHeight ? view->menuHeight(w) : 0);
}

int ScaleFaceClientFits(int w, int h, const ScaleFaceViewport *view)
{
	return w <= SCALE_MAX_SIDE && h <= SCALE_MAX_SIDE &&
	       w + view->frameW <= view->width && h + view->frameH <= view->height &&
	       FaceOuterHeight(w, h, view) <= view->height;
}

static int FaceZoomFits(int srcW, int srcH, int level, int units, const ScaleFaceViewport *view)
{
	return ScaleFaceClientFits(ScaleMulDiv(srcW, level, units), ScaleMulDiv(srcH, level, units), view);
}

// The greatest zoom whose rounded size is at most pixels.
static int FaceZoomAtMost(int src, int units, int pixels)
{
	return (int) (((((ScaleInt64) 2) * pixels + 1) * units - 1) / (((ScaleInt64) 2) * src));
}

int ScaleFaceMinZoom(int srcW, int srcH, int units)
{
	int minW, minH;

	ScaleSizeLimit(srcW, srcH, &minW, &minH);
	return 1 + Max(FaceZoomAtMost(srcW, units, minW - 1), FaceZoomAtMost(srcH, units, minH - 1));
}

int ScaleFaceMaxZoom(int srcW, int srcH, int units, const ScaleFaceViewport *view)
{
	int w = Min(SCALE_MAX_SIDE, view->width - view->frameW);
	int h = Min(SCALE_MAX_SIDE, view->height - view->frameH);
	int level, first;

	if (w <= 0 || h <= 0) return 0;
	first = ScaleFaceMinZoom(srcW, srcH, units);
	level = Min(FaceZoomAtMost(srcW, units, w), FaceZoomAtMost(srcH, units, h));
	while (level >= first && !FaceZoomFits(srcW, srcH, level, units, view)) --level;
	return level >= first ? level : 0;
}

ScaleRatio ScaleFaceDefaultZoom(int srcW, int srcH, int units, const ScaleFaceViewport *view)
{
	ScaleFaceViewport target = *view;
	int level, src, side, minW, minH;
	int landscape = srcW >= srcH;

	if (landscape) target.width = (int) (((ScaleInt64) 2) * target.width / 3);
	else target.height = (int) (((ScaleInt64) 2) * target.height / 3);
	level = ScaleFaceMaxZoom(srcW, srcH, units, &target);
	if (level > 0) return ScaleRatioMake(level, units);

	target = *view;
	target.height = (int) (((ScaleInt64) 9) * target.height / 10);
	ScaleSizeLimit(srcW, srcH, &minW, &minH);
	src = landscape ? srcW : srcH;
	if (ScaleFaceMinZoom(srcW, srcH, units) == 1 && FaceZoomFits(srcW, srcH, 1, units, &target))
		return ScaleRatioMake(1, units);
	// Size the longer side in whole window pixels. Menu wrapping can reduce
	// the outer height at a wider size, so check candidates from largest down.
	side = Min(ScaleMulDiv(src, 1, units), landscape ? target.width - target.frameW : target.height - target.frameH);
	for (; side >= (landscape ? minW : minH); --side)
	{
		int w = ScaleMulDiv(srcW, side, src), h = ScaleMulDiv(srcH, side, src);
		if (w >= minW && h >= minH && ScaleFaceClientFits(w, h, &target)) return ScaleRatioMake(side, src);
	}
	return ScaleRatioCmp(ScaleRatioMake(minW, srcW), ScaleRatioMake(minH, srcH)) > 0
	       ? ScaleRatioMake(minW, srcW) : ScaleRatioMake(minH, srcH);
}

//################
//#
//#    The frame
//#
//################

int ScaleMostlyOnLcd(ScaleRect pos, ScaleRect lcd)
{
	int w = Min(pos.x + pos.w, lcd.x + lcd.w) - Max(pos.x, lcd.x);
	int h = Min(pos.y + pos.h, lcd.y + lcd.h) - Max(pos.y, lcd.y);

	if (w <= 0 || h <= 0) return 0;
	return 2 * w * h >= pos.w * pos.h;
}

// Where the LCD draws at the window scale.  smooth is 0 when the screen must
// take whole pixels per dot: then every axis takes as many pixels per dot as
// the window allows, and what does not fit into a whole multiple follows the
// window scale.  The area of the LCD is its rectangle of the skin with the
// size the window scale gives it (ScaleMapExact()), so that its dots take
// whole pixels at every scale at which the scale gives them whole ones.
void ScaleLayoutFrame(ScaleFrame *f, int smooth)
{
	ScaleLcdLayout *l = &f->layout;
	const ScaleLcd *lcd = &f->lcd;
	ScaleRect none = { 0, 0, 0, 0 };

	l->levelX = l->levelY = 0;
	l->area = l->rect = none;
	l->x = l->y = l->stepX = l->stepY = l->pitch = 0;
	f->lcdMap = f->map;							// a softkey follows the window unless the dots do not

	if (lcd->kind == SCALE_LCD_NONE || ScaleIsEmpty(lcd->src)) return;

	l->area = ScaleMapExact(&f->map, lcd->src);		// the size the scale gives the LCD, wherever its origin falls
	if (lcd->kind == SCALE_LCD_ART || lcd->cols <= 0 || lcd->rows <= 0) return;

	if (lcd->cells <= 1)
		ScaleLayoutMatrix(f, l->area, smooth);
	else
	{
		int n = lcd->cells;
		int dw = lcd->cellCols * lcd->zoomX;	// a digit in source pixels
		int dh = lcd->cellRows * lcd->zoomY;
		int left = Max(0, lcd->cellX);			// the LCD's margin around the digit block
		int top = Max(0, lcd->cellY);
		int x0 = lcd->src.x + left;				// the first cell in the skin: its offset is one of the
		int y0 = lcd->src.y + top;				// LCD, as the Lcd block of a Sacajawea script gives it
		int k, pitch = 0, need = 0;

		// The digits take one scale for both axes, so they keep the proportions
		// of the skin.  A number of pixels per dot of their own in height, the
		// largest the LCD rectangle takes, made the row too tall for the
		// rectangle, over the annunciators below the digits.
		// The largest whole number of pixels per dot for which the digits fit
		// into the LCD rectangle: in with their margin, at the digit distance
		// of the skin or with at least a third of a digit between two digits,
		// whichever is wider, and in height
		if (!smooth && dw > 0 && n > 1)
		{
			for (k = l->area.w / (left + (n - 1) * lcd->cellPitch + dw); k >= 1; --k)
			{
				pitch = Max(k * lcd->cellPitch, k * dw + (k * dw + 2) / 3);
				need = (n - 1) * pitch + k * dw;	// the width of the digit row at that distance
				if (k * left + need <= l->area.w && k * dh <= l->area.h) break;
			}
			l->levelX = k >= 1 ? k : 0;
		}

		// at a whole number the layout of the skin is that number of times
		// larger; what the area has in addition goes between the digits
		if (l->levelX)
		{
			int row, band;							// the digit row, and where it lies in the skin, in client pixels

			l->x = (l->area.x + l->levelX * left) * FIXED;
			l->stepX = lcd->zoomX * l->levelX * FIXED;
			l->pitch = (pitch + (l->area.w - l->levelX * left - need) / (n - 1)) * FIXED;

			// the row lies in the band the digits of the skin take at the
			// window scale, from the annunciators above them to those below,
			// with what the band has in addition split; so it stays between
			// those annunciators, which follow that scale
			l->levelY = l->levelX;
			l->stepY = lcd->zoomY * l->levelY * FIXED;
			band = ScaleMapY(&f->map,lcd->src.y + top);
			row = band + (ScaleMapY(&f->map,lcd->src.y + top + dh) - band - l->levelY * dh) / 2;
			row = Min(Max(row,l->area.y),l->area.y + l->area.h - l->levelY * dh);
			l->y = row * FIXED;

			f->lcdMap.rx = ScaleRatioMake(l->levelX, 1);
			f->lcdMap.srcX = x0;
			f->lcdMap.clientX = (l->x + FIXED / 2) / FIXED;
			f->lcdMap.ry = ScaleRatioMake(l->levelY, 1);
			f->lcdMap.srcY = y0;
			f->lcdMap.clientY = row;
		}
		else
		{
			l->x = ScaleMapX(&f->map, x0) * FIXED;
			l->stepX = lcd->zoomX * f->map.rx.mul * FIXED / f->map.rx.div;
			l->pitch = lcd->cellPitch * f->map.rx.mul * FIXED / f->map.rx.div;
			l->y = ScaleMapY(&f->map, y0) * FIXED;
			l->stepY = lcd->zoomY * f->map.ry.mul * FIXED / f->map.ry.div;
		}

		// the digit row as it is drawn, from the first column to the end of the
		// last one and from the first row to the last: the rounding of the scale
		// can put it a pixel outside the area
		l->rect.x = FloorDiv(l->x,FIXED);
		l->rect.y = FloorDiv(l->y,FIXED);
		l->rect.w = -FloorDiv(-(l->x + (n - 1) * l->pitch + lcd->cellCols * l->stepX),FIXED) - l->rect.x;
		l->rect.h = -FloorDiv(-(l->y + lcd->cellRows * l->stepY),FIXED) - l->rect.y;
	}
	return;
}

// The dot matrix of the frame in the client rectangle area: what
// ScaleLayoutFrame() does for a matrix without cells, for a frame whose LCD
// rectangle is known in client pixels already (a .face skin, FACE.C). smooth
// as in ScaleLayoutFrame().
void ScaleLayoutMatrix(ScaleFrame *f, ScaleRect area, int smooth)
{
	ScaleLcdLayout *l = &f->layout;
	const ScaleLcd *lcd = &f->lcd;
	int w = lcd->cols * lcd->zoomX;			// the matrix in source pixels
	int h = lcd->rows * lcd->zoomY;

	l->area = area;
	if (!f->stretchPixels && w > 0 && h > 0)
	{
		// Preserve a rectangle that could already be a uniform scale
		// rounded to device pixels on both axes (including FacePixels).
		ScaleInt64 difference = (ScaleInt64)area.w * h - (ScaleInt64)area.h * w;
		if (2 * difference > w + h)
			area.w = ScaleMulDiv(w, area.h, h);
		else if (-2 * difference > w + h)
			area.h = ScaleMulDiv(h, area.w, w);
	}
	if (!smooth && w > 0 && h > 0)
	{
		if (area.w >= w) l->levelX = area.w / w;
		if (area.h >= h) l->levelY = area.h / h;
	}

	if (!f->stretchPixels) l->levelX = l->levelY = Min(l->levelX, l->levelY);

	// the screen, centered in the area
	l->rect.w = l->levelX ? w * l->levelX : area.w;
	l->rect.h = l->levelY ? h * l->levelY : area.h;
	l->rect.x = l->area.x + (l->area.w - l->rect.w) / 2;
	l->rect.y = l->area.y + (l->area.h - l->rect.h) / 2;
	l->x = l->rect.x * FIXED;
	l->y = l->rect.y * FIXED;
	l->stepX = l->levelX ? lcd->zoomX * l->levelX * FIXED : l->rect.w * FIXED / lcd->cols;
	l->stepY = l->levelY ? lcd->zoomY * l->levelY * FIXED : l->rect.h * FIXED / lcd->rows;

	if (l->rect.w > 0 && lcd->src.w > 0)
	{
		f->lcdMap.rx = ScaleRatioMake(l->rect.w, lcd->src.w);
		f->lcdMap.srcX = lcd->src.x;
		f->lcdMap.clientX = l->rect.x;
	}
	if (l->rect.h > 0 && lcd->src.h > 0)
	{
		f->lcdMap.ry = ScaleRatioMake(l->rect.h, lcd->src.h);
		f->lcdMap.srcY = lcd->src.y;
		f->lcdMap.clientY = l->rect.y;
	}
	return;
}

// p / div downwards resp. upwards, to a whole number (div > 0)
static int FloorDiv64(ScaleInt64 p, int div)
{
	return p >= 0 ? (int) (p / div) : (int) -(((-p) + div - 1) / div);
}

static int CeilDiv64(ScaleInt64 p, int div)
{
	return p > 0 ? (int) ((p - 1) / div) + 1 : (int) -((-p) / div);
}

// The client pixels over the rectangle r of the skin at the scale of the map,
// each edge of it taken outward to a whole pixel: every pixel that any part
// of r can be drawn to lies in it
static ScaleRect ScaleMapOver(const ScaleMap *m, ScaleRect r)
{
	ScaleRect out;

	out.x = m->clientX + FloorDiv64((ScaleInt64) (r.x - m->srcX) * m->rx.mul, m->rx.div);
	out.y = m->clientY + FloorDiv64((ScaleInt64) (r.y - m->srcY) * m->ry.mul, m->ry.div);
	out.w = m->clientX + CeilDiv64((ScaleInt64) (r.x + r.w - m->srcX) * m->rx.mul, m->rx.div) - out.x;
	out.h = m->clientY + CeilDiv64((ScaleInt64) (r.y + r.h - m->srcY) * m->ry.mul, m->ry.div) - out.y;
	return out;
}

// The client rectangle that the part r of the LCD, a rectangle in source
// pixels of the skin, is drawn over: every pixel that a change of r can
// alter lies in it.  A dot matrix of one cell takes the rows and columns of
// dots that r reaches, as its grid draws them (ScaleDrawGrid()): the grid
// lies in layout.rect, where the rounding of ScaleMapExact() put the LCD,
// not where the window scale alone puts r.  A composed image is resampled
// into layout.area: the part lies there as ScaleMapExact() scaled the
// rectangle of the LCD, each edge outward to a whole pixel.  The digits of
// digit cells lie where lcdMap puts them.
ScaleRect ScaleLcdPartRect(const ScaleFrame *f, ScaleRect r)
{
	const ScaleLcd *lcd = &f->lcd;
	const ScaleLcdLayout *l = &f->layout;
	ScaleRect out;
	ScaleMap drawn;
	int first, last;							// the first line of dots, a row or a column, that the part reaches, and the one past the last

	if (lcd->kind == SCALE_LCD_ART && !ScaleIsEmpty(l->area) && !ScaleIsEmpty(lcd->src))
	{
		drawn.rx = ScaleRatioMake(l->area.w, lcd->src.w);
		drawn.ry = ScaleRatioMake(l->area.h, lcd->src.h);
		drawn.srcX = lcd->src.x;
		drawn.srcY = lcd->src.y;
		drawn.clientX = l->area.x;
		drawn.clientY = l->area.y;
		return ScaleMapOver(&drawn, r);
	}
	if (lcd->kind != SCALE_LCD_DOTS || lcd->cells > 1 || lcd->cols <= 0 || lcd->rows <= 0 ||
		lcd->zoomX <= 0 || lcd->zoomY <= 0 || l->stepX <= 0 || l->stepY <= 0 || ScaleIsEmpty(lcd->src))
		return ScaleMapRect(&f->lcdMap, r);
	first = Max(0, FloorDiv(r.x - lcd->src.x, lcd->zoomX));
	last = Min(lcd->cols, -FloorDiv(-(r.x + r.w - lcd->src.x), lcd->zoomX));
	out.x = FloorDiv(l->x + first * l->stepX, FIXED);
	out.w = -FloorDiv(-(l->x + last * l->stepX), FIXED) - out.x;
	first = Max(0, FloorDiv(r.y - lcd->src.y, lcd->zoomY));
	last = Min(lcd->rows, -FloorDiv(-(r.y + r.h - lcd->src.y), lcd->zoomY));
	out.y = FloorDiv(l->y + first * l->stepY, FIXED);
	out.h = -FloorDiv(-(l->y + last * l->stepY), FIXED) - out.y;
	return out;
}

int ScaleHitButton(const ScaleFrame *f, int i, int x, int y)
{
	const ScaleButton *b = &f->btn[i];
	ScaleRect r = ScaleMapRect(b->onLcd ? &f->lcdMap : &f->map, b->pos);

	return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

//################
//#
//#    Annunciators
//#
//################

int ScaleOpaqueMode(int nValue, int nDefault)
{
	return nValue == SCALE_OPAQUE_OMITTED ? nDefault : nValue;
}

int ScaleOpaqueValue(unsigned long nParam)
{
	return nParam <= SCALE_MODE_BLEND ? (int) nParam : SCALE_MODE_OPAQUE;
}

int ScaleAnnunciatorOn(int mode, int set, int lit, ScalePixel ink)
{
	if (!lit || !set) return 0;
	if (mode == SCALE_MODE_TRANSPARENT) return ink != SCALE_COLOR_UNDEFINED;
	return 1;
}

int ScaleMultiplyChannel(int base, int sprite)
{
	return (base * sprite + 127) / 255;
}
