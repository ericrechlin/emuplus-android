/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Anti-aliased rasterizer for adaptive faces (native/face.h), milestone 2.
 *
 * Dependency-free: shapes are filled with signed-distance coverage
 * (clamp(0.5 - distance, 0, 1)), with whole-pixel interior spans written
 * directly; text uses the vendored stb_truetype (third_party/stb), and text
 * drawn below SMALL_TEXT px is rasterized at SUPERSAMPLE x and box-filtered
 * (see glyph_small). Blending
 * is integer, and this file is compiled with -ffp-contract=off, so the
 * same input gives the same pixels on every platform (native == WASM). */
#include "face_raster.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>

#include "strict_assert.h"
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "../third_party/stb/stb_truetype.h"

void np_strict_assert_failed(const char *check, const char *file, int line) {
#ifdef NDEBUG
  static int strict = -1;          /* read once: NP_STRICT_ASSERTS set and not "0" */
  if (strict < 0) {
    const char *v = getenv("NP_STRICT_ASSERTS");
    strict = v && *v && strcmp(v, "0");
  }
  if (!strict)
    return;
#endif
  fprintf(stderr, "%s:%d: check failed: %s\n", file, line, check);
  fflush(stderr);
  abort();
}

/* ---- blending -------------------------------------------------------- */

/* Blend color c over an opaque pixel or a premultiplied printer layer. */
static void blend(uint32_t *p, uint32_t c, unsigned cov) {
  unsigned a = ((c >> 24) * cov + 127) / 255;
  if (!a)
    return;
  if (a == 255) {
    *p = c | 0xff000000u;
    return;
  }
  uint32_t d = *p, out = (a + ((d >> 24) * (255 - a) + 127) / 255) << 24;
  for (int shift = 0; shift < 24; shift += 8) {
    unsigned dc = d >> shift & 255, sc = c >> shift & 255;
    out |= ((sc * a + dc * (255 - a) + 127) / 255) << shift;
  }
  *p = out;
}

static uint32_t lerp(uint32_t a, uint32_t b, double t) {
  if (t <= 0) return a;
  if (t >= 1) return b;
  unsigned w = (unsigned)lround(t * 256);
  uint32_t out = 0;
  for (int shift = 0; shift < 32; shift += 8) {
    unsigned ca = a >> shift & 255, cb = b >> shift & 255;
    out |= ((ca * (256 - w) + cb * w + 128) >> 8) << shift;
  }
  return out;
}

static unsigned coverage(double distance) { /* distance < 0 inside */
  double c = 0.5 - distance;
  return c <= 0 ? 0 : c >= 1 ? 255 : (unsigned)lround(c * 255);
}

/* ---- shapes ---------------------------------------------------------- */

static double rounded_box_sdf(double px, double py, double cx, double cy,
                              double hx, double hy, double r) {
  double qx = fabs(px - cx) - (hx - r), qy = fabs(py - cy) - (hy - r);
  double ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
  double inside = qx > qy ? qx : qy;
  return sqrt(ox * ox + oy * oy) + (inside < 0 ? inside : 0) - r;
}

static double ellipse_sdf(double px, double py, double cx, double cy, double rx, double ry) {
  /* First-order distance estimate: exact on the axes, smooth elsewhere. */
  double nx = (px - cx) / rx, ny = (py - cy) / ry;
  double k = sqrt(nx * nx + ny * ny);
  if (k == 0)
    return -(rx < ry ? rx : ry);
  double gx = nx / rx, gy = ny / ry, g = sqrt(gx * gx + gy * gy);
  return (k - 1) * k / (g * k > 0 ? g * k : 1);
}

/* width*height pixels holding layout pixels (ox..ox+width-1, oy..oy+height-1):
 * a whole canvas has ox = oy = 0, a switch's box its own origin. Drawing
 * works in layout coordinates throughout, so a box samples every pixel
 * exactly where a whole paint does. */
typedef struct {
  uint32_t *pixels;
  int width, height;
  int ox, oy;
  int stride;            /* pixels between rows, including when clipped to a band */
  const atomic_bool *stop; /* a background paint gives up once this is set */
} canvas;

/* A background paint given up (native/face.c): the stop is set and stays set. */
static bool stopped(const canvas *c) {
  return c->stop && atomic_load_explicit(c->stop, memory_order_relaxed);
}

static uint32_t *at(const canvas *c, int x, int y) {
  return &c->pixels[(size_t)(y - c->oy) * c->stride + (x - c->ox)];
}
static bool inside(const canvas *c, int x, int y) {
  return x >= c->ox && y >= c->oy && x < c->ox + c->width && y < c->oy + c->height;
}

static void clip(const canvas *c, double x0, double y0, double x1, double y1,
                 int *ix0, int *iy0, int *ix1, int *iy1) {
  *ix0 = x0 < c->ox ? c->ox : (int)floor(x0);
  *iy0 = y0 < c->oy ? c->oy : (int)floor(y0);
  *ix1 = x1 > c->ox + c->width ? c->ox + c->width : (int)ceil(x1);
  *iy1 = y1 > c->oy + c->height ? c->oy + c->height : (int)ceil(y1);
}

/* The pixels [*sx0, *sx1) of row py whose centres have ellipse_sdf <= deep.
 * Along a row inside the ellipse the distance grows with |px - cx|, so each
 * half is one binary search; every pixel between the two ends is as deep. */
static void ellipse_span(double cx, double cy, double rx, double ry, double py, double deep,
                         int x0, int x1, int *sx0, int *sx1) {
  int mid = (int)floor(cx - 0.5); /* last pixel whose centre is at or left of cx */
  int right = mid + 1;            /* first pixel whose centre is right of cx */
  if (right < x0) right = x0;
  if (mid >= x1) mid = x1 - 1;
  int hi = x0 - 1, lo = x1;       /* deepest reach to the right and to the left */
  if (right < x1 && ellipse_sdf(right + 0.5, py, cx, cy, rx, ry) <= deep) {
    int a = right, b = x1 - 1; /* a qualifies; find the last that does */
    while (a < b) {
      int m = a + (b - a + 1) / 2;
      if (ellipse_sdf(m + 0.5, py, cx, cy, rx, ry) <= deep) a = m;
      else b = m - 1;
    }
    hi = a;
  }
  if (mid >= x0 && ellipse_sdf(mid + 0.5, py, cx, cy, rx, ry) <= deep) {
    int a = x0, b = mid; /* b qualifies; find the first that does */
    while (a < b) {
      int m = a + (b - a) / 2;
      if (ellipse_sdf(m + 0.5, py, cx, cy, rx, ry) <= deep) b = m;
      else a = m + 1;
    }
    lo = b;
  }
  if (lo > mid) lo = right;       /* the left half has none: start at the right */
  if (hi < right) hi = mid;       /* the right half has none: end at the left */
  if (hi >= lo) {
    *sx0 = lo;
    *sx1 = hi + 1;
  }
}

/* Use only defined unsigned wraparound. Adjacent pixels, rows or cells
 * receive independent samples without any shared or advancing RNG state. */
static uint32_t texture_hash(int x, int y, uint32_t seed) {
  uint32_t h = seed ^ ((uint32_t)x * 0x9e3779b1u) ^ ((uint32_t)y * 0x85ebca77u);
  h = (h ^ (h >> 16)) * 0x7feb352du;
  h = (h ^ (h >> 15)) * 0x846ca68bu;
  return h ^ (h >> 16);
}

static uint32_t tint(uint32_t fill, int offset) {
  uint32_t out = fill & 0xff000000u;
  for (int shift = 0; shift < 24; shift += 8) {
    int value = (int)(fill >> shift & 255) + offset;
    unsigned clamped = value < 0 ? 0 : value > 255 ? 255 : (unsigned)value;
    out |= clamped << shift;
  }
  return out;
}

/* Floor division keeps bands and segments consistent on both sides of zero. */
static int64_t texture_floor(int64_t value, int unit) {
  return value >= 0 ? value / unit : -1 - (-1 - value) / unit;
}

enum { BRUSH_UNIT = 8192, BRUSH_STEP = 175, BRUSH_JITTER = 125 };

static int64_t brush_boundary(int block, uint32_t seed) {
  int jitter = (int)(texture_hash(block, 0, seed) % (BRUSH_JITTER + 1));
  return ((int64_t)block * BRUSH_STEP + jitter) * BRUSH_UNIT;
}

static int brush_sample(const np_face_texture *texture, int band, int64_t along,
                        int64_t *end) {
  uint32_t seed = texture_hash(band, 0, texture->seed);
  int phase = (int)(seed % BRUSH_STEP) * BRUSH_UNIT;
  along += phase;
  int block = (int)texture_floor(along, BRUSH_STEP * BRUSH_UNIT);
  int64_t boundary = brush_boundary(block, seed);
  if (along < boundary) {
    block--;
    *end = boundary - phase;
  } else {
    *end = brush_boundary(block + 1, seed) - phase;
  }

  uint32_t shade = texture_hash(block, 1, seed);
  int offset = ((int)(shade >> 24) - 128) * texture->strength / 128;
  /* Neighbouring segments use alternate tint levels. Round by one level
   * when needed, with either direction equally likely within the range. */
  if ((((unsigned)offset ^ (unsigned)block) & 1u) != 0) {
    if (offset == -texture->strength || (offset < texture->strength - 1 && (shade & 1)))
      offset++;
    else
      offset--;
  }
  return offset;
}

enum { GRAIN_VARIANTS = 10, GRAIN_MAX_SCALE = 32, GRAIN_STRIP = 256, GRAIN_SCANLINES = 8,
       GRAIN_ROWS = GRAIN_VARIANTS * (2 * GRAIN_MAX_SCALE + 1) };

typedef struct {
  uint8_t first, end;
} grain_span;

typedef struct {
  int stride;
  int centres, remainder; /* extra centres and weight of the last one, in thousandths */
  grain_span spans[GRAIN_ROWS];
  int8_t samples[GRAIN_ROWS * (2 * GRAIN_MAX_SCALE + 1)];
} grain_atlas;

/* Precompute the lit footprints, in integer 1/256 units. The narrow
 * elongated shapes have four orientations. One profile bends along its
 * major axis and keeps the same smoothly fading cross section. */
static void grain_prepare(const np_face_texture *texture, grain_atlas *atlas) {
  static const int axes[4][2] = {{256, 0}, {181, 181}, {0, 256}, {-181, 181}};
  static const int major[4] = {74, 98, 192, 208};
  static const int minor[4] = {74, 88, 55, 65};
  int scale = texture->scale;
  int height = texture->adaptive_height;
  int density = texture->density * (height > 0 && height < 1000 ? height : 1000);
  atlas->centres = (density + 999) / 1000;
  atlas->remainder = density % 1000;
  atlas->stride = 2 * scale + 1;
  int8_t *sample = atlas->samples;
  grain_span *span = atlas->spans;
  for (int variant = 0; variant < GRAIN_VARIANTS; variant++) {
    int profile = variant < 2 ? variant : 2 + (variant - 2) / 4;
    int axis = variant < 2 ? 0 : (variant - 2) % 4;
    int ax = axes[axis][0], ay = axes[axis][1];
    for (int y = -scale; y <= scale; y++, span++) {
      span->first = atlas->stride;
      span->end = 0;
      for (int x = -scale; x <= scale; x++) {
        int u = (ax * x + ay * y) * 256 / (scale * major[profile]);
        int v = (ax * y - ay * x) * 256 / (scale * minor[profile]);
        if (profile == 3)
          v += 40 - u * u * 3 / 1024;
        int relief = 65536 - u * u - v * v;
        int light = ((ax + ay) * u + (ax - ay) * v) / 256;
        int offset = relief > 0 ? light * (relief / 256) * texture->strength / 65536 : 0;
        *sample++ = offset;
        if (offset) {
          int column = x + scale;
          if (!span->end)
            span->first = column;
          span->end = column + 1;
        }
      }
    }
  }
}

/* Cells only index the hash. The legacy pattern has zero to two centres,
 * with extra centres scattered independently. Stamps can cross both cell
 * and repaint boundaries. */
static void stamp_rows(const np_face_texture *texture, const grain_atlas *atlas,
                       int x0, int x1, int y0, int y1, int16_t *offsets) {
  int scale = texture->scale, stride = atlas->stride, width = x1 - x0;
  int top = (int)texture_floor(y0, scale), bottom = (int)texture_floor(y1 - 1, scale);
  int left = (int)texture_floor(x0, scale), right = (int)texture_floor(x1 - 1, scale);
  memset(offsets, 0, (size_t)(y1 - y0) * width * sizeof *offsets);
  for (int gy = top - 1; gy <= bottom + 1; gy++)
    for (int gx = left - 1; gx <= right + 1; gx++) {
      uint32_t hash = texture_hash(gx, gy, texture->seed);
      int count = ((hash & 1) != 0) + ((hash & 2) != 0) + atlas->centres;
      for (int i = 0; i < count; i++) {
        uint32_t spot = i ? texture_hash(gx, gy, texture->seed ^ (0xc2b2ae35u * (unsigned)i)) : hash;
        int cy = gy * scale + (int)((spot >> 10 & 255) * (unsigned)scale >> 8);
        int stamp_top = cy - scale;
        int first_y = stamp_top > y0 ? stamp_top : y0;
        int end_y = stamp_top + stride < y1 ? stamp_top + stride : y1;
        if (first_y >= end_y)
          continue;
        int variant = (int)(spot >> 27);
        /* Three quarters of the marks use the two shorter profiles. */
        variant = variant < 10 ? variant : variant % 2;
        int cx = gx * scale + (int)((spot >> 2 & 255) * (unsigned)scale >> 8);
        int start = cx - scale;
        int stamp_row = variant * stride + first_y - stamp_top;
        for (int y = first_y; y < end_y; y++, stamp_row++) {
          grain_span span = atlas->spans[stamp_row];
          if (!span.end)
            continue;
          int from = start + span.first, to = start + span.end;
          if (from < x0) from = x0;
          if (to > x1) to = x1;
          const int8_t *stamp = atlas->samples + stamp_row * stride;
          int16_t *row = offsets + (size_t)(y - y0) * width;
          if (atlas->remainder && i == count - 1) {
            for (int x = from; x < to; x++) {
              int v = stamp[x - start] * atlas->remainder;
              row[x - x0] += (v + (v < 0 ? -500 : 500)) / 1000;
            }
          } else {
            for (int x = from; x < to; x++)
              row[x - x0] += stamp[x - start];
          }
        }
      }
    }
}

/* Below the dense reference size, sample its grid in face coordinates.
 * Bilinear filtering moves the same marks through fractional pixels.
 * Limit the sampled strip, independently of the size of a repaint. */
static void grain_rows(const np_face_texture *texture, const grain_atlas *atlas,
                       int x0, int x1, int y0, int y1, int16_t *out) {
  int h = texture->adaptive_height;
  x0 -= texture->origin_x;
  x1 -= texture->origin_x;
  y0 -= texture->origin_y;
  y1 -= texture->origin_y;
  if (!h || h >= 500) {
    stamp_rows(texture, atlas, x0, x1, y0, y1, out);
    return;
  }
  int chunk = 1 + (GRAIN_STRIP - 2) * h / 500;
  int area = h * h;
  for (int y = y0; y < y1; y++) {
    int sy = (int)texture_floor(y * 500, h), fy = y * 500 - sy * h;
    for (int left = x0; left < x1; left += chunk) {
      int end = left + chunk < x1 ? left + chunk : x1;
      int first = (int)texture_floor(left * 500, h);
      int last = (int)texture_floor((end - 1) * 500, h) + 2;
      int16_t samples[2 * GRAIN_STRIP];
      stamp_rows(texture, atlas, first, last, sy, sy + 2, samples);
      for (int x = left; x < end; x++) {
        int sx = (int)texture_floor(x * 500, h), fx = x * 500 - sx * h;
        const int16_t *top = samples + (sx - first), *bottom = top + (last - first);
        int a = top[0] * (h - fx) + top[1] * fx;
        int b = bottom[0] * (h - fx) + bottom[1] * fx;
        int value = a * (h - fy) + b * fy;
        *out++ = (value + (value < 0 ? -area / 2 : area / 2)) / area;
      }
    }
  }
}

/* Interpolate with eight fractional bits per axis. Stochastic rounding
 * preserves the sub-channel mean at zoom. The grid spans the uncut shape,
 * including when only a pressed-key tile is being repainted. */
static int grid_coordinate(double position, double origin, double extent, int count) {
  double last = (count - 1) * 256;
  return extent > 0 ? (int)fmin(last, fmax(0, (position - origin) * last / extent)) : 0;
}

static int light_offset(const np_face_texture *t, int gx, int gy, uint32_t hash) {
  int x = gx >> 8, y = gy >> 8;
  int fx = gx & 255, fy = gy & 255;
  const unsigned char *top = t->light + y * t->columns;
  const unsigned char *bottom = y + 1 < t->rows ? top + t->columns : top;
  int next = x + (x + 1 < t->columns);
  int a = top[x] * (256 - fx) + top[next] * fx;
  int b = bottom[x] * (256 - fx) + bottom[next] * fx;
  return ((a * (256 - fy) + b * fy + (int)(hash >> 16)) >> 16) - 128;
}

/* per canvas row, the span [l, r) that the items still to come paint with an
 * opaque fill at full coverage. Such a pixel's final value does not depend on what is under it
 * (blend replaces it), so an earlier item skips it: the result is the same, pixel for pixel. */
typedef struct {
  int top, rows;
  const int *span; /* l, r per row; l >= r: none */
} cover;

/* Row y's covered span within [x0, x1), or *l = *r = x1 when there is none. */
static void covered_span(const cover *o, int y, int x0, int x1, int *l, int *r) {
  *l = *r = x1;
  if (!o || y < o->top || y >= o->top + o->rows)
    return;
  int a = o->span[2 * (y - o->top)], b = o->span[2 * (y - o->top) + 1];
  if (a < x0) a = x0;
  if (b > x1) b = x1;
  if (a < b) {
    *l = a;
    *r = b;
  }
}

/* grain_rows for the pixels of rows [y0, y1) a cover leaves visible: the left part up to the
 * widest covered span's start and the right part from its end. A pixel's grain depends only on
 * the pixel, not on the rectangle asked for, so the visible pixels get the very same values. */
static void grain_visible(const np_face_texture *texture, const grain_atlas *atlas, int x0, int x1,
                          int y0, int y1, int16_t *out, int16_t *scratch, const cover *o) {
  int left_end = x0, right_start = x1;
  for (int y = y0; y < y1; y++) {
    int l, r;
    covered_span(o, y, x0, x1, &l, &r);
    if (l == r) {
      left_end = x1;
      right_start = x1;
      break;
    }
    if (l > left_end) left_end = l;
    if (r < right_start) right_start = r;
  }
  if (!scratch || left_end >= right_start) {
    grain_rows(texture, atlas, x0, x1, y0, y1, out);
    return;
  }
  int width = x1 - x0;
  struct { int from, to; } part[2] = {{x0, left_end}, {right_start, x1}};
  for (int k = 0; k < 2; k++) {
    int w = part[k].to - part[k].from;
    if (w <= 0)
      continue;
    grain_rows(texture, atlas, part[k].from, part[k].to, y0, y1, scratch);
    for (int y = 0; y < y1 - y0; y++)
      memcpy(out + (size_t)y * width + (part[k].from - x0), scratch + (size_t)y * w, (size_t)w * sizeof *out);
  }
}

/* A rect's or an ellipse's interior, for the cover pass: the painter's own rule (shape). Its
 * margins (1.5 pixels, 0.01 for ellipses) leave full coverage either side of the span's ends, so
 * a last-bit difference in the arithmetic (the 32-bit x87 build) cannot claim a pixel the
 * painter does not fill completely. */
typedef struct {
  double hx, hy, cx, cy, r, sw, in, deep;
  bool ellipse, fast_ellipse;
  int x0, y0, x1, y1;
} shape_geometry;

static void shape_setup(const canvas *c, const np_face_draw *d, shape_geometry *g) {
  g->hx = d->w / 2, g->hy = d->h / 2, g->cx = d->x + g->hx, g->cy = d->y + g->hy;
  g->r = d->radius < g->hx ? d->radius : g->hx;
  if (g->r > g->hy) g->r = g->hy;
  if (g->r < 0) g->r = 0;
  g->sw = d->stroke ? d->width : 0;
  g->ellipse = d->kind == NP_FACE_ELLIPSE;
  clip(c, d->x - 1, d->y - 1, d->x + d->w + 1, d->y + d->h + 1, &g->x0, &g->y0, &g->x1, &g->y1);
  /* Interior span where the fill is certainly complete. */
  g->in = (g->r > g->sw ? g->r : g->sw) + 1.5;
  /* Ellipses: pixels at least deep inside, where fill and stroke coverage
   * are both 255 (a large case outline would otherwise cost a distance per
   * canvas pixel). The centre's distance is -min(hx, hy), so it qualifies. */
  g->deep = -(0.5 + g->sw) - 0.01;
  g->fast_ellipse = (g->hx < g->hy ? g->hx : g->hy) > 0.5 + g->sw + 2;
}

/* Row y's interior span [*sx0, *sx1), or x1 twice when it has none. */
static void shape_span(const shape_geometry *g, const np_face_draw *d, int y, int *sx0, int *sx1) {
  double py = y + 0.5;
  *sx0 = *sx1 = g->x1;
  if (!g->ellipse && py >= d->y + g->in && py <= d->y + d->h - g->in) {
    *sx0 = (int)ceil(d->x + g->in);
    *sx1 = (int)floor(d->x + d->w - g->in);
    if (*sx0 < g->x0) *sx0 = g->x0;
    if (*sx1 > g->x1) *sx1 = g->x1;
    if (*sx1 < *sx0) *sx0 = *sx1 = g->x1;
  } else if (g->ellipse && g->fast_ellipse)
    ellipse_span(g->cx, g->cy, g->hx, g->hy, py, g->deep, g->x0, g->x1, sx0, sx1);
}

/* An item whose fill replaces what is under it wherever its coverage is full. */
static bool opaque_fill(const np_face_draw *d) {
  return (d->fill >> 24) == 255 && (!d->gradient || (d->fill2 >> 24) == 255);
}

/* A path supplies its antialiased coverage over a clipped canvas. Rounded
 * rectangles and ellipses compute coverage directly. Both sample the same fill. */
static void shape(const canvas *c, const np_face_draw *d, const unsigned char *mask, const cover *o) {
  double hx = d->w / 2, hy = d->h / 2, cx = d->x + hx, cy = d->y + hy;
  double r = d->radius < hx ? d->radius : hx;
  if (r > hy) r = hy;
  if (r < 0) r = 0;
  double sw = d->stroke ? d->width : 0;
  bool ellipse = d->kind == NP_FACE_ELLIPSE;
  int x0, y0, x1, y1;
  clip(c, d->x - 1, d->y - 1, d->x + d->w + 1, d->y + d->h + 1, &x0, &y0, &x1, &y1);
  /* Interior span where the fill is certainly complete. */
  double in = (r > sw ? r : sw) + 1.5;
  /* Ellipses: pixels at least deep inside, where fill and stroke coverage
   * are both 255 (a large case outline would otherwise cost a distance per
   * canvas pixel). The centre's distance is -min(hx, hy), so it qualifies. */
  double deep = -(0.5 + sw) - 0.01;
  bool fast_ellipse = (hx < hy ? hx : hy) > 0.5 + sw + 2;
  const np_face_texture *texture = &d->texture;
  bool brush = texture->strength && texture->kind == NP_FACE_TEXTURE_BRUSHED;
  bool horizontal_brush = brush && !texture->nx;
  bool sheen = texture->strength && texture->kind == NP_FACE_TEXTURE_SHEEN;
  bool grain = texture->strength && texture->kind == NP_FACE_TEXTURE_GRAIN;
  unsigned sheen_threshold = sheen ? (texture->signed_sheen ? texture->speckles : 32u)
                                      / (unsigned)texture->scale : 0;
  if (x0 >= x1 || y0 >= y1)
    return;
  grain_atlas atlas;
  int16_t *grain_band = NULL;
  int band_top = y0, band_end = y0;
  int16_t *grain_scratch = NULL;
  if (grain) {
    grain_prepare(texture, &atlas);
    /* Batch scanlines to reuse hashed centres. The fixed strip below
     * produces the same samples if allocating the band fails. */
    grain_band = calloc((size_t)(x1 - x0), GRAIN_SCANLINES * sizeof *grain_band);
    if (grain_band && o)
      grain_scratch = malloc((size_t)(x1 - x0) * GRAIN_SCANLINES * sizeof *grain_scratch);
  }
  /* The fixed strip runs from pixel to pixel along the row: no skipping there. */
  const cover *skip = grain && !grain_band ? NULL : o;
  /* A gradient runs down the shape, or (Saturn: "gradient C1 C2 horizontal") across it. */
  double span = d->horizontal ? d->w : d->h;
  for (int y = y0; y < y1; y++) {
    if (!((y - y0) & 31) && stopped(c))
      break;                         /* given up: the pixels are not used */
    double py = y + 0.5;
    uint32_t fill = d->gradient ? lerp(d->fill, d->fill2, span > 0 ? (py - d->y) / span : 0)
                                : d->fill;
    int gy = texture->light ? grid_coordinate(py, d->y, d->h, texture->rows) : 0;
    uint32_t sparkle = sheen ? tint(fill, texture->strength) : 0;
    int brush_pitch = texture->scale * BRUSH_UNIT;
    int brush_band = horizontal_brush ? (int)texture_floor(y, texture->scale) : 0;
    int64_t brush_end = (int64_t)x0 * BRUSH_UNIT;
    int brush_offset = 0;
    uint32_t brushed_fill = fill;
    int16_t grain_strip[GRAIN_STRIP];
    const int16_t *grain_offsets = grain_strip;
    int grain_left = x0, grain_end = x0;
    if (grain_band) {
      if (y == band_end) {
        band_top = y;
        band_end += y1 - y < GRAIN_SCANLINES ? y1 - y : GRAIN_SCANLINES;
        grain_visible(texture, &atlas, x0, x1, band_top, band_end, grain_band, grain_scratch, skip);
      }
      grain_offsets = grain_band + (size_t)(y - band_top) * (x1 - x0);
      grain_end = x1;
    }
    int sx0 = x1, sx1 = x1;
    if (!ellipse && py >= d->y + in && py <= d->y + d->h - in) {
      sx0 = (int)ceil(d->x + in);
      sx1 = (int)floor(d->x + d->w - in);
      if (sx0 < x0) sx0 = x0;
      if (sx1 > x1) sx1 = x1;
      if (sx1 < sx0) sx0 = sx1 = x1;
    } else if (ellipse && fast_ellipse)
      ellipse_span(cx, cy, hx, hy, py, deep, x0, x1, &sx0, &sx1);
    int hide, shown;
    covered_span(skip, y, x0, x1, &hide, &shown);
    for (int x = x0; x < x1; x++) {
      if (x == hide) {   /* painted over opaquely later */
        x = shown - 1;
        continue;
      }
      uint32_t *p = at(c, x, y);
      if (d->gradient && d->horizontal) /* the colour is the column's */
        fill = lerp(d->fill, d->fill2, span > 0 ? (x + 0.5 - d->x) / span : 0);
      uint32_t pixel_fill = fill;
      if (texture->signed_sheen) {
        uint32_t hash = texture_hash(x, y, texture->seed);
        int offset = 0;
        if (texture->light) {
          int gx = grid_coordinate(x + 0.5, d->x, d->w, texture->columns);
          offset = light_offset(texture, gx, gy, hash);
        }
        if ((hash & 255) < sheen_threshold) {
          int magnitude = 1 + (int)(((hash >> 8) & 127) * texture->strength >> 7);
          offset += (hash & 0x8000) ? magnitude : -magnitude;
        }
        pixel_fill = tint(fill, offset);
      } else if (sheen) {
        if ((texture_hash(x, y, texture->seed) & 255) < sheen_threshold)
          pixel_fill = d->gradient && d->horizontal ? tint(fill, texture->strength) : sparkle;
      } else if (horizontal_brush) {
        int64_t along = (2LL * x + 1) * (BRUSH_UNIT / 2);
        if (along >= brush_end) {
          brush_offset = brush_sample(texture, brush_band, along, &brush_end);
          brushed_fill = tint(fill, brush_offset);
        }
        pixel_fill = d->gradient && d->horizontal ? tint(fill, brush_offset) : brushed_fill;
      } else if (brush) {
        int64_t normal = (2LL * x + 1) * texture->nx + (2LL * y + 1) * texture->ny;
        int64_t along = (2LL * x + 1) * texture->ny - (2LL * y + 1) * texture->nx;
        int band = (int)texture_floor(normal, brush_pitch);
        int64_t end;
        pixel_fill = tint(fill, brush_sample(texture, band, along, &end));
      } else if (grain) {
        if (x == grain_end) {
          grain_left = x;
          grain_end += x1 - x < GRAIN_STRIP ? x1 - x : GRAIN_STRIP;
          grain_rows(texture, &atlas, grain_left, grain_end, y, y + 1, grain_strip);
        }
        int offset = grain_offsets[x - grain_left], strength = texture->strength;
        if (offset)
          pixel_fill = tint(fill, offset < -strength ? -strength : offset > strength ? strength : offset);
      }
      if (mask) {
        unsigned cov = mask[(size_t)(y - c->oy) * c->width + x - c->ox];
        if (cov) blend(p, pixel_fill, cov);
        continue;
      }
      if (x >= sx0 && x < sx1) {
        if (pixel_fill)
          blend(p, pixel_fill, 255);
        continue;
      }
      double px = x + 0.5;
      double dist = ellipse ? ellipse_sdf(px, py, cx, cy, hx, hy)
                            : rounded_box_sdf(px, py, cx, cy, hx, hy, r);
      unsigned outer = coverage(dist), inner = sw > 0 ? coverage(dist + sw) : outer;
      if (pixel_fill && inner)
        blend(p, pixel_fill, inner);
      if (sw > 0 && outer > inner)
        blend(p, d->stroke, outer - inner);
    }
  }
  free(grain_band);
  free(grain_scratch);
}

static void line(const canvas *c, const np_face_draw *d) {
  double half = d->width / 2, len2 = d->w * d->w + d->h * d->h;
  int x0, y0, x1, y1;
  clip(c, fmin(d->x, d->x + d->w) - half - 1, fmin(d->y, d->y + d->h) - half - 1,
       fmax(d->x, d->x + d->w) + half + 1, fmax(d->y, d->y + d->h) + half + 1,
       &x0, &y0, &x1, &y1);
  for (int y = y0; y < y1; y++)
    for (int x = x0; x < x1; x++) {
      double px = x + 0.5 - d->x, py = y + 0.5 - d->y;
      double t = len2 > 0 ? (px * d->w + py * d->h) / len2 : 0;
      t = t < 0 ? 0 : t > 1 ? 1 : t;
      double ex = px - t * d->w, ey = py - t * d->h;
      blend(at(c, x, y), d->fill, coverage(sqrt(ex * ex + ey * ey) - half));
    }
}

/* A filled path (traced lettering): stb_truetype's rasterizer, the
 * glyphs' own, with exact-area coverage and nonzero winding. Vertices go in
 * relative to the design box, normally in eighths of a design pixel. */
typedef struct {
  unsigned char *bits; /* coverage over [x0, x0 + w) x [y0, y0 + h), NULL: nothing to draw */
  int x0, y0, w, h;
  double u0, v0, u1, v1;
} path_mask;

static void path_rasterize(const canvas *c, const np_face_draw *d, path_mask *m) {
  memset(m, 0, sizeof *m);
  if (d->path_count < 2)
    return;
  double u0 = 1e30, v0 = 1e30, u1 = -1e30, v1 = -1e30;
  for (int i = 0; i < d->path_count; i++) {
    const np_face_path_vertex *p = &d->path[i];
    double xs[3] = {p->x, p->type >= NP_FACE_PATH_QUAD ? p->cx : p->x, p->type == NP_FACE_PATH_CUBIC ? p->cx1 : p->x};
    double ys[3] = {p->y, p->type >= NP_FACE_PATH_QUAD ? p->cy : p->y, p->type == NP_FACE_PATH_CUBIC ? p->cy1 : p->y};
    for (int k = 0; k < 3; k++) {     /* the controls too: the box holds the curve */
      u0 = fmin(u0, xs[k]); v0 = fmin(v0, ys[k]);
      u1 = fmax(u1, xs[k]); v1 = fmax(v1, ys[k]);
    }
  }
  /* Fit even a full-width path into stbtt_vertex's signed short coordinates. */
  double span = fmax(u1 - u0, v1 - v0);
  double q = span > 4000 ? 32000 / span : 8;
  int x0, y0, x1, y1;
  clip(c, d->px + u0 * d->psx - 1, d->py + v0 * d->psy - 1, d->px + u1 * d->psx + 1,
       d->py + v1 * d->psy + 1, &x0, &y0, &x1, &y1);
  int w = x1 - x0, h = y1 - y0;
  if (w <= 0 || h <= 0)
    return;
  stbtt_vertex *v = malloc((size_t)d->path_count * sizeof *v);
  unsigned char *bits = calloc((size_t)w * h, 1);
  if (v && bits) {
    for (int i = 0; i < d->path_count; i++) {
      const np_face_path_vertex *p = &d->path[i];
      memset(&v[i], 0, sizeof v[i]);
      v[i].type = p->type == NP_FACE_PATH_MOVE ? STBTT_vmove : p->type == NP_FACE_PATH_LINE ? STBTT_vline
                : p->type == NP_FACE_PATH_CUBIC ? STBTT_vcubic : STBTT_vcurve;
      v[i].x = (short)lround((p->x - u0) * q);
      v[i].y = (short)lround((p->y - v0) * q);
      v[i].cx = (short)lround((p->cx - u0) * q);
      v[i].cy = (short)lround((p->cy - v0) * q);
      v[i].cx1 = (short)lround((p->cx1 - u0) * q);
      v[i].cy1 = (short)lround((p->cy1 - v0) * q);
    }
    stbtt__bitmap bm = {w, h, w, bits};
    stbtt_Rasterize(&bm, 0.2f, v, d->path_count, (float)(d->psx / q), (float)(d->psy / q),
                    (float)(d->px + u0 * d->psx), (float)(d->py + v0 * d->psy), x0, y0, 0, NULL);
    *m = (path_mask){bits, x0, y0, w, h, u0, v0, u1, v1};
    bits = NULL;
  }
  free(v);
  free(bits);
}

static void path_fill(const canvas *c, const np_face_draw *d, const path_mask *m, const cover *o) {
  if (!m->bits)
    return;
  int x0 = m->x0, y0 = m->y0, w = m->w, h = m->h;
#ifdef NP_FACE_ALPHA_SURROUND
  if (d->fill == NP_FACE_CUTOUT) {
    for (int y = 0; y < h; y++) {
      if (!(y & 31) && stopped(c))
        break;
      for (int x = 0; x < w; x++) {
        unsigned amount = m->bits[(size_t)y * w + x];
        if (!amount) continue;
        uint32_t *pixel = at(c, x0 + x, y0 + y), result = 0;
        for (int shift = 0; shift < 32; shift += 8)
          result |= (((*pixel >> shift & 255) * (255 - amount) + 127) / 255) << shift;
        *pixel = result;
      }
    }
    return;
  }
#endif
  if (d->texture.kind) {
    canvas tile = {at(c, x0, y0), w, h, x0, y0, c->stride, c->stop};
    np_face_draw fill = *d;
    fill.x = x0; fill.y = y0; fill.w = w; fill.h = h;
    if (fill.texture.light) {
      fill.x = d->px + m->u0 * d->psx; fill.w = (m->u1 - m->u0) * d->psx;
      fill.y = d->py + m->v0 * d->psy; fill.h = (m->v1 - m->v0) * d->psy;
    }
    shape(&tile, &fill, m->bits, o);
  } else {
    for (int y = 0; y < h; y++) {
      int hide, shown;
      covered_span(o, y0 + y, x0, x0 + w, &hide, &shown);
      for (int x = 0; x < w; x++) {
        if (x0 + x == hide) {
          x = shown - x0 - 1;
          continue;
        }
        if (m->bits[(size_t)y * w + x])
          blend(at(c, x0 + x, y0 + y), d->fill, m->bits[(size_t)y * w + x]);
      }
    }
  }
}

static void path(const canvas *c, const np_face_draw *d) {
  path_mask m;
  path_rasterize(c, d, &m);
  path_fill(c, d, &m, NULL);
  free(m.bits);
}

/* ---- text ------------------------------------------------------------ */

typedef struct {
  stbtt_fontinfo info;
  int cap; /* cap height in font units (height of 'H') */
} font;

#include "face_font_validate.h"

/* The face owns immutable font bytes after np_face_fonts_valid succeeds. */
static bool open_validated_font(font *f, const unsigned char *data) {
  if (!data || !stbtt_InitFont(&f->info, data, stbtt_GetFontOffsetForIndex(data, 0)))
    return false;
  int x0, y0, x1, y1;
  f->cap = stbtt_GetCodepointBox(&f->info, 'H', &x0, &y0, &x1, &y1) ? y1 : 0;
  return f->cap > 0;
}

static bool font_open(font *f, const unsigned char *data, size_t size) {
  return font_valid(data, size) && open_validated_font(f, data);
}

/* Decode one UTF-8 code point; malformed bytes yield U+FFFD and advance. */
static unsigned next_cp(const unsigned char **s) {
  const unsigned char *p = *s;
  unsigned c = *p++;
  int extra = c < 0x80 ? 0 : (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : (c & 0xf8) == 0xf0 ? 3 : -1;
  if (extra < 0) { *s = p; return 0xfffd; }
  c &= extra ? 0x3f >> extra : 0x7f;
  for (int i = 0; i < extra; i++) {
    if ((*p & 0xc0) != 0x80) { *s = p; return 0xfffd; }
    c = c << 6 | (*p++ & 0x3f);
  }
  *s = p;
  return c;
}

/* Glyphs drawn as compositions. DejaVu's U+2277 GREATER-THAN OR LESS-THAN
 * overlaps its two chevrons and reads as >= at legend sizes; HP prints the
 * exchange symbol as '>' stacked above '<' (HP-15C Owner's Handbook keyboard
 * figure), so it is drawn that way: two glyphs at 62 % size, one above the
 * other, centred on the cap height. */
#define COMPOSED_SCALE 0.62
static bool composed(unsigned cp, int parts[2]) {
  if (cp != 0x2277)
    return false;
  parts[0] = '>';
  parts[1] = '<';
  return true;
}

static double advance(const font *f, unsigned cp, double scale, int *glyph) {
  int parts[2], adv, lsb;
  if (composed(cp, parts)) {
    double w = 0;
    for (int i = 0; i < 2; i++) {
      stbtt_GetCodepointHMetrics(&f->info, parts[i], &adv, &lsb);
      if (adv * scale * COMPOSED_SCALE > w)
        w = adv * scale * COMPOSED_SCALE;
    }
    *glyph = 0; /* no kerning across a composition */
    return w;
  }
  *glyph = stbtt_FindGlyphIndex(&f->info, (int)cp);
  stbtt_GetGlyphHMetrics(&f->info, *glyph, &adv, &lsb);
  return adv * scale;
}

static double text_width(const font *f, double scale, const char *text) {
  const unsigned char *s = (const unsigned char *)text;
  double w = 0;
  int prev = 0, g;
  while (*s) {
    double adv = advance(f, next_cp(&s), scale, &g);
    if (prev && g)
      w += stbtt_GetGlyphKernAdvance(&f->info, prev, g) * scale;
    w += adv;
    prev = g;
  }
  return w;
}

#ifdef FACE_EDITOR_TRACE
#include "trace.inc"
#endif

typedef struct {
#ifdef FACE_EDITOR_TRACE
  SvgBuffer *svg;
#endif
  unsigned char stack[64 * 64], *bitmap;
  size_t size;
  uint16_t acc_stack[24 * 24], *acc; /* glyph_small's box-filter sums */
  size_t acc_size;
} glyph_buffer;

static bool grow(void **p, size_t *have, size_t need, size_t elem, void *stack) {
  if (need <= *have)
    return true;
  void *bigger = *p == stack ? malloc(need * elem) : realloc(*p, need * elem);
  if (!bigger)
    return false;
  *p = bigger;
  *have = need;
  return true;
}

/* Small text: stb_truetype's direct rasterization of glyphs a few pixels
 * tall shifts their ink measurably (an 8 px bold "10C" measured 4.3 % wider
 * for its height than its outline). Below SMALL_TEXT px (the drawn size) a
 * glyph is rasterized at SUPERSAMPLE times the scale, at the same sub-pixel
 * origin, and each pixel takes the mean of its SUPERSAMPLE^2 samples: area
 * coverage. Larger text and every shape keep the direct path. */
#define SMALL_TEXT 16.0
#define SUPERSAMPLE 4
/* Whether the pixels [x0, x1) x [y0, y1) meet the canvas. */
static bool box_meets(const canvas *c, int x0, int y0, int x1, int y1) {
  return x1 > c->ox && y1 > c->oy && x0 < c->ox + c->width && y0 < c->oy + c->height;
}
static int floor_div(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static bool glyph_small(const canvas *c, const font *f, glyph_buffer *buf, int g, float sx, float sy,
                        double pen, double baseline, uint32_t colour) {
  const int k = SUPERSAMPLE;
  double P = pen * k, B = baseline * k;
  int ix = (int)floor(P), iy = (int)floor(B), bx0, by0, bx1, by1;
  float fx = (float)(P - ix), fy = (float)(B - iy), bx = sx * k, by = sy * k;
  stbtt_GetGlyphBitmapBoxSubpixel(&f->info, g, bx, by, fx, fy, &bx0, &by0, &bx1, &by1);
  int w = bx1 - bx0, h = by1 - by0;
  if (w <= 0 || h <= 0 || w > 4096 || h > 4096)
    return true;
  /* a glyph wholly outside the canvas (a switch's or a key's box) draws
     nothing there; do not rasterize it. One pixel of margin either side. */
  if (!box_meets(c, floor_div(ix + bx0, k) - 1, floor_div(iy + by0, k) - 1,
                 floor_div(ix + bx1, k) + 2, floor_div(iy + by1, k) + 2))
    return true;
  if (!grow((void **)&buf->bitmap, &buf->size, (size_t)w * h, 1, buf->stack))
    return false;
  stbtt_MakeGlyphBitmapSubpixel(&f->info, buf->bitmap, w, h, w, bx, by, fx, fy, g);
  /* Sample (x, y) of the bitmap is at k-space (ix + bx0 + x, iy + by0 + y). */
  int X0 = ix + bx0, Y0 = iy + by0, px0 = floor_div(X0, k), py0 = floor_div(Y0, k);
  int ox = X0 - px0 * k, oy = Y0 - py0 * k, aw = (ox + w + k - 1) / k, ah = (oy + h + k - 1) / k;
  if (!grow((void **)&buf->acc, &buf->acc_size, (size_t)aw * ah, sizeof *buf->acc, buf->acc_stack))
    return false;
  memset(buf->acc, 0, (size_t)aw * ah * sizeof *buf->acc);
  for (int y = 0; y < h; y++) {
    const unsigned char *row = buf->bitmap + (size_t)y * w;
    uint16_t *acc = buf->acc + (size_t)((oy + y) / k) * aw;
    for (int x = 0; x < w; x++)
      acc[(ox + x) / k] += row[x];
  }
  for (int y = 0; y < ah; y++) {
    int py = py0 + y;
    if (py < c->oy || py >= c->oy + c->height) continue;
    for (int x = 0; x < aw; x++) {
      int px = px0 + x;
      unsigned cov = (buf->acc[(size_t)y * aw + x] + k * k / 2) / (k * k);
      if (inside(c, px, py) && cov)
        blend(at(c, px, py), colour, cov);
    }
  }
  return true;
}

/* Draw glyph g with its origin at (pen, baseline), sub-pixel exact. */
static bool glyph(const canvas *c, const font *f, glyph_buffer *buf, int g, float sx, float sy,
                  double pen, double baseline, uint32_t colour) {
  int ix = (int)floor(pen), iy = (int)floor(baseline), bx0, by0, bx1, by1;
  float fx = (float)(pen - ix), fy = (float)(baseline - iy);
  stbtt_GetGlyphBitmapBoxSubpixel(&f->info, g, sx, sy, fx, fy, &bx0, &by0, &bx1, &by1);
  int x0 = bx0 > c->ox - ix ? bx0 : c->ox - ix;
  int y0 = by0 > c->oy - iy ? by0 : c->oy - iy;
  int x1 = bx1 < c->ox + c->width - ix ? bx1 : c->ox + c->width - ix;
  int y1 = by1 < c->oy + c->height - iy ? by1 : c->oy + c->height - iy;
  int w = x1 - x0, h = y1 - y0;
  if (w <= 0 || h <= 0)
    return true;
  int full_w = bx1 - bx0, full_h = by1 - by0;
  /* Preserve the reference glyph's subpixel coverage when its bitmap is
   * bounded. For unusually large glyphs, rasterize only the visible window. */
  int stride = w, off = 0;
  if (full_w <= 4096 && full_h <= 4096) {
    stride = full_w;
    off = (y0 - by0) * full_w + x0 - bx0;
    if (!grow((void **)&buf->bitmap, &buf->size, (size_t)full_w * full_h, 1, buf->stack))
      return false;
    stbtt_MakeGlyphBitmapSubpixel(&f->info, buf->bitmap, full_w, full_h, full_w, sx, sy, fx, fy, g);
  } else {
    if (!grow((void **)&buf->bitmap, &buf->size, (size_t)w * h, 1, buf->stack))
      return false;
    stbtt_vertex *vertices = NULL;
    int count = stbtt_GetGlyphShape(&f->info, g, &vertices);
    stbtt__bitmap bits = {w, h, w, buf->bitmap};
    memset(buf->bitmap, 0, (size_t)w * h);
    stbtt_Rasterize(&bits, 0.35f, vertices, count, sx, sy, fx, fy, x0, y0, 1, f->info.userdata);
    stbtt_FreeShape(&f->info, vertices);
  }
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      unsigned char coverage = buf->bitmap[off + y * stride + x];
      if (coverage)
        blend(at(c, ix + x0 + x, iy + y0 + y), colour, coverage);
    }
  return true;
}

/* Glyph bitmaps are made per draw: faces carry a few hundred glyphs and
 * stb rasterizes small glyphs in microseconds. */
#ifdef FACE_EDITOR_TRACE
#include "svg_glyph.inc"
#endif
static bool text_output(const canvas *c, const font *f, const np_face_draw *d, uint32_t colour, void *output) {
  float scale = stbtt_ScaleForMappingEmToPixels(&f->info, (float)d->size);
  float sy = d->yscale ? (float)(scale * d->yscale) : scale;
  double pen = d->x - text_width(f, scale, d->text) *
                          (d->align == NP_FACE_ALIGN_CENTER ? 0.5 : d->align == NP_FACE_ALIGN_RIGHT ? 1 : 0);
  double baseline = d->baseline ? d->y : d->y + f->cap * sy / 2;
  const unsigned char *s = (const unsigned char *)d->text;
  glyph_buffer buf;
  buf.bitmap = buf.stack;
  buf.size = sizeof buf.stack;
  buf.acc = buf.acc_stack;
  buf.acc_size = sizeof buf.acc_stack / sizeof buf.acc_stack[0];
  bool (*draw)(const canvas *, const font *, glyph_buffer *, int, float, float, double, double, uint32_t) =
      d->size < SMALL_TEXT ? glyph_small : glyph;
#ifdef FACE_EDITOR_TRACE
  buf.svg = output;
  if (output) draw = svg_glyph;
#else
  (void)output;
#endif
  int prev = 0, g;
  bool ok = true;
  while (ok && *s) {
    unsigned cp = next_cp(&s);
    int parts[2];
    double adv = advance(f, cp, scale, &g);
    if (prev && g)
      pen += stbtt_GetGlyphKernAdvance(&f->info, prev, g) * scale;
    if (composed(cp, parts)) {
      float sub = (float)(scale * COMPOSED_SCALE);
      float sub_y = (float)(sy * COMPOSED_SCALE);
      for (int i = 0; i < 2 && ok; i++) {
        int pg = stbtt_FindGlyphIndex(&f->info, parts[i]), x0, y0, x1, y1, pa, pl;
        stbtt_GetGlyphBox(&f->info, pg, &x0, &y0, &x1, &y1);
        stbtt_GetGlyphHMetrics(&f->info, pg, &pa, &pl);
        /* centre each part horizontally in the advance; '>' centred at 3/4
         * of the cap height, '<' at 1/4 (font y grows upwards) */
        double cx = pen + adv / 2 - (x0 + x1) / 2.0 * sub;
        double target = f->cap * sy * (i == 0 ? 0.75 : 0.25);
        double cy = baseline - target + (y0 + y1) / 2.0 * sub_y;
        ok = draw(c, f, &buf, pg, sub, sub_y, cx, cy, colour);
      }
    } else
      ok = draw(c, f, &buf, g, scale, sy, pen, baseline, colour);
    pen += adv;
    prev = g;
  }
  if (buf.bitmap != buf.stack)
    free(buf.bitmap);
  if (buf.acc != buf.acc_stack)
    free(buf.acc);
  return ok;
}

static bool text(const canvas *c, const font *f, const np_face_draw *d, uint32_t colour) {
  return text_output(c,f,d,colour,NULL);
}
#ifdef FACE_EDITOR_TRACE
bool np_face_svg_text(const np_face *face, const np_face_draw *d, SvgBuffer *out) {
  size_t size = 0;
  const unsigned char *data = np_face_font_data(face,d->bold,&size);
  font f;
  return font_open(&f,data,size) && text_output(NULL,&f,d,d->fill,out);
}
#endif


/* One font per weight (native/face.h; a missing weight is regular's). */
static bool fonts_open(const np_face *face, font fonts[NP_FACE_WEIGHTS]) {
  memset(fonts, 0, sizeof *fonts * NP_FACE_WEIGHTS);
  if (!np_face_font_data(face, NP_FACE_REGULAR, NULL))
    return true;
  for (int w = 0; w < NP_FACE_WEIGHTS; w++) {
    const unsigned char *data = np_face_font_data(face, w, NULL);
    if (!open_validated_font(&fonts[w], data))
      return false;
  }
  return true;
}

/* The advance width of a text in the face's regular font at a size (design pixels);
 * 0 when the font is unusable. */
double np_face_text_width(const np_face *face, const char *text, double size) {
  font fonts[NP_FACE_WEIGHTS];
  if (!fonts_open(face, fonts) || !text)
    return 0;
  return text_width(&fonts[0], stbtt_ScaleForMappingEmToPixels(&fonts[0].info, (float)size), text);
}

double np_face_draw_text_width(const np_face *face, const np_face_draw *draw) {
  font fonts[NP_FACE_WEIGHTS];
  if (!draw->text || !fonts_open(face, fonts))
    return 0;
  const font *f = &fonts[draw->bold];
  return text_width(f, stbtt_ScaleForMappingEmToPixels(&f->info, (float)draw->size), draw->text);
}

/* One character's outline in the face's font of a weight, its capitals cap pixels high, its ink's
 * left edge at x and its baseline at y, as path vertices (out may be NULL to count them); returns
 * how many, 0 for a blank or an unusable font, and the ink's width in *width. */
size_t np_face_glyph_outline(const np_face *face, int weight, const char *glyph, double cap, double x, double y,
                             np_face_path_vertex *out, size_t max, double *width) {
  font fonts[NP_FACE_WEIGHTS];
  *width = 0;
  if (!glyph || !*glyph || weight < 0 || weight >= NP_FACE_WEIGHTS || !fonts_open(face, fonts))
    return 0;
  const font *f = &fonts[weight];
  const unsigned char *s = (const unsigned char *)glyph;
  int g = stbtt_FindGlyphIndex(&f->info, (int)next_cp(&s)), x0, y0, x1, y1;
  if (!g || !stbtt_GetGlyphBox(&f->info, g, &x0, &y0, &x1, &y1) || x1 <= x0)
    return 0;
  double k = cap / f->cap;
  stbtt_vertex *v = NULL;
  int n = stbtt_GetGlyphShape(&f->info, g, &v);
  size_t count = 0;
  for (int i = 0; i < n; i++) {
    if (out && count < max) {
      np_face_path_vertex *o = &out[count];
      memset(o, 0, sizeof *o);
      o->type = v[i].type == STBTT_vmove ? NP_FACE_PATH_MOVE : v[i].type == STBTT_vline ? NP_FACE_PATH_LINE
              : v[i].type == STBTT_vcurve ? NP_FACE_PATH_QUAD : NP_FACE_PATH_CUBIC;
      o->x = x + (v[i].x - x0) * k; o->y = y - v[i].y * k;
      o->cx = x + (v[i].cx - x0) * k; o->cy = y - v[i].cy * k;
      o->cx1 = x + (v[i].cx1 - x0) * k; o->cy1 = y - v[i].cy1 * k;
    }
    count++;
  }
  stbtt_FreeShape(&f->info, v);
  *width = (x1 - x0) * k;
  return count;
}

/* The ink box (x0, y0, x1, y1) of text items as text() draws them, from the glyphs' boxes
 * (a composed glyph's advance and the capitals' height): boxes holds 4 per item. */
bool np_face_text_inks(const np_face *face, const np_face_draw *const *items, size_t count, double *boxes) {
  font fonts[NP_FACE_WEIGHTS], own;
  const unsigned char *opened = NULL;
  if (!fonts_open(face, fonts))
    return false;
  for (size_t i = 0; i < count; i++) {
    const np_face_draw *d = items[i];
    double *box = boxes + 4 * i;
    box[0] = box[1] = HUGE_VAL;
    box[2] = box[3] = -HUGE_VAL;
    if (d->kind != NP_FACE_TEXT || !d->text || d->bold < 0 || d->bold >= NP_FACE_WEIGHTS)
      return false;
    const font *f = &fonts[d->bold];
    if (d->font) {                   /* its own font, as np_face_paint draws it */
      if (d->font != opened && !open_validated_font(&own, d->font))
        return false;
      opened = d->font;
      f = &own;
    }
    float scale = stbtt_ScaleForMappingEmToPixels(&f->info, (float)d->size);
    float sy = d->yscale ? (float)(scale * d->yscale) : scale;
    double pen = d->x - text_width(f, scale, d->text) *
                            (d->align == NP_FACE_ALIGN_CENTER ? 0.5 : d->align == NP_FACE_ALIGN_RIGHT ? 1 : 0);
    double baseline = d->baseline ? d->y : d->y + f->cap * sy / 2;
    const unsigned char *s = (const unsigned char *)d->text;
    int prev = 0, g;
    while (*s) {
      unsigned cp = next_cp(&s);
      int parts[2], x0, y0, x1, y1;
      double adv = advance(f, cp, scale, &g);
      if (prev && g)
        pen += stbtt_GetGlyphKernAdvance(&f->info, prev, g) * scale;
      if (composed(cp, parts)) {
        box[0] = fmin(box[0], pen); box[2] = fmax(box[2], pen + adv);
        box[1] = fmin(box[1], baseline - f->cap * sy); box[3] = fmax(box[3], baseline);
      } else if (g && stbtt_GetGlyphBox(&f->info, g, &x0, &y0, &x1, &y1) && x1 > x0) {
        box[0] = fmin(box[0], pen + x0 * scale); box[2] = fmax(box[2], pen + x1 * scale);
        box[1] = fmin(box[1], baseline - y1 * sy); box[3] = fmax(box[3], baseline - y0 * sy);
      }
      pen += adv;
      prev = g;
    }
    if (box[0] > box[2]) {               /* no ink: a point at the anchor */
      box[0] = box[2] = d->x;
      box[1] = box[3] = d->y;
      continue;
    }
    /* The glyph boxes hold the ink; painted 4 times as large, its pixels at least half covered
       are the ink (a composed glyph's box is its whole advance). */
    enum { SS = 4 };
    double pad = 2 + d->size / 4;
    double ox = floor(box[0] - pad), oy = floor(box[1] - pad);
    int w = (int)ceil((box[2] + pad - ox) * SS), h = (int)ceil((box[3] + pad - oy) * SS);
    if (w < 1 || h < 1 || (double)w * h > 16e6)
      continue;
    uint32_t *px = malloc((size_t)w * h * 4);
    if (!px)
      continue;
    np_face_draw big = *d;
    big.x = (d->x - ox) * SS;
    big.y = (d->y - oy) * SS;
    big.size = d->size * SS;
    canvas c = {px, w, h, 0, 0, w};
    for (size_t p = 0; p < (size_t)w * h; p++)
      px[p] = 0xff000000u;
    big.fill = 0xffffffffu;
    if (text(&c, f, &big, big.fill)) {
      int x0 = w, y0 = h, x1 = -1, y1 = -1;
      for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
          if (((px[(size_t)y * w + x] >> 16) & 0xff) >= 128) {
            x0 = x < x0 ? x : x0; x1 = x > x1 ? x : x1;
            y0 = y < y0 ? y : y0; y1 = y > y1 ? y : y1;
          }
      if (x1 >= x0) {
        box[0] = ox + x0 / (double)SS; box[2] = ox + (x1 + 1) / (double)SS;
        box[1] = oy + y0 / (double)SS; box[3] = oy + (y1 + 1) / (double)SS;
      }
    }
    free(px);
  }
  return true;
}

/* ---- entry points ---------------------------------------------------- */

/* Every character of text t is in font f (a composed character: both its parts). */
static bool glyphs_present(const font *f, const char *t, char *error, size_t error_size) {
  for (const unsigned char *s = (const unsigned char *)t; *s;) {
    unsigned cp = next_cp(&s);
    int parts[2];
    bool present = composed(cp, parts)
                       ? stbtt_FindGlyphIndex(&f->info, parts[0]) && stbtt_FindGlyphIndex(&f->info, parts[1])
                       : stbtt_FindGlyphIndex(&f->info, (int)cp) != 0;
    if (cp == 0xfffd || !present) {
      snprintf(error, error_size, "font has no glyph for U+%04X (or the text is not UTF-8)", cp);
      return false;
    }
  }
  return true;
}

/* Name every character the face's fonts lack, so that one new subset can supply them all. Text that is not UTF-8 keeps the
 * message already in error. */
static void list_missing_glyphs(const np_face *face, const font fonts[NP_FACE_WEIGHTS],
                                char *error, size_t error_size) {
  unsigned missing[64];
  size_t count = 0;
  bool more = false;
  const char *t;
  int bold;
  for (size_t i = 0; (t = np_face_text(face, i, &bold)); i++)
    for (const unsigned char *s = (const unsigned char *)t; *s;) {
      unsigned cp = next_cp(&s);
      int parts[2];
      bool present = composed(cp, parts)
                         ? stbtt_FindGlyphIndex(&fonts[bold].info, parts[0]) &&
                               stbtt_FindGlyphIndex(&fonts[bold].info, parts[1])
                         : stbtt_FindGlyphIndex(&fonts[bold].info, (int)cp) != 0;
      if (cp == 0xfffd)
        return;
      if (!present) {
        size_t j = 0;
        while (j < count && missing[j] != cp)
          j++;
        if (j == count) {
          if (count < sizeof missing / sizeof *missing)
            missing[count++] = cp;
          else
            more = true;
        }
      }
    }
  if (!count || !error_size)
    return;
  snprintf(error, error_size, "Font is missing these characters:");
  size_t used = strlen(error);
  for (size_t i = 0; i < count && used + 12 < error_size; i++) {
    snprintf(error + used, error_size - used, " U+%04X", missing[i]);
    used += strlen(error + used);
  }
  if (more && used + 5 < error_size)
    snprintf(error + used, error_size - used, " ...");
}

bool np_face_fonts_valid(const np_face *face, char *error, size_t error_size) {
  font fonts[NP_FACE_WEIGHTS];
  const unsigned char *checked[NP_FACE_WEIGHTS] = {0};
  for (int w = 0; w < NP_FACE_WEIGHTS; w++) {
    size_t size;
    checked[w] = np_face_font_data(face, w, &size);
    bool duplicate = false;
    for (int i = 0; i < w; i++)
      duplicate |= checked[i] == checked[w];
    if (!duplicate && !font_valid(checked[w], size)) {
      snprintf(error, error_size, "invalid font structure in %s weight",
               w == 0 ? "regular" : w == 1 ? "bold" : "medium");
      return false;
    }
  }
  if (!fonts_open(face, fonts)) {
    snprintf(error, error_size, "font file is not a usable TrueType font");
    return false;
  }
  const char *t;
  int bold;
  for (size_t i = 0; (t = np_face_text(face, i, &bold)); i++)
    if (!glyphs_present(&fonts[bold], t, error, error_size)) {
      list_missing_glyphs(face, fonts, error, error_size);
      return false;
    }
  return true;
}

bool np_face_layout_glyphs_valid(const np_face *face, const np_face_layout *layout, char *error, size_t error_size) {
  font fonts[NP_FACE_WEIGHTS], own;
  if (!fonts_open(face, fonts)) {
    snprintf(error, error_size, "font file is not a usable TrueType font");
    return false;
  }
  for (size_t i = 0; i < layout->draw_count; i++) {
    const np_face_draw *d = &layout->draw[i];
    if (d->kind != NP_FACE_TEXT || !d->text || d->bold < 0 || d->bold >= NP_FACE_WEIGHTS)
      continue;
    const font *use = &fonts[d->bold];
    if (d->font) {   /* its own font (np_face_apply_guise), as np_face_paint draws it */
      if (!open_validated_font(&own, d->font)) {
        snprintf(error, error_size, "item %zu (\"%s\"): its own font is not a usable TrueType font", i, d->text);
        return false;
      }
      use = &own;
    }
    if (!glyphs_present(use, d->text, error, error_size)) {
      size_t used = strlen(error);
      snprintf(error + used, error_size - used, " in item %zu (\"%s\")", i, d->text);
      return false;
    }
  }
  return true;
}

/* Paint the items into canvas c (all of it, a switch's box or a key's box),
 * each switch at positions[N], and (Saturn) with key *pressed down: an item
 * of a "when key CODE STATE" line is drawn only while that key is pressed
 * (STATE 1) or is not (0). */
static bool band_item(const np_face_layout *L, size_t i, const int positions[NP_FACE_MAX_SWITCHES],
                      const int *pressed, double dx, double dy, np_face_draw *out) {
  np_face_draw d = L->draw[i];
  if (d.when && (d.when > NP_FACE_MAX_SWITCHES || positions[d.when - 1] != d.when_position))
    return false;
  if ((d.tag == NP_FACE_TAG_OVERLAY_UP && L->overlay_shown) ||
      (d.tag == NP_FACE_TAG_OVERLAY_DOWN && !L->overlay_shown))
    return false;
  if (d.when_key && ((pressed && *pressed == d.key) == (d.key_state == 0)))
    return false;
  d.x -= dx; d.y -= dy;
  d.px -= dx; d.py -= dy;
  *out = d;
  return true;
}

/* Grow row y's covered span with [l, r): their union when they meet, else the wider. */
static void cover_add(int *span, int l, int r) {
  if (l >= r)
    return;
  int a = span[0], b = span[1];
  if (a >= b || r - l > b - a) {
    if (a < b && l <= b && r >= a) {
      span[0] = l < a ? l : a;
      span[1] = r > b ? r : b;
    } else {
      span[0] = l;
      span[1] = r;
    }
  } else if (l <= b && r >= a) {
    span[0] = l < a ? l : a;
    span[1] = r > b ? r : b;
  }
}

/* The cover pass: from the last item back, each item gets the spans the items
 * after it fill opaquely (shared until one of them adds to it), and the path masks it rasterizes
 * are kept for the paint. NULL spans on allocation failure: everything is painted. */
typedef struct {
  const int **spans;  /* per item: 2 ints per canvas row, or NULL */
  path_mask *masks;   /* per item */
  int **owned;
  size_t owned_count;
} cover_pass;

static void cover_pass_free(cover_pass *p, size_t n) {
  for (size_t i = 0; p->masks && i < n; i++)
    free(p->masks[i].bits);
  for (size_t i = 0; i < p->owned_count; i++)
    free(p->owned[i]);
  free(p->owned);
  free(p->masks);
  free(p->spans);
  memset(p, 0, sizeof *p);
}

static void cover_pass_build(const np_face_layout *L, const int positions[NP_FACE_MAX_SWITCHES],
                             const int *pressed, const canvas *c, double dx, double dy, cover_pass *p) {
  size_t n = L->draw_count, rows = (size_t)c->height;
  memset(p, 0, sizeof *p);
  p->spans = calloc(n ? n : 1, sizeof *p->spans);
  p->masks = calloc(n ? n : 1, sizeof *p->masks);
  p->owned = calloc(n + 1, sizeof *p->owned);
  int *current = calloc(2 * rows ? 2 * rows : 2, sizeof *current);
  if (!p->spans || !p->masks || !p->owned || !current) {
    free(current);
    cover_pass_free(p, n);
    return;
  }
  p->owned[p->owned_count++] = current;
  bool shared = false, any = false;
  for (size_t i = n; i-- > 0 && !stopped(c);) {   /* stopped: the paint gives up next */
    np_face_draw d;
    if (!band_item(L, i, positions, pressed, dx, dy, &d))
      continue;
    p->spans[i] = any ? current : NULL;
    if (any)
      shared = true;
    bool shape_item = d.kind == NP_FACE_RECT || d.kind == NP_FACE_ELLIPSE;
    if (d.kind == NP_FACE_PATH)
      path_rasterize(c, &d, &p->masks[i]);
    if (!opaque_fill(&d) || !(shape_item || (d.kind == NP_FACE_PATH && p->masks[i].bits)))
      continue;
    if (shared) {  /* the later items' spans stay as the earlier items saw them */
      int *copy = malloc(2 * rows * sizeof *copy);
      if (!copy)
        continue;
      memcpy(copy, current, 2 * rows * sizeof *copy);
      p->owned[p->owned_count++] = current = copy;
      shared = false;
    }
    if (shape_item) {
      shape_geometry g;
      shape_setup(c, &d, &g);
      for (int y = g.y0; y < g.y1; y++) {
        int l, r;
        shape_span(&g, &d, y, &l, &r);
        cover_add(current + 2 * (y - c->oy), l, r);
      }
    } else {
      const path_mask *m = &p->masks[i];
      for (int y = 0; y < m->h; y++) {   /* the row's longest run of full coverage */
        const unsigned char *row = m->bits + (size_t)y * m->w;
        int best_l = 0, best_r = 0;
        for (int x = 0; x < m->w;) {
          if (row[x] != 255) {
            x++;
            continue;
          }
          int start = x;
          while (x < m->w && row[x] == 255)
            x++;
          if (x - start > best_r - best_l) {
            best_l = start;
            best_r = x;
          }
        }
        cover_add(current + 2 * (m->y0 + y - c->oy), m->x0 + best_l, m->x0 + best_r);
      }
    }
    any = true;
  }
}

/* Paint the items into canvas c (all of it, a switch's box or a key's box),
 * each switch at positions[N], and (Saturn) with key *pressed down: an item
 * of a "when key CODE STATE" line is drawn only while that key is pressed
 * (STATE 1) or is not (0). An item skips the pixels the items after it paint over
 * opaquely (cover_pass). */
static bool paint_band(const font fonts[NP_FACE_WEIGHTS], const np_face_layout *L,
                        const int positions[NP_FACE_MAX_SWITCHES], const int *pressed,
                        const canvas *c, double dx, double dy) {
  font own;                          /* a text's own font (np_face_apply_guise) */
  const unsigned char *opened = NULL;
  cover_pass pass;
  cover_pass_build(L, positions, pressed, c, dx, dy, &pass);
  bool ok = true;
  for (size_t i = 0; ok && i < L->draw_count; i++) {
    if (stopped(c)) {
      ok = false;
      break;
    }
    np_face_draw d;
    if (!band_item(L, i, positions, pressed, dx, dy, &d))
      continue;
    cover o = {c->oy, c->height, pass.spans ? pass.spans[i] : NULL};
    const cover *skip = o.span ? &o : NULL;
    if (d.kind == NP_FACE_RECT || d.kind == NP_FACE_ELLIPSE)
      shape(c, &d, NULL, skip);
    else if (d.kind == NP_FACE_LINE)
      line(c, &d);
    else if (d.kind == NP_FACE_PATH) {
      if (pass.masks)
        path_fill(c, &d, &pass.masks[i], skip);
      else
        path(c, &d);
    } else if (d.kind == NP_FACE_TEXT) {
      const font *use = &fonts[d.bold];
      if (d.font) {              /* its own font (np_face_apply_guise) */
        if (d.font != opened && !open_validated_font(&own, d.font)) {
          ok = false;
          continue;
        }
        opened = d.font;
        use = &own;
      }
      if (!text(c, use, &d, d.fill))
        ok = false;
    }
  }
  cover_pass_free(&pass, L->draw_count);
  return ok;
}

/* Keep the original curves and gradient samples on either side of the
 * removed bands. Each pass writes only its disjoint part of this canvas,
 * including when the canvas is a pressed-key tile. */
static bool paint_items(const font fonts[NP_FACE_WEIGHTS], const np_face_layout *L,
                        const int positions[NP_FACE_MAX_SWITCHES], const int *pressed,
                        const canvas *c) {
#ifdef NP_FACE_WIN32_DISPATCH
  extern __typeof__(paint_items) np_paint_items_sse2;
  if (__builtin_cpu_supports("sse2"))
    return np_paint_items_sse2(fonts, L, positions, pressed, c);
#endif
#ifdef NP_FACE_ALPHA_SURROUND
  /* The frontend supplies the surround. Keep case coverage in alpha. */
  const uint32_t bg = 0;
#elif defined NP_FACE_BACKGROUND_ALPHA
  /* The canvas is premultiplied: a translucent background stays translucent. */
  const unsigned alpha = L->background >> 24;
  uint32_t bg = L->background & 0xff000000u;
  for (int shift = 0; shift < 24; shift += 8)
    bg |= (((L->background >> shift & 255) * alpha + 127) / 255) << shift;
#else
  const uint32_t bg = L->artwork ? L->background : L->background | 0xff000000u;
#endif
  for (int y = 0; y < c->height; y++) {
    uint32_t *row = c->pixels + (size_t)y * c->width;
    for (int x = 0; x < c->width; x++)
      row[x] = (unsigned)(x + c->ox) < (unsigned)L->width &&
               (unsigned)(y + c->oy) < (unsigned)L->height ? bg : 0xff43464a;
  }
  if (!L->compact)
    return paint_band(fonts, L, positions, pressed, c, 0, 0);
  np_face_box crop = L->compact_clip;
  int left = (int)fmax(c->ox, crop.x), top = (int)fmax(c->oy, crop.y);
  int right = (int)fmin(c->ox + c->width, crop.x + crop.w);
  int bottom = (int)fmin(c->oy + c->height, crop.y + crop.h);
  if (left >= right || top >= bottom)
    return true;
  int xs[] = {left, L->cut_x ? (int)fmin(right, fmax(left, L->seam_x)) : right, right};
  int ys[] = {top, L->cut_y ? (int)fmin(bottom, fmax(top, L->seam_y)) : bottom, bottom};
  for (int y = 0; y < 2; y++)
    for (int x = 0; x < 2; x++) {
      if (xs[x] == xs[x + 1] || ys[y] == ys[y + 1])
        continue;
      canvas band = {at(c, xs[x], ys[y]), xs[x + 1] - xs[x], ys[y + 1] - ys[y],
                     xs[x], ys[y], c->stride, c->stop};
      if (!paint_band(fonts, L, positions, pressed, &band, x * L->cut_x, y * L->cut_y))
        return false;
    }
  return true;
}

/* Paint a face tile that can be copied directly into the frontend's frame. */
static bool paint_face_tile(const font fonts[NP_FACE_WEIGHTS], const np_face_layout *layout,
                            const int positions[NP_FACE_MAX_SWITCHES], const int *pressed,
                            const canvas *c) {
  if (!paint_items(fonts, layout, positions, pressed, c))
    return false;
#ifdef NP_FACE_ALPHA_SURROUND
  /* The rasterizer blends premultiplied ARGB. Store straight alpha in the
     cached tiles, matching the bitmap face format. */
  size_t count = (size_t)c->width * c->height;
  for (size_t i = 0; i < count; i++) {
    uint32_t pixel = c->pixels[i];
    unsigned alpha = pixel >> 24;
    if (alpha && alpha < 255) {
      uint32_t result = alpha << 24;
      for (int shift = 0; shift < 24; shift += 8)
        result |= (((pixel >> shift & 255) * 255 + alpha / 2) / alpha) << shift;
      c->pixels[i] = result;
    }
  }
#endif
  return true;
}

bool np_face_paint(const np_face *face, const np_face_layout *L, uint32_t *pixels) {
  return np_face_paint_stoppable(face, L, pixels, NULL);
}

bool np_face_paint_stoppable(const np_face *face, const np_face_layout *L, uint32_t *pixels,
                             const atomic_bool *stop) {
  font fonts[NP_FACE_WEIGHTS];
  if (!fonts_open(face, fonts))
    return false;
  canvas c = {pixels, L->width, L->height, 0, 0, L->width, stop};
  return paint_face_tile(fonts, L, L->position, NULL, &c);
}

bool np_face_prepare_printer(const np_face *face, const np_face_layout *L,
                             np_face_printer *printer) {
  const np_face_printhead *head = &L->printhead;
  if (!head->end)
    return true;
  np_face_box cover = head->cover, tile = head->tile;
  if (cover.x < 0 || cover.y < 0 || cover.w <= 0 || cover.h <= 0 ||
      cover.x + cover.w > L->width || cover.y + cover.h > L->height ||
      tile.y < cover.y || tile.w < 1 || tile.h < 1 || head->travel < 1 ||
      head->ink_bottom <= L->paper.y + L->paper.h)
    return false;
  /* The isolated printer cover must never repaint a live control. */
  np_face_box controls[2 + NP_FACE_MAX_KEYS + NP_FACE_MAX_SWITCHES];
  size_t count = 0;
  controls[count++] = L->display;
  controls[count++] = L->paper_button;
  for (int i = 0; i < L->key_count; i++)
    controls[count++] = L->key_cover[i];
  for (int i = 0; i < L->switch_count; i++)
    controls[count++] = L->switch_area[i];
  for (size_t i = 0; i < count; i++) {
    np_face_box b = controls[i];
    if (b.w && b.h && b.x < cover.x + cover.w && b.x + b.w > cover.x &&
        b.y < cover.y + cover.h && b.y + b.h > cover.y)
      return false;
  }
  font fonts[NP_FACE_WEIGHTS];
  if (!fonts_open(face, fonts))
    return false;
  printer->geometry = *head;
  size_t area = (size_t)cover.w * cover.h;
  printer->back = malloc(area * sizeof *printer->back);
  printer->head = calloc((size_t)tile.w * tile.h, sizeof *printer->head);
  printer->front = calloc(area, sizeof *printer->front);
  if (!printer->back || !printer->head || !printer->front)
    return false;

  np_face_layout part = *L;
  part.draw_count = head->first;
  canvas c = {printer->back, cover.w, cover.h, cover.x, cover.y, cover.w};
  if (!paint_items(fonts, &part, L->position, NULL, &c))
    return false;
  part.draw = L->draw + head->first;
  part.draw_count = head->end - head->first;
  c = (canvas){printer->head, tile.w, tile.h, tile.x, tile.y, tile.w};
  if (!paint_band(fonts, &part, L->position, NULL, &c, 0, 0))
    return false;
  part.draw = L->draw + head->end;
  part.draw_count = L->draw_count - head->end;
  c = (canvas){printer->front, cover.w, cover.h, cover.x, cover.y, cover.w};
  return paint_band(fonts, &part, L->position, NULL, &c, 0, 0);
}

bool np_face_paint_view(const np_face *face, const np_face_layout *L,
                        uint32_t *pixels, int x, int y, int width, int height) {
  font fonts[NP_FACE_WEIGHTS];
  if (!fonts_open(face, fonts))
    return false;
  canvas c = {pixels, width, height, x, y, width, NULL};
  return paint_face_tile(fonts, L, L->position, NULL, &c);
}

bool np_face_paint_switch(const np_face *face, const np_face_layout *L, int i, int position,
                          uint32_t *pixels) {
  font fonts[NP_FACE_WEIGHTS];
  if (i < 0 || i >= L->switch_count || position < 0 || position >= L->switch_positions[i] ||
      !fonts_open(face, fonts))
    return false;
  int positions[NP_FACE_MAX_SWITCHES];
  memcpy(positions, L->position, sizeof positions);
  positions[L->switch_number[i]] = position;
  np_face_box b = L->switch_area[i];
  canvas c = {pixels, b.w, b.h, b.x, b.y, b.w};
  return paint_face_tile(fonts, L, positions, NULL, &c);
}

bool np_face_paint_key(const np_face *face, const np_face_layout *layout, int code,
                       np_face_box box, uint32_t *pixels) {
  font fonts[NP_FACE_WEIGHTS];
  if (box.w < 1 || box.h < 1 || !fonts_open(face, fonts))
    return false;
  canvas c = {pixels, box.w, box.h, box.x, box.y, box.w};
  return paint_face_tile(fonts, layout, layout->position, &code, &c);
}

bool np_face_sample_item(const np_face *face, const np_face_draw *item,
                         int x, int y, uint32_t *paint) {
  np_face_draw d = *item;
  d.x -= x; d.y -= y;
  d.px -= x; d.py -= y;
  uint32_t mask;
  if (d.kind == NP_FACE_RECT || d.kind == NP_FACE_ELLIPSE) {
    if (d.stroke >> 24) {
      np_face_draw outline = d;
      outline.fill = 0;
      outline.gradient = false;
      if (np_face_paint_item(face, &outline, &mask, 1, 1) && (mask & 255)) {
        *paint = d.stroke;
        return true;
      }
    }
    if (d.gradient) {
      double part = d.h > 0 ? (0.5 - d.y) / d.h : 0;
      if (d.horizontal)
        part = d.w > 0 ? (0.5 - d.x) / d.w : 0;
      d.fill = lerp(d.fill, d.fill2, part);
      d.gradient = false;
    }
    d.stroke = 0;
  }
  uint32_t color = d.fill;
  if (color >> 24 && np_face_paint_item(face, &d, &mask, 1, 1) && (mask & 255)) {
    *paint = color;
    return true;
  }
  return false;
}

bool np_face_paint_item(const np_face *face, const np_face_draw *item, uint32_t *pixels,
                        int width, int height) {
  font fonts[NP_FACE_WEIGHTS];
  if (!fonts_open(face, fonts))
    return false;
  canvas c = {pixels, width, height, 0, 0, width};
  for (size_t i = 0; i < (size_t)width * height; i++)
    pixels[i] = 0xff000000u;
  np_face_draw d = *item;
  d.fill = (item->fill & 0xff000000u) | 0xffffffu;
  d.stroke = item->stroke ? (item->stroke | 0xffffffu) : 0;
  d.fill2 |= 0xffffffu;
  d.texture = (np_face_texture){0};
  if (d.kind == NP_FACE_TEXT) {
    font own;                        /* its own font, as np_face_paint draws it */
    if (d.font && !open_validated_font(&own, d.font))
      return false;
    return text(&c, d.font ? &own : &fonts[d.bold], &d, d.fill);
  }
  if (d.kind == NP_FACE_LINE)
    line(&c, &d);
  else if (d.kind == NP_FACE_PATH)
    path(&c, &d);
  else
    shape(&c, &d, NULL, NULL);
  return true;
}

/* Paint annunciator i's text, unclipped, centred on its box, into ink: black,
 * the coverage in its red channel. The canvas holds w x h pixels whose upper
 * left corner is the layout point (ox, oy). */
static bool ann_ink_canvas(const font *f, const np_face_layout *L, int i, int ox, int oy, int w,
                           int h, uint32_t *ink) {
#ifdef NP_FACE_WIN32_DISPATCH
  extern __typeof__(ann_ink_canvas) np_ann_ink_canvas_sse2;
  if (__builtin_cpu_supports("sse2"))
    return np_ann_ink_canvas_sse2(f, L, i, ox, oy, w, h, ink);
#endif
  canvas c = {ink, w, h, ox, oy, w};
  np_face_draw d = {0};
  d.kind = NP_FACE_TEXT;
  /* The box is relative to the display origin. The centre of the text is a
   * layout point, and the canvas has its own origin (ox, oy) in the layout:
   * the display's for a display-sized layer, as the renderer's annunciator
   * layer is; Saturn: the box itself. */
  d.x = L->display.x + L->ann[i].x + L->ann[i].w / 2.0;
  d.y = L->display.y + L->ann[i].y + L->ann[i].h / 2.0;
  d.size = L->ann_size[i];
  d.yscale = L->ann_yscale[i];
  d.align = NP_FACE_ALIGN_CENTER;
  d.text = L->ann_text[i];
  for (size_t p = 0; p < (size_t)w * h; p++)
    ink[p] = 0xff000000u; /* black canvas: coverage lands in the red channel */
  return text(&c, f, &d, 0xffffffffu);
}

/* Paint annunciator i's text, unclipped, into ink (display-sized, black, the
 * coverage in its red channel), centred on its box. */
static bool ann_ink_paint(const font *f, const np_face_layout *L, int i, uint32_t *ink) {
  return ann_ink_canvas(f, L, i, L->display.x, L->display.y, L->display.w, L->display.h, ink);
}

/* The font of annunciator i's text: the weight the face names (Saturn: "annunciator N ... bold";
 * the Voyagers: book), the regular one otherwise. */
static const font *ann_font(const font fonts[NP_FACE_WEIGHTS], const np_face_layout *L, int i) {
  int w = L->ann_weight[i];
  return &fonts[w > 0 && w < NP_FACE_WEIGHTS ? w : L->ann_bold[i] ? NP_FACE_BOLD : NP_FACE_REGULAR];
}

bool np_face_annunciator_ink(const np_face *face, const np_face_layout *L, int i, np_face_box *ink) {
  font fonts[NP_FACE_WEIGHTS];
  if (!fonts_open(face, fonts) || i < 0 || i >= L->ann_count || L->display.w < 1 || L->display.h < 1)
    return false;
  uint32_t *buf = calloc((size_t)L->display.w * L->display.h, 4);
  if (!buf)
    return false;
  bool ok = ann_ink_paint(ann_font(fonts, L, i), L, i, buf);
  int x0 = L->display.w, y0 = L->display.h, x1 = -1, y1 = -1;
  for (int y = 0; ok && y < L->display.h; y++)
    for (int x = 0; x < L->display.w; x++)
      if (buf[y * L->display.w + x] & 255) {
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
      }
  free(buf);
  if (!ok)
    return false;
  *ink = x1 < 0 ? (np_face_box){0, 0, 0, 0} : (np_face_box){x0, y0, x1 - x0 + 1, y1 - y0 + 1};
  return true;
}

bool np_face_paint_annunciator(const np_face *face, const np_face_layout *L, int i,
                               uint32_t *pixels) {
  font fonts[NP_FACE_WEIGHTS];
  np_face_box b;
  int ox, oy;
  if (i < 0 || i >= L->ann_count || !fonts_open(face, fonts))
    return false;
  b = L->ann[i];
  ox = L->display.x + b.x, oy = L->display.y + b.y;
  if (b.w < 1 || b.h < 1)
    return false;
  /* transparent ink: the coverage of the text goes to the alpha channel */
  if (!ann_ink_canvas(ann_font(fonts, L, i), L, i, ox, oy, b.w, b.h, pixels))
    return false;
  for (size_t p = 0; p < (size_t)b.w * b.h; p++)
    pixels[p] = (pixels[p] & 255) << 24;
  return true;
}

bool np_face_annunciator_ink_around(const np_face *face, const np_face_layout *L, int i,
                                    np_face_box *ink) {
  font fonts[NP_FACE_WEIGHTS];
  np_face_box b;
  int w, h;
  if (!fonts_open(face, fonts) || i < 0 || i >= L->ann_count)
    return false;
  b = L->ann[i];
  w = 3 * b.w, h = 3 * b.h;
  if (b.w < 1 || b.h < 1)
    return false;
  uint32_t *buf = calloc((size_t)w * h, 4);
  if (!buf)
    return false;
  /* the canvas: the box, with as much room again on every side of it */
  bool ok = ann_ink_canvas(ann_font(fonts, L, i), L, i, L->display.x + b.x - b.w, L->display.y + b.y - b.h,
                           w, h, buf);
  int x0 = w, y0 = h, x1 = -1, y1 = -1;
  for (int y = 0; ok && y < h; y++)
    for (int x = 0; x < w; x++)
      if (buf[y * w + x] & 255) {
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
      }
  free(buf);
  if (!ok)
    return false;
  /* relative to the display origin, like the box */
  *ink = x1 < 0 ? (np_face_box){0, 0, 0, 0}
               : (np_face_box){b.x - b.w + x0, b.y - b.h + y0, x1 - x0 + 1, y1 - y0 + 1};
  return true;
}

bool np_face_paint_annunciators(const np_face *face, const np_face_layout *L, uint32_t *ann) {
  font fonts[NP_FACE_WEIGHTS];
  if (!fonts_open(face, fonts))
    return false;
  /* The layer is black ink whose alpha is the text's coverage, so that
   * np_render blends it like the digits (thresholded
   * small text lost its thin strokes); each label is centred in its box. */
  uint32_t *ink = calloc((size_t)L->display.w * L->display.h, 4);
  if (!ink)
    return false;
  for (int i = 0; i < L->ann_count; i++) {
    if (!ann_ink_paint(ann_font(fonts, L, i), L, i, ink)) {
      free(ink);
      return false;
    }
    for (int y = 0; y < L->ann[i].h; y++)
      for (int x = 0; x < L->ann[i].w; x++) {
        int ax = L->ann[i].x + x, ay = L->ann[i].y + y;
        uint32_t cov = ax >= 0 && ay >= 0 && ax < L->display.w && ay < L->display.h ? ink[ay * L->display.w + ax] & 255 : 0;
        if (ax >= 0 && ay >= 0 && ax < L->display.w && ay < L->display.h && cov > ann[ay * L->display.w + ax] >> 24)
          ann[ay * L->display.w + ax] = cov << 24;
      }
  }
  free(ink);
  return true;
}

/* One ring: x, y, n points. */
static bool in_ring(const double *x, const double *y, int n, double u, double v) {
  bool in = false;
  for (int i = 0, j = n - 1; i < n; j = i++)
    if ((y[i] > v) != (y[j] > v) && u < (x[j] - x[i]) * (v - y[i]) / (y[j] - y[i]) + x[i])
      in = !in;
  return in;
}

/* The outline, with its holes: even-odd, so a segment without holes is as it always was. */
static bool in_polygon(const np_face_polygon *p, double x, double y) {
  bool in = in_ring(p->x, p->y, p->count, x, y);
  for (int h = 0; h < p->holes; h++)
    if (in_ring(p->hole_x[h], p->hole_y[h], p->hole_count[h], x, y))
      in = !in;
  return in;
}

void np_face_paint_segment_chart(const np_face_layout *L, uint32_t *chart, int width,
                                 int height, const uint32_t bit_rgb[NP_FACE_MAX_SEGMENTS]) {
  /* Bounding boxes first: most samples lie in no polygon or in one box. */
  double box[NP_FACE_MAX_SEGMENTS][4];
  for (int bit = 0; bit < NP_FACE_MAX_SEGMENTS; bit++) {
    const np_face_polygon *p = L->segment[bit];
    if (!p)
      continue;
    box[bit][0] = box[bit][2] = p->x[0];
    box[bit][1] = box[bit][3] = p->y[0];
    for (int i = 1; i < p->count; i++) {
      box[bit][0] = fmin(box[bit][0], p->x[i]); box[bit][2] = fmax(box[bit][2], p->x[i]);
      box[bit][1] = fmin(box[bit][1], p->y[i]); box[bit][3] = fmax(box[bit][3], p->y[i]);
    }
  }
  for (int y = 0; y < height; y++) {
    double v = L->cell_y0 + (y + 0.5) * L->cell_h / height;
    for (int x = 0; x < width; x++) {
      double u = L->cell_x0 + (x + 0.5) * L->cell_w / width;
      uint32_t col = 0xffffffffu;
      for (int bit = 0; bit < NP_FACE_MAX_SEGMENTS; bit++)
        if (L->segment[bit] && u >= box[bit][0] && u <= box[bit][2] && v >= box[bit][1] &&
            v <= box[bit][3] && in_polygon(L->segment[bit], u, v)) {
          col = 0xff000000u | bit_rgb[bit];
          break;
        }
      chart[y * width + x] = col;
    }
  }
}

/* ---- draw lists outside a face (back labels) --------------------------- */

bool np_raster_paint(const np_raster_font fonts[2], const np_face_draw *items, size_t count,
                     uint32_t background, uint32_t *pixels, int width, int height, int x, int y) {
  font f[2];
  bool words = false;   /* only text needs the fonts */
  for (size_t i = 0; i < count; i++)
    words |= items[i].kind == NP_FACE_TEXT;
  if (!pixels || width <= 0 || height <= 0 ||
      (words && (!font_open(&f[0], fonts[0].data, fonts[0].size) || !font_open(&f[1], fonts[1].data, fonts[1].size))))
    return false;
  canvas c = {pixels, width, height, x, y, width};
  for (size_t i = 0; i < (size_t)width * height; i++)
    pixels[i] = background | 0xff000000u;
  for (size_t i = 0; i < count; i++) {
    const np_face_draw *d = &items[i];
    if (d->kind == NP_FACE_RECT || d->kind == NP_FACE_ELLIPSE)
      shape(&c, d, NULL, NULL);
    else if (d->kind == NP_FACE_LINE)
      line(&c, d);
    else if (d->kind == NP_FACE_PATH)
      path(&c, d);
    else if (d->kind == NP_FACE_TEXT && !text(&c, &f[d->bold ? 1 : 0], d, d->fill))
      return false;
  }
  return true;
}
double np_raster_text_width(const np_raster_font *fnt, const char *s, double size) {
  font f;
  if (!fnt || !font_open(&f, fnt->data, fnt->size)) return -1;
  return text_width(&f, stbtt_ScaleForMappingEmToPixels(&f.info, (float)size), s ? s : "");
}
void np_raster_text_vertical_bounds(const np_raster_font *fnt, const char *text,
                                    double *top, double *bottom) {
  font f;
  const unsigned char *s = (const unsigned char *)text;
  *top = *bottom = 0;
  if (!font_open(&f, fnt->data, fnt->size)) return;
  double scale = stbtt_ScaleForMappingEmToPixels(&f.info, 1);
  while (*s) {
    int cp = next_cp(&s), y0, y1, parts[2];
    if (composed(cp, parts)) {
      for (int i = 0; i < 2; ++i) {
        if (!stbtt_GetCodepointBox(&f.info, parts[i], NULL, &y0, NULL, &y1)) continue;
        double center = f.cap * scale * (i == 0 ? -0.25 : 0.25);
        double half = (y1 - y0) * scale * COMPOSED_SCALE / 2;
        *top = fmin(*top, center - half);
        *bottom = fmax(*bottom, center + half);
      }
    } else if (stbtt_GetCodepointBox(&f.info, cp, NULL, &y0, NULL, &y1)) {
      *top = fmin(*top, (f.cap / 2.0 - y1) * scale);
      *bottom = fmax(*bottom, (f.cap / 2.0 - y0) * scale);
    }
  }
}
bool np_raster_covers(const np_raster_font *fnt, const char *t) {
  font f;
  if (!fnt || !t || !font_open(&f, fnt->data, fnt->size)) return false;
  for (const unsigned char *s = (const unsigned char *)t; *s;) {
    unsigned cp = next_cp(&s);
    if (cp == 0xfffd || !stbtt_FindGlyphIndex(&f.info, (int)cp)) return false;
  }
  return true;
}

#ifndef NP_FACE_SSE2_IMPL
/* Terminal cells have one fixed advance. Center each glyph by its advance
 * and share a baseline across the atlas, even for user-supplied fonts. */
bool np_raster_mono_atlas(const np_raster_font *fnt, const int *codepoints,
                          size_t count, double cell_width, double cell_height, unsigned char *out) {
  font f;
  int width = (int)ceil(cell_width), height = (int)ceil(cell_height);
  int ascent, descent, advance, baseline;
  float scale, vertical;
  unsigned char *cell;

  if (!fnt || !font_open(&f, fnt->data, fnt->size)) return false;
  if (!out) return true;
  cell = malloc((size_t)width * height);
  if (!cell) return false;
  stbtt_GetFontVMetrics(&f.info, &ascent, &descent, NULL);
  stbtt_GetCodepointHMetrics(&f.info, 'M', &advance, NULL);
  if (advance <= 0 || ascent <= descent) {
    free(cell);
    return false;
  }
  vertical = (float)cell_height * 0.95f / (ascent - descent);
  scale = (float)cell_width * 0.94f / advance;
  if (scale > vertical) scale = vertical;
  baseline = (int)round((cell_height + (ascent + descent) * scale) * 0.5);
  for (size_t i = 0; i < count; ++i) {
    int glyph = stbtt_FindGlyphIndex(&f.info, codepoints[i]);
    int x0, y0, x1, y1, x, y, gw, gh;
    unsigned char *dst = out + i * (size_t)width * height;
    if (!glyph) continue;
    stbtt_GetGlyphHMetrics(&f.info, glyph, &advance, NULL);
    stbtt_GetGlyphBitmapBox(&f.info, glyph, scale, scale, &x0, &y0, &x1, &y1);
    gw = x1 - x0;
    gh = y1 - y0;
    if (gw <= 0 || gh <= 0) continue;
    x = (int)round((cell_width - advance * scale) * 0.5) + x0;
    y = baseline + y0;
    if (gw > width || gh > height) continue;
    memset(cell, 0, (size_t)gw * gh);
    stbtt_MakeGlyphBitmap(&f.info, cell, gw, gh, gw, scale, scale, glyph);
    memset(dst, 0, (size_t)width * height);
    for (int j = 0; j < gh; ++j)
      for (int k = 0; k < gw; ++k)
        if (x + k >= 0 && x + k < width && y + j >= 0 && y + j < height)
          dst[(y + j) * width + x + k] = cell[j * gw + k];
  }
  free(cell);
  return true;
}
#endif
