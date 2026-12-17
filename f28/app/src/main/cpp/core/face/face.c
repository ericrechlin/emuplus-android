/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Adaptive face descriptions: parser, resolver and np_app integration.
 * Format and stretch rules: doc/native/adaptive-skins-poc.md.
 *
 * The Saturn emulators (Emu71, Emu48, ...) vendor this file and
 * face_raster.c and compile them with NP_FACE_EMBED defined: the format half
 * alone, as far as the "np_app integration" below, which needs the Nonpareil
 * core. What they add to the format is marked Saturn: "matrix", the
 * annunciators and the pressed artwork ("when key") of a dot matrix face,
 * and "compact". */
#include "face.h"
#include "face_raster.h"
#ifndef NP_FACE_EMBED
#include "overlay.h"
#include "app.h"
#include "segment_coverage.h"
#endif
#include <ctype.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#define FACE_MAX_FILE (1u << 20)
#define FACE_MAX_ITEMS 4096
#define FACE_MAX_COLORS 128
#define FACE_MAX_TOKENS 128   /* per line: a segment of 60 points (the HP-19C roundel) is 122 */
#define FACE_MAX_DESIGN 4096.0
#define FACE_MAX_FONT (4u << 20)
#define FACE_MAX_COMPACT_GROUPS 64
#define FACE_MAX_KEY_CODE 999999

#ifndef NP_FACE_EMBED
_Static_assert(NP_FACE_MAX_SWITCHES == KML_MAX_SWITCH &&
                   NP_FACE_MAX_POSITIONS == KML_MAX_SWITCH_POSITION,
               "face switches map one to one onto kml_t switches");
_Static_assert(NP_FACE_MAX_ANN <= KML_MAX_ANNUNCIATOR,
               "a face annunciator is a kml_t annunciator");
#endif

#include "saturn_defaults.h"

typedef struct {
  bool active, destination_x;
  double x, y, compact_x, compact_y;
} stretch_anchor;

typedef struct {
  int kind;
  double x, y, w, h, radius, width;
  uint32_t fill, fill2, stroke;
  bool gradient;
  bool horizontal;                   /* Saturn: "gradient C1 C2 horizontal", the gradient runs along x */
  double size, yscale;
  np_face_texture texture;
  int align, bold;
  char *text;
  int when, when_position;           /* np_face_draw's */
  bool when_key;                     /* Saturn, np_face_draw's: "when key CODE STATE", only while */
  int key, key_state;                /* key "key" is pressed (1) or is not (0) */
  int line;                           /* Saturn: the line of a "when key" item, for the cover check */
  int tag;                           /* np_face_draw's */
  int compact_group;
  stretch_anchor stretch;
  bool uniform;                      /* "uniform AX AY": scaled by s about */
  double ux, uy;                     /* the anchor, which follows the layout */
  np_face_path_vertex *path;         /* "path": its commands */
  int path_count, path_cap;
} face_item;

typedef struct {
  char name[32];
  double dx, dy;
  bool hide;
  int action_line;
} compact_group;

typedef struct { double start, length; int line; } compact_band;

struct np_face {
  bool dense_grain;                    /* resolves and paints at binary64 precision on Win32 */
  bool exact_stretch, precise_layout;
  double w, h, amin, amax;
  uint32_t background;
  char *font[NP_FACE_WEIGHTS];        /* regular, bold, medium */
  unsigned char *font_data[NP_FACE_WEIGHTS];
  size_t font_size[NP_FACE_WEIGHTS];
  char color_name[FACE_MAX_COLORS][32];
  uint32_t color_value[FACE_MAX_COLORS];
  int colors;
  face_item *items;
  size_t item_count, item_cap;
  int cur_tag;                        /* "tag NAME": the tag of the items that follow */
  stretch_anchor current_stretch;
  int source_width, source_height;  /* rounded KML FacePixels canvas for uniform zoom */
  int keys;
  int key_code[NP_FACE_MAX_KEYS];
  double key_cover[NP_FACE_MAX_KEYS][4];
  double key_travel[NP_FACE_MAX_KEYS]; /* Saturn: signed vertical press travel */
  double kx[NP_FACE_MAX_KEYS], ky[NP_FACE_MAX_KEYS], kw[NP_FACE_MAX_KEYS],
      kh[NP_FACE_MAX_KEYS];
  bool key_down[NP_FACE_MAX_KEYS];   /* Saturn: "when key CODE 1" items draw the key pressed */
  bool has_display;
  bool has_paper;
  double px, py, pw, ph;                /* "paper X Y W H" */
  bool has_paper_button;                /* "paperbutton X Y W H" */
  double pbx, pby, pbw, pbh;
  double dx, dy, dw, dh;
  double magnify_left, magnify_right, magnify_top, magnify_bottom;
  uint32_t lcd_bg, lcd_fg;
  int digits;
  double gx, gy, cw, ch;
  int cols, rows;                    /* Saturn: "matrix COLS ROWS", the dot matrix of the display; 0 with digits */
  bool has_compact;                  /* Saturn: "compact X Y W H", the display and the keyboard without the bezel */
  double cx, cy, cw2, ch2;           /* its rectangle */
  bool compact;                      /* np_face_set_compact(): resolve that rectangle from now on */
  compact_group groups[FACE_MAX_COMPACT_GROUPS + 1]; /* group zero is unmodified */
  int group_count, current_group;
  int key_group[NP_FACE_MAX_KEYS], display_group, ann_group[NP_FACE_MAX_ANN];
  compact_band collapse[2];          /* one band per axis */
  np_face_polygon seg[NP_FACE_MAX_SEGMENTS];
  bool has_seg[NP_FACE_MAX_SEGMENTS];
  int anns;
  int ann_index[NP_FACE_MAX_ANN];
  double ax[NP_FACE_MAX_ANN], ay[NP_FACE_MAX_ANN], aw[NP_FACE_MAX_ANN],
      ah[NP_FACE_MAX_ANN], asz[NP_FACE_MAX_ANN], ayscale[NP_FACE_MAX_ANN];
  char *atext[NP_FACE_MAX_ANN];
  bool abold[NP_FACE_MAX_ANN];       /* Saturn: "annunciator N ... bold": its text is in the bold font */
  int switches;                      /* "switch N X Y W H POSITIONS DEFAULT" */
  int sw_number[NP_FACE_MAX_SWITCHES], sw_positions[NP_FACE_MAX_SWITCHES],
      sw_default[NP_FACE_MAX_SWITCHES];
  double swx[NP_FACE_MAX_SWITCHES], swy[NP_FACE_MAX_SWITCHES], sww[NP_FACE_MAX_SWITCHES],
      swh[NP_FACE_MAX_SWITCHES];
  double sax[NP_FACE_MAX_SWITCHES], say[NP_FACE_MAX_SWITCHES], saw[NP_FACE_MAX_SWITCHES],
      sah[NP_FACE_MAX_SWITCHES];          /* the area repainted per position */
  /* "switchlabel N P X Y W H": the printed name of switch
   * N's position P, a tap target selecting P. Parsed in file order into this
   * flat list (the switch may follow its labels), and distributed to the
   * switches once the whole face is read. */
  int labels;
  int lbl_n[NP_FACE_MAX_SWITCHES * NP_FACE_MAX_POSITIONS],
      lbl_p[NP_FACE_MAX_SWITCHES * NP_FACE_MAX_POSITIONS];
  double lbl_x[NP_FACE_MAX_SWITCHES * NP_FACE_MAX_POSITIONS],
      lbl_y[NP_FACE_MAX_SWITCHES * NP_FACE_MAX_POSITIONS],
      lbl_w[NP_FACE_MAX_SWITCHES * NP_FACE_MAX_POSITIONS],
      lbl_h[NP_FACE_MAX_SWITCHES * NP_FACE_MAX_POSITIONS];
  bool swl[NP_FACE_MAX_SWITCHES][NP_FACE_MAX_POSITIONS];
  double swlx[NP_FACE_MAX_SWITCHES][NP_FACE_MAX_POSITIONS],
      swly[NP_FACE_MAX_SWITCHES][NP_FACE_MAX_POSITIONS],
      swlw[NP_FACE_MAX_SWITCHES][NP_FACE_MAX_POSITIONS],
      swlh[NP_FACE_MAX_SWITCHES][NP_FACE_MAX_POSITIONS];
};

/* ---- parsing ---------------------------------------------------------- */

/* "regular", "bold" or "medium" as NP_FACE_REGULAR.., or -1. */
static int weight(const char *name) {
  return !strcmp(name, "regular") ? NP_FACE_REGULAR : !strcmp(name, "bold") ? NP_FACE_BOLD
         : !strcmp(name, "medium") ? NP_FACE_MEDIUM : -1;
}

typedef struct {
  const char *path;
  int line;
  char *error;
  size_t error_size;
} parse_ctx;

static bool fail(parse_ctx *c, const char *format, ...) {
  if (c->error && c->error_size) {
    char message[512];
    va_list ap;
    va_start(ap, format);
    vsnprintf(message, sizeof message, format, ap);
    va_end(ap);
    snprintf(c->error, c->error_size, "%s:%d: %s", c->path, c->line, message);
  }
  return false;
}

/* Split a line into tokens in place. Quoted strings keep their content
 * (no escapes; a quote cannot appear inside a string). Returns -1 on an
 * unterminated string or too many tokens. */
static int tokenize(char *line, char **tok, bool *quoted) {
  int n = 0;
  char *p = line;
  for (;;) {
    while (*p == ' ' || *p == '\t' || *p == '\r')
      p++;
    /* '#' followed by a blank or the line end starts a comment; '#RRGGBB'
     * is a colour token. */
    if (!*p || (*p == '#' && (!p[1] || p[1] == ' ' || p[1] == '\t' || p[1] == '\r')))
      return n;
    if (n == FACE_MAX_TOKENS)
      return -1;
    if (*p == '"') {
      char *end = strchr(p + 1, '"');
      if (!end)
        return -1;
      *end = 0;
      quoted[n] = true;
      tok[n++] = p + 1;
      p = end + 1;
      continue;
    }
    quoted[n] = false;
    tok[n++] = p;
    while (*p && *p != ' ' && *p != '\t' && *p != '\r')
      p++;
    if (*p)
      *p++ = 0;
  }
}

static bool number(const char *s, double lo, double hi, double *out) {
  char *end;
  if (!s || !*s)
    return false;
  double v = strtod(s, &end);
  if (*end || !isfinite(v) || v < lo || v > hi)
    return false;
  *out = v;
  return true;
}

static bool hex_color(const char *s, uint32_t *out) {
  size_t n = strlen(s);
  if (s[0] != '#' || (n != 7 && n != 9))
    return false;
  uint32_t v = 0;
  for (size_t i = 1; i < n; i++) {
    int c = tolower((unsigned char)s[i]), d;
    if (c >= '0' && c <= '9') d = c - '0';
    else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
    else return false;
    v = v << 4 | (uint32_t)d;
  }
  *out = n == 7 ? 0xff000000u | v : (v >> 8) | (v & 0xffu) << 24; /* #RRGGBBAA */
  return true;
}

static bool color(np_face *f, const char *s, uint32_t *out) {
  if (hex_color(s, out))
    return true;
  for (int i = 0; i < f->colors; i++)
    if (!strcmp(f->color_name[i], s)) {
      *out = f->color_value[i];
      return true;
    }
  return false;
}

static char *dup(const char *s) {
  size_t n = strlen(s) + 1;
  char *d = malloc(n);
  if (d)
    memcpy(d, s, n);
  return d;
}

static char *sibling(const char *path, const char *name) {
  if (!*name || strstr(name, "..") || strchr(name, '/') || strchr(name, '\\') ||
      strchr(name, ':'))
    return NULL; /* fonts must sit beside the face file */
  const char *slash = strrchr(path, '/'), *back = strrchr(path, '\\');
  if (back && (!slash || back > slash))
    slash = back;
  size_t dir = slash ? (size_t)(slash - path + 1) : 0;
  char *out = malloc(dir + strlen(name) + 1);
  if (!out)
    return NULL;
  memcpy(out, path, dir);
  strcpy(out + dir, name);
  return out;
}

static face_item *add_item(np_face *f) {
  if (f->item_count == FACE_MAX_ITEMS)
    return NULL;
  if (f->item_count == f->item_cap) {
    size_t cap = f->item_cap ? f->item_cap * 2 : 256;
    face_item *items = realloc(f->items, cap * sizeof *items);
    if (!items)
      return NULL;
    f->items = items;
    f->item_cap = cap;
  }
  face_item *it = &f->items[f->item_count++];
  memset(it, 0, sizeof *it);
  it->tag = f->cur_tag;
  it->compact_group = f->current_group;
  it->stretch = f->current_stretch;
  return it;
}

/* Decimal integers only, with a uint32_t range even on 32-bit hosts. */
static bool texture_uint(const char *s, uint32_t max, uint32_t *out) {
  uint64_t value = 0;
  if (!*s)
    return false;
  for (; *s; s++) {
    if (*s < '0' || *s > '9')
      return false;
    value = value * 10 + (*s - '0');
    if (value > max)
      return false;
  }
  *out = (uint32_t)value;
  return true;
}

/* Bhaskara's sine approximation on [0, 180], rounded to fixed point. */
static int texture_sin(int degrees) {
  int product = degrees * (180 - degrees);
  int denominator = 40500 - product;
  return (16384 * product + denominator / 2) / denominator;
}

/* Light samples in row-major order, one hexadecimal byte per grid point. */
static bool light_grid(parse_ctx *c, np_face_texture *texture, char **t, int n, int *j) {
  uint32_t columns, rows;
  if (*j + 3 >= n || !texture_uint(t[*j + 1], 256, &columns) || columns < 2 ||
      !texture_uint(t[*j + 2], 256, &rows) || rows < 2)
    return fail(c, "light-grid dimensions must be 2..256");
  const char *hex = t[*j + 3];
  size_t size = columns * rows;
  if (strlen(hex) != 2 * size)
    return fail(c, "light-grid needs one hexadecimal byte per sample");
  texture->light = malloc(size);
  if (!texture->light) return fail(c, "out of memory");
  for (size_t k = 0; k < size; k++) {
    char pair[] = {hex[2*k], hex[2*k+1], 0};
    if (!isxdigit((unsigned char)pair[0]) || !isxdigit((unsigned char)pair[1]))
      return fail(c, "invalid light-grid sample");
    texture->light[k] = (unsigned char)strtoul(pair, NULL, 16);
  }
  texture->columns = columns;
  texture->rows = rows;
  *j += 4;
  return true;
}

static bool texture_clause(parse_ctx *c, np_face *f, np_face_texture *texture,
                           char **t, int n, int *i) {
  if (texture->kind || *i + 1 >= n)
    return fail(c, "expected one texture modifier");
  int j = *i + 1;
  if (!strcmp(t[j], "sheen"))
    texture->kind = NP_FACE_TEXTURE_SHEEN;
  else if (!strcmp(t[j], "brushed"))
    texture->kind = NP_FACE_TEXTURE_BRUSHED;
  else if (!strcmp(t[j], "grain"))
    texture->kind = NP_FACE_TEXTURE_GRAIN;
  else
    return fail(c, "unknown texture kind");
  j++;
  if (texture->kind == NP_FACE_TEXTURE_BRUSHED) {
    uint32_t angle;
    if (j >= n || !texture_uint(t[j++], 179, &angle))
      return fail(c, "brushed texture angle must be an integer from 0 to 179");
    texture->nx = -texture_sin((int)angle);
    texture->ny = angle <= 90 ? texture_sin(90 - (int)angle)
                             : -texture_sin((int)angle - 90);
  }
  uint32_t strength, scale;
  if (j + 2 >= n || !texture_uint(t[j], 32, &strength) ||
      !texture_uint(t[j + 1], 32, &scale) ||
      scale < (texture->kind == NP_FACE_TEXTURE_GRAIN ? 4u : 1u) ||
      !texture_uint(t[j + 2], UINT32_MAX, &texture->seed))
    return fail(c, "bad texture strength, scale or seed");
  texture->strength = (int)strength;
  texture->scale = (int)scale;
  j += 3;
  if (texture->kind == NP_FACE_TEXTURE_GRAIN && j < n && t[j][0] >= '0' && t[j][0] <= '9') {
    uint32_t density;
    if (!texture_uint(t[j++], 12, &density))
      return fail(c, "bad grain texture density");
    texture->density = (int)density;
  } else if (texture->kind == NP_FACE_TEXTURE_GRAIN && j < n && !strcmp(t[j], "adaptive")) {
    texture->adaptive_height = -1;
    texture->density = 6;
    j++;
  }
  if (texture->kind == NP_FACE_TEXTURE_SHEEN && j < n && !strcmp(t[j], "signed")) {
    uint32_t density;
    if (++j >= n || !texture_uint(t[j++], 256, &density))
      return fail(c, "signed sheen density must be 0..256");
    texture->signed_sheen = true;
    texture->speckles = density;
    if (j < n && !strcmp(t[j], "fade-height")) {
      uint32_t height;
      if (++j >= n || !texture_uint(t[j++], NP_FACE_MAX_SIZE, &height) || !height)
        return fail(c, "invalid signed sheen fade-height");
      texture->fade_height = (int)height;
    }
    if (j < n && !strcmp(t[j], "light-grid") && !light_grid(c, texture, t, n, &j))
      return false;
  }
  bool metal = texture->kind == NP_FACE_TEXTURE_BRUSHED || texture->kind == NP_FACE_TEXTURE_SHEEN;
  bool explicit_phase = metal && j < n && !strcmp(t[j], "phase");
  if (explicit_phase) {
    if (++j >= n || (strcmp(t[j], "item") && strcmp(t[j], "shared")))
      return fail(c, "texture phase must be item or shared");
    texture->item_phase = !strcmp(t[j++], "item");
  } else {
    texture->item_phase = metal && FACE_ITEM_PHASE && !texture->signed_sheen;
  }
  if (explicit_phase || texture->signed_sheen ||
      (FACE_SHEEN_SSE2 && texture->kind == NP_FACE_TEXTURE_SHEEN))
    f->precise_layout = f->dense_grain = true;
  if (texture->density && FACE_GRAIN_LAYOUT_SSE2)
    f->precise_layout = f->dense_grain = true;
  *i = j;
  return true;
}

/* Optional "name value..." clauses after a rect/ellipse. "uniform AX AY"
 * keeps the shape's proportions when the face is stretched: it scales by the
 * smaller axis scale about the anchor (AX, AY), which maps like any point, as
 * text does about its own anchor. The HP logo's frame, halves and disc take
 * it, so they stay true to the round roundel. */
static bool paint_clauses(parse_ctx *c, np_face *f, face_item *it, char **t,
                          int n, int i, bool allow_radius) {
  bool has_fill = false;
  while (i < n) {
    if (allow_radius && !strcmp(t[i], "radius") && i + 1 < n) {
      if (!number(t[i + 1], 0, FACE_MAX_DESIGN, &it->radius))
        return fail(c, "bad radius");
      i += 2;
    } else if (!strcmp(t[i], "fill") && i + 1 < n) {
      if (!color(f, t[i + 1], &it->fill))
        return fail(c, "unknown fill colour");
      has_fill = true;
      it->gradient = false;
      i += 2;
    } else if (!strcmp(t[i], "gradient") && i + 2 < n) {
      if (!color(f, t[i + 1], &it->fill) || !color(f, t[i + 2], &it->fill2))
        return fail(c, "unknown gradient colour");
      has_fill = true;
      it->gradient = true;
      i += 3;
      /* Saturn: the direction, for a shading that runs sideways; top to bottom without it */
      if (i < n && (!strcmp(t[i], "horizontal") || !strcmp(t[i], "vertical"))) {
        it->horizontal = t[i][0] == 'h';
        i++;
      }
    } else if (!strcmp(t[i], "texture")) {
      if (!texture_clause(c, f, &it->texture, t, n, &i))
        return false;
    } else if (!strcmp(t[i], "uniform") && i + 2 < n && !it->uniform) {
      if (!number(t[i + 1], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->ux) ||
          !number(t[i + 2], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->uy))
        return fail(c, "bad uniform anchor");
      it->uniform = true;
      i += 3;
    } else if (!strcmp(t[i], "stroke") && i + 2 < n) {
      if (!color(f, t[i + 1], &it->stroke) ||
          !number(t[i + 2], 0, FACE_MAX_DESIGN, &it->width))
        return fail(c, "bad stroke");
      i += 3;
    } else
      return fail(c, "unknown clause");
  }
  if (it->texture.kind && !has_fill)
    return fail(c, "texture needs a fill or gradient");
  if (!it->fill && !it->gradient && !it->stroke && !it->texture.kind)
    return fail(c, "shape needs fill, gradient or stroke");
  return true;
}

static bool box4(char **t, double *x, double *y, double *w, double *h) {
  return number(t[0], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, x) &&
         number(t[1], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, y) &&
         number(t[2], 0, FACE_MAX_DESIGN, w) && number(t[3], 0, FACE_MAX_DESIGN, h);
}

/* The switch declared as number n, or -1. */
static int switch_index(const np_face *f, int n) {
  for (int i = 0; i < f->switches; i++)
    if (f->sw_number[i] == n)
      return i;
  return -1;
}

/* Saturn: the key declared with code code, or -1. */
static int key_index(const np_face *f, int code) {
  for (int i = 0; i < f->keys; i++)
    if (f->key_code[i] == code)
      return i;
  return -1;
}

/* "M X Y", "L X Y", "Q CX CY X Y" and "C C1X C1Y C2X C2Y X Y" commands from
 * t[i..n) onto path it (traced lettering, filled; the cubic is for SVG
 * paths). The first must be M. */
#define FACE_MAX_PATH 65536
static bool path_commands(parse_ctx *c, face_item *it, char **t, int i, int n) {
  while (i < n) {
    int type = !strcmp(t[i], "M") ? NP_FACE_PATH_MOVE : !strcmp(t[i], "L") ? NP_FACE_PATH_LINE
             : !strcmp(t[i], "Q") ? NP_FACE_PATH_QUAD : !strcmp(t[i], "C") ? NP_FACE_PATH_CUBIC : 0;
    int need = type == NP_FACE_PATH_CUBIC ? 6 : type == NP_FACE_PATH_QUAD ? 4 : 2;
    if (!type || i + need >= n)
      return fail(c, "path takes M X Y, L X Y, Q CX CY X Y and C C1X C1Y C2X C2Y X Y");
    if (!it->path_count && type != NP_FACE_PATH_MOVE)
      return fail(c, "a path starts with M");
    if (it->path_count == it->path_cap) {
      int cap = it->path_cap ? it->path_cap * 2 : 64;
      np_face_path_vertex *p;
      if (cap > FACE_MAX_PATH || !(p = realloc(it->path, (size_t)cap * sizeof *p)))
        return fail(c, "path too long");
      it->path = p;
      it->path_cap = cap;
    }
    np_face_path_vertex *v = &it->path[it->path_count];
    double a[6];
    for (int k = 0; k < need; k++)
      if (!number(t[i + 1 + k], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &a[k]))
        return fail(c, "bad path coordinate");
    v->type = type;
    v->cx = v->cy = v->cx1 = v->cy1 = 0;
    if (type == NP_FACE_PATH_CUBIC) {
      v->cx = a[0]; v->cy = a[1]; v->cx1 = a[2]; v->cy1 = a[3]; v->x = a[4]; v->y = a[5];
    } else if (type == NP_FACE_PATH_QUAD) {
      v->cx = a[0]; v->cy = a[1]; v->x = a[2]; v->y = a[3];
    } else {
      v->x = a[0]; v->y = a[1];
    }
    it->path_count++;
    i += 1 + need;
  }
  return true;
}

static int group_index(const np_face *f, const char *name) {
  for (int i = 1; i <= f->group_count; i++)
    if (!strcmp(f->groups[i].name, name))
      return i;
  return 0;
}

static bool compact_directive(parse_ctx *c, np_face *f, char **t, bool *q, int n) {
  for (int i = 1; i < n; i++)
    if (q[i])
      return fail(c, "compact directive fields must be unquoted");
  if (!strcmp(t[0], "compact-group") && n == 2) {
    if (!strcmp(t[1], "none")) {
      f->current_group = 0;
      return true;
    }
    if (!*t[1] || strlen(t[1]) >= sizeof f->groups[0].name)
      return fail(c, "bad compact group name");
    for (const unsigned char *p = (const unsigned char *)t[1]; *p; p++)
      if (!isalnum(*p) && *p != '-' && *p != '_')
        return fail(c, "bad compact group name");
    int i = group_index(f, t[1]);
    if (!i) {
      if (f->group_count == FACE_MAX_COMPACT_GROUPS)
        return fail(c, "too many compact groups");
      i = ++f->group_count;
      strcpy(f->groups[i].name, t[1]);
    }
    f->current_group = i;
    return true;
  }
  if (!strcmp(t[0], "compact-collapse") && n == 4) {
    int axis = !strcmp(t[1], "x") ? 0 : !strcmp(t[1], "y") ? 1 : -1;
    double start, length;
    if (axis < 0 || f->collapse[axis].line ||
        !number(t[2], 0, FACE_MAX_DESIGN, &start) ||
        !number(t[3], 0.01, FACE_MAX_DESIGN, &length))
      return fail(c, "compact-collapse x|y START LENGTH (once per axis)");
    f->collapse[axis] = (compact_band){start, length, c->line};
    return true;
  }
  bool hide = !strcmp(t[0], "compact-hide");
  if ((hide && n == 2) || (!strcmp(t[0], "compact-move") && n == 4)) {
    int i = group_index(f, t[1]);
    if (!i)
      return fail(c, "unknown compact group '%s'", t[1]);
    compact_group *g = &f->groups[i];
    if (g->action_line)
      return fail(c, "duplicate compact action for '%s'", t[1]);
    if (!hide && (!number(t[2], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &g->dx) ||
                  !number(t[3], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &g->dy)))
      return fail(c, "compact-move NAME DX DY");
    g->hide = hide;
    g->action_line = c->line;
    return true;
  }
  return fail(c, "unknown compact directive or wrong number of fields");
}

/* Decimal coordinates are stored as doubles. Two sums at the same design
 * edge may differ by roundoff, including when x87 spills just one sum. */
static bool edge_exceeds(double edge, double limit) {
  return edge - limit > 4 * DBL_EPSILON * fmax(1.0, fmax(edge, limit));
}

static bool statement(parse_ctx *c, np_face *f, char **t, bool *q, int n,
                      bool *have_version, bool *have_size) {
  const char *k = t[0];
  if (q[0])
    return fail(c, "statement keyword expected");
  if (f->current_group && (!strcmp(k, "switch") || !strcmp(k, "switchlabel") ||
      !strcmp(k, "paper") || !strcmp(k, "paperbutton") ||
      (!strcmp(k, "when") && n >= 2 && strcmp(t[1], "key"))))
    return fail(c, "this statement cannot belong to a compact group");
  if (*have_size && !strcmp(k, "switch") && (n == 8 || n == 13)) {
    double num, positions, def;
    int i = f->switches;
    if (i == NP_FACE_MAX_SWITCHES || !number(t[1], 0, NP_FACE_MAX_SWITCHES - 1, &num) ||
        num != floor(num) || !box4(t + 2, &f->swx[i], &f->swy[i], &f->sww[i], &f->swh[i]) ||
        f->sww[i] < 2 || f->swh[i] < 2 || !number(t[6], 2, NP_FACE_MAX_POSITIONS, &positions) ||
        positions != floor(positions) || !number(t[7], 0, positions - 1, &def) || def != floor(def) ||
        (n == 13 && (strcmp(t[8], "area") || !box4(t + 9, &f->sax[i], &f->say[i], &f->saw[i], &f->sah[i]))))
      return fail(c, "switch N X Y W H POSITIONS DEFAULT [area X Y W H]");
    if (n == 8) {                       /* the area is the box */
      f->sax[i] = f->swx[i]; f->say[i] = f->swy[i]; f->saw[i] = f->sww[i]; f->sah[i] = f->swh[i];
    }
    if (switch_index(f, (int)num) >= 0)
      return fail(c, "duplicate switch");
    if (f->swx[i] < 0 || f->swy[i] < 0 || edge_exceeds(f->swx[i] + f->sww[i], f->w) ||
        edge_exceeds(f->swy[i] + f->swh[i], f->h) || f->sax[i] < 0 || f->say[i] < 0 ||
        edge_exceeds(f->sax[i] + f->saw[i], f->w) || edge_exceeds(f->say[i] + f->sah[i], f->h))
      return fail(c, "switch outside the face");
    if (f->sax[i] > f->swx[i] || f->say[i] > f->swy[i] || edge_exceeds(f->swx[i] + f->sww[i], f->sax[i] + f->saw[i]) ||
        edge_exceeds(f->swy[i] + f->swh[i], f->say[i] + f->sah[i]))
      return fail(c, "a switch's area must hold its box");
    f->sw_number[i] = (int)num;
    f->sw_positions[i] = (int)positions;
    f->sw_default[i] = (int)def;
    f->switches++;
    return true;
  }
  if (*have_size && !strcmp(k, "switchlabel") && n == 7) {
    double num, pos;
    int at = f->labels;
    if (at == NP_FACE_MAX_SWITCHES * NP_FACE_MAX_POSITIONS)
      return fail(c, "too many switchlabel statements");
    if (!number(t[1], 0, NP_FACE_MAX_SWITCHES - 1, &num) || num != floor(num) ||
        !number(t[2], 0, NP_FACE_MAX_POSITIONS - 1, &pos) || pos != floor(pos))
      return fail(c, "switchlabel N P X Y W H");
    if (!box4(t + 3, &f->lbl_x[at], &f->lbl_y[at], &f->lbl_w[at], &f->lbl_h[at]) ||
        f->lbl_w[at] < 1 || f->lbl_h[at] < 1)
      return fail(c, "switchlabel N P X Y W H");
    if (f->lbl_x[at] < 0 || f->lbl_y[at] < 0 ||
        f->lbl_x[at] + f->lbl_w[at] > f->w || f->lbl_y[at] + f->lbl_h[at] > f->h)
      return fail(c, "switchlabel outside the face");
    f->lbl_n[at] = (int)num;
    f->lbl_p[at] = (int)pos;
    f->labels++;
    return true;
  }
  if (*have_size && !strcmp(k, "when") && n >= 6 && !strcmp(t[1], "key")) {
    /* Saturn: "when key CODE STATE item": the item is drawn only while key CODE
     * is pressed (STATE 1) or is not (0). The key must be declared first, with
     * a cover that holds the item: that is checked at the end of np_face_load,
     * when the fonts are there to measure text. */
    double code, pos;
    int i = number(t[2], -FACE_MAX_KEY_CODE, FACE_MAX_KEY_CODE, &code) && code == floor(code)
                ? key_index(f, (int)code) : -1;
    if (i < 0)
      return fail(c, "when key CODE STATE: key CODE must be declared first");
    if (!number(t[3], 0, 1, &pos) || pos != floor(pos))
      return fail(c, "when key CODE STATE: STATE is 0 (up) or 1 (down)");
    if (q[4] || (strcmp(t[4], "rect") && strcmp(t[4], "ellipse") && strcmp(t[4], "line") &&
                 strcmp(t[4], "text") && strcmp(t[4], "path")))
      return fail(c, "when key takes a rect, ellipse, line, text or path");
    if (!f->key_cover[i][2])
      return fail(c, "a key with a when key item needs cover X Y W H");
    size_t before = f->item_count;
    if (!statement(c, f, t + 4, q + 4, n - 4, have_version, have_size))
      return false;
    if (f->item_count != before + 1)
      return fail(c, "when key takes one drawing statement");
    face_item *it = &f->items[before];
    if (it->compact_group && it->compact_group != f->key_group[i])
      return fail(c, "when key artwork must use its key's compact group");
    it->compact_group = f->key_group[i];
    it->when_key = true;
    it->key = (int)code;
    it->key_state = (int)pos;
    if (pos == 1)
      f->key_down[i] = true;
    it->line = c->line;
    return true;
  }
  if (*have_size && !strcmp(k, "when") && n >= 4) {
    double num, pos;
    int i = number(t[1], 0, NP_FACE_MAX_SWITCHES - 1, &num) && num == floor(num)
                ? switch_index(f, (int)num) : -1;
    if (i < 0)
      return fail(c, "when N P: switch N must be declared first");
    if (!number(t[2], 0, f->sw_positions[i] - 1, &pos) || pos != floor(pos))
      return fail(c, "when N P: no such position");
    if (q[3] || (strcmp(t[3], "rect") && strcmp(t[3], "ellipse") && strcmp(t[3], "line")))
      return fail(c, "when N P takes a rect, ellipse or line");
    size_t before = f->item_count;
    if (!statement(c, f, t + 3, q + 3, n - 3, have_version, have_size))
      return false;
    if (f->item_count != before + 1)
      return fail(c, "when N P takes one drawing statement");
    face_item *it = &f->items[before];
    /* Only the switch's area is repainted when it moves: the item must lie in it. */
    double x0 = it->w < 0 ? it->x + it->w : it->x, x1 = it->w < 0 ? it->x : it->x + it->w;
    double y0 = it->h < 0 ? it->y + it->h : it->y, y1 = it->h < 0 ? it->y : it->y + it->h;
    double pad = it->kind == NP_FACE_LINE ? it->width / 2 : 0;
    if (x0 - pad < f->sax[i] || y0 - pad < f->say[i] || x1 + pad > f->sax[i] + f->saw[i] ||
        y1 + pad > f->say[i] + f->sah[i])
      return fail(c, "a when item must lie inside its switch's area");
    it->when = (int)num + 1;
    it->when_position = (int)pos;
    return true;
  }
  if (!*have_version) {
    if (strcmp(k, "face") || n != 2 || strcmp(t[1], "1"))
      return fail(c, "first statement must be: face 1");
    *have_version = true;
    return true;
  }
  if (!strcmp(k, "size") && n == 3) {
    if (*have_size || !number(t[1], 16, FACE_MAX_DESIGN, &f->w) ||
        !number(t[2], 16, FACE_MAX_DESIGN, &f->h))
      return fail(c, "bad or duplicate size");
    *have_size = true;
    return true;
  }
  if (!*have_size)
    return fail(c, "size must follow face 1");
  if (!strncmp(k, "compact-", 8))
    return compact_directive(c, f, t, q, n);
  if (!strcmp(k, "aspect")) {
    if (n == 2 && !strcmp(t[1], "free")) {
      f->amin = 0;
      f->amax = HUGE_VAL;
      return true;
    }
    if (n != 3)
      return fail(c, "aspect MIN MAX or aspect free");
    if (!number(t[1], 0.1, 10, &f->amin) || !number(t[2], f->amin, 10, &f->amax) ||
        f->amin > 1 || f->amax < 1)
      return fail(c, "aspect must be MIN <= 1 <= MAX");
    return true;
  }
  if (!strcmp(k, "color") && n == 3) {
    if (f->colors == FACE_MAX_COLORS || strlen(t[1]) >= 32 || t[1][0] == '#')
      return fail(c, "bad colour name or too many colours");
    for (int i = 0; i < f->colors; i++)
      if (!strcmp(f->color_name[i], t[1]))
        return fail(c, "duplicate colour name");
    if (!hex_color(t[2], &f->color_value[f->colors]))
      return fail(c, "colour must be #RRGGBB or #RRGGBBAA");
    strcpy(f->color_name[f->colors++], t[1]);
    return true;
  }
  if (!strcmp(k, "background") && n == 2)
    return color(f, t[1], &f->background) ? true : fail(c, "unknown colour");
  if (!strcmp(k, "matrix") && n == 3) {
    /* Saturn: the display is a dot matrix of COLS x ROWS dots that fills the
     * display rectangle; a dot takes W / COLS x H / ROWS design pixels, whole
     * numbers (the Zoomxy of a Saturn KML). */
    double cols, rows;
    if (f->cols || !f->has_display || !number(t[1], 1, 1024, &cols) || cols != floor(cols) ||
        !number(t[2], 1, 1024, &rows) || rows != floor(rows))
      return fail(c, "matrix COLS ROWS (once, after display)");
    if (fmod(f->dw, cols) != 0 || fmod(f->dh, rows) != 0 || f->dw / cols < 1 || f->dh / rows < 1)
      return fail(c, "matrix COLS ROWS must divide the display into whole pixels");
    f->cols = (int)cols;
    f->rows = (int)rows;
    return true;
  }
  if (!strcmp(k, "compact") && n == 5) {
    /* Saturn: the view without the bezel: this rectangle, the display and the
     * keyboard. np_face_set_compact() resolves it in place of the whole face. */
    if (f->has_compact || !box4(t + 1, &f->cx, &f->cy, &f->cw2, &f->ch2) || f->cw2 < 16 || f->ch2 < 16)
      return fail(c, "compact X Y W H (once)");
    if (f->cx < 0 || f->cy < 0 || f->cx + f->cw2 > f->w || f->cy + f->ch2 > f->h)
      return fail(c, "compact outside the face");
    f->has_compact = true;
    return true;
  }
  if (!strcmp(k, "font") && n == 3 && q[2]) {
    int w = weight(t[1]);
    if (w < 0)
      return fail(c, "font must be regular, bold or medium");
    if (f->font[w])
      return fail(c, "duplicate font");
    if (!(f->font[w] = sibling(c->path, t[2])))
      return fail(c, "font must be a plain file name beside the face");
    return true;
  }
  if (!strcmp(k, "stretch-rounding")) {
    if (n != 2 || q[1] || (strcmp(t[1], "natural") && strcmp(t[1], "exact")))
      return fail(c, "stretch-rounding natural or exact");
    f->exact_stretch = !strcmp(t[1], "exact");
    return true;
  }
  if (!strcmp(k, "stretch-anchor")) {
    stretch_anchor *anchor = &f->current_stretch;
    if (n == 2 && !q[1] && !strcmp(t[1], "none")) {
      anchor->active = false;
      return true;
    }
    if (n < 3 || q[1] || q[2] ||
        !number(t[1], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &anchor->x) ||
        !number(t[2], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &anchor->y))
      return fail(c, "expected stretch-anchor X Y or stretch-anchor none");
    anchor->active = true;
    anchor->compact_x = anchor->x;
    anchor->compact_y = anchor->y;
    anchor->destination_x = false;
    if (n == 3) return true;
    if (n == 5 && !q[3] && !strcmp(t[3], "compact-x")) {
      anchor->destination_x = true;
    } else if (n != 6 || q[3] || strcmp(t[3], "compact") || q[5] ||
               !number(t[5], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &anchor->compact_y)) {
      return fail(c, "expected stretch-anchor X Y [compact X Y or compact-x X]");
    }
    if (q[4] || !number(t[4], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &anchor->compact_x))
      return fail(c, "expected a compact coordinate after stretch-anchor X Y");
    return true;
  }
  if (!strcmp(k, "tag") && n == 2) {
    static const char *const names[] = {"none", "frame", "panel", "legend", "display-frame", "overlay-up", "overlay-down"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++)
      if (!strcmp(t[1], names[i])) {
        f->cur_tag = i;
        return true;
      }
    return fail(c, "unknown face tag");
  }
  if ((!strcmp(k, "rect") || !strcmp(k, "ellipse")) && n >= 5) {
    face_item *it = add_item(f);
    if (!it)
      return fail(c, "too many items");
    it->kind = k[0] == 'r' ? NP_FACE_RECT : NP_FACE_ELLIPSE;
    if (!box4(t + 1, &it->x, &it->y, &it->w, &it->h))
      return fail(c, "bad rectangle");
    return paint_clauses(c, f, it, t, n, 5, it->kind == NP_FACE_RECT);
  }
  /* "path COLOUR [texture ...] [uniform AX AY] CMD...", continued by "path+ CMD..." lines
   * (a line holds 64 tokens): a filled outline, nonzero winding. */
  if (!strcmp(k, "path") && n >= 2) {
    face_item *it = add_item(f);
    if (!it)
      return fail(c, "too many items");
    it->kind = NP_FACE_PATH;
    if (!color(f, t[1], &it->fill))
      return fail(c, "unknown path colour");
    int i = 2;
    if (i < n && !strcmp(t[i], "texture") && !texture_clause(c, f, &it->texture, t, n, &i))
      return false;
    if (i < n && !strcmp(t[i], "uniform")) {
      if (i + 2 >= n || !number(t[i + 1], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->ux) ||
          !number(t[i + 2], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->uy))
        return fail(c, "bad uniform anchor");
      it->uniform = true;
      i += 3;
    }
    return path_commands(c, it, t, i, n);
  }
  if (!strcmp(k, "path+") && n >= 2) {
    face_item *it = f->item_count ? &f->items[f->item_count - 1] : NULL;
    if (!it || it->kind != NP_FACE_PATH)
      return fail(c, "path+ continues a path");
    if (f->current_group && f->current_group != it->compact_group)
      return fail(c, "path+ must use the path's compact group");
    return path_commands(c, it, t, 1, n);
  }
  if (!strcmp(k, "line") && (n == 7 || n == 10)) {
    face_item *it = add_item(f);
    double x1, y1, x2, y2;
    if (!it)
      return fail(c, "too many items");
    it->kind = NP_FACE_LINE;
    if (!number(t[1], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &x1) ||
        !number(t[2], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &y1) ||
        !number(t[3], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &x2) ||
        !number(t[4], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &y2) ||
        !number(t[5], 0.01, 256, &it->width) || !color(f, t[6], &it->fill))
      return fail(c, "line X1 Y1 X2 Y2 WIDTH COLOUR [uniform AX AY]");
    it->x = x1; it->y = y1; it->w = x2 - x1; it->h = y2 - y1;
    if (n == 10) {      /* traced script keeps its shape */
      if (strcmp(t[7], "uniform") ||
          !number(t[8], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->ux) ||
          !number(t[9], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->uy))
        return fail(c, "line X1 Y1 X2 Y2 WIDTH COLOUR [uniform AX AY]");
      it->uniform = true;
    }
    return true;
  }
  if (!strcmp(k, "text") && n >= 7 && n <= 13 && q[n - 1]) {
    face_item *it = add_item(f);
    if (!it)
      return fail(c, "too many items");
    it->kind = NP_FACE_TEXT;
    if (!number(t[1], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->x) ||
        !number(t[2], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->y) ||
        !number(t[3], 1, 512, &it->size) || !color(f, t[4], &it->fill))
      return fail(c, "text X Y SIZE COLOUR ALIGN [bold|medium] [yscale FACTOR] [uniform AX AY] \"TEXT\"");
    if (!strcmp(t[5], "left")) it->align = NP_FACE_ALIGN_LEFT;
    else if (!strcmp(t[5], "center")) it->align = NP_FACE_ALIGN_CENTER;
    else if (!strcmp(t[5], "right")) it->align = NP_FACE_ALIGN_RIGHT;
    else return fail(c, "align must be left, center or right");
    int i = 6;
    it->bold = NP_FACE_REGULAR;
    if (i < n - 1 && weight(t[i]) >= 1)
      it->bold = weight(t[i++]);
    it->yscale = 1;
    if (i < n - 1 && !strcmp(t[i], "yscale")) {
      if (i + 1 >= n - 1 || !number(t[i + 1], 0.25, 4, &it->yscale))
        return fail(c, "bad text yscale (expected 0.25 to 4)");
      i += 2;
    }
    if (i < n - 1 && !strcmp(t[i], "uniform")) {
      /* The anchor (X, Y) is placed at s about (AX, AY), which maps like a
       * point: the pieces of one legend, sharing (AX, AY), keep their
       * spacing at any stretch. */
      if (i + 2 >= n - 1 || !number(t[i + 1], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->ux) ||
          !number(t[i + 2], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &it->uy))
        return fail(c, "bad uniform anchor");
      it->uniform = true;
      i += 3;
    }
    if (i != n - 1)
      return fail(c, "expected optional weight, yscale, and uniform clauses in that order");
    if (!*t[n - 1] || strlen(t[n - 1]) > 256 || !(it->text = dup(t[n - 1])))
      return fail(c, "text must be 1-256 bytes");
    return true;
  }
  if (!strcmp(k, "key")) {
    double code;
    if (f->keys == NP_FACE_MAX_KEYS)
      return fail(c, "too many keys");
    int i = f->keys;
    double *shade = f->key_cover[i];
    f->key_travel[i] = -5; /* A pressed cap moves up by default. */
    if ((n != 6 && n != 11 && n != 13) ||
        !number(t[1], -FACE_MAX_KEY_CODE, FACE_MAX_KEY_CODE, &code) || code != floor(code) ||
        !box4(t + 2, &f->kx[i], &f->ky[i], &f->kw[i], &f->kh[i]) ||
        f->kw[i] < 1 || f->kh[i] < 1 ||
        (n >= 11 && (strcmp(t[6], "cover") ||
                     !box4(t + 7, shade, shade + 1, shade + 2, shade + 3) ||
                     shade[2] < 1 || shade[3] < 1)) ||
        (n == 13 && (strcmp(t[11], "travel") ||
                     !number(t[12], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &f->key_travel[i]))))
      return fail(c, "key CODE X Y W H [cover X Y W H [travel DY]]");
    for (int j = 0; j < i; j++)
      if (f->key_code[j] == (int)code)
        return fail(c, "duplicate key code");
    f->key_group[i] = f->current_group;
    f->key_code[i] = (int)code;
    f->keys++;
    return true;
  }
  if (!strcmp(k, "paper") && n == 5) {
    if (f->has_paper || !box4(t + 1, &f->px, &f->py, &f->pw, &f->ph) || f->pw < 8 || f->ph < 8)
      return fail(c, "paper X Y W H (once)");
    f->has_paper = true;
    return true;
  }
  if (!strcmp(k, "paperbutton") && n == 5) {
    /* The printer's own button (the Topcats', right of the printer), which
     * clears the paper: hit-tested like a key, but it sends no key code
     *. */
    if (f->has_paper_button || !box4(t + 1, &f->pbx, &f->pby, &f->pbw, &f->pbh) ||
        f->pbw < 2 || f->pbh < 2)
      return fail(c, "paperbutton X Y W H (once)");
    f->has_paper_button = true;
    return true;
  }
  if (!strcmp(k, "display") && (n == 7 || n == 9 || n == 11)) {
    if (f->has_display || !box4(t + 1, &f->dx, &f->dy, &f->dw, &f->dh) ||
        f->dw < 8 || f->dh < 8 || !color(f, t[5], &f->lcd_bg) ||
        !color(f, t[6], &f->lcd_fg))
      return fail(c, "display X Y W H BG FG (once)");
    f->magnify_left = f->dx;
    f->magnify_right = f->dx + f->dw;
    if (n >= 9 &&
        (!number(t[7], 0, FACE_MAX_DESIGN, &f->magnify_top) ||
         !number(t[8], 1, FACE_MAX_DESIGN, &f->magnify_bottom)))
      return fail(c, "display magnification bounds: TOP BOTTOM");
    if (n == 11 &&
        (!number(t[9], 0, FACE_MAX_DESIGN, &f->magnify_left) ||
         !number(t[10], 1, FACE_MAX_DESIGN, &f->magnify_right)))
      return fail(c, "display magnification bounds: TOP BOTTOM LEFT RIGHT");
    f->display_group = f->current_group;
    f->has_display = true;
    return true;
  }
  if (!strcmp(k, "digits") && n == 6) {
    double count;
    if (f->digits || !number(t[1], 1, 15, &count) || count != floor(count) ||
        !number(t[2], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &f->gx) ||
        !number(t[3], -FACE_MAX_DESIGN, FACE_MAX_DESIGN, &f->gy) ||
        !number(t[4], 2, 512, &f->cw) || !number(t[5], 2, 512, &f->ch))
      return fail(c, "digits COUNT X Y CELLW CELLH (once)");
    f->digits = (int)count;
    return true;
  }
  if (!strcmp(k, "segment") && n >= 8 && (n - 2) % 2 == 0) {
    if (strlen(t[1]) != 1 || t[1][0] < 'a' || t[1][0] >= 'a' + NP_FACE_MAX_SEGMENTS)
      return fail(c, "segment letter a-q");
    int bit = t[1][0] - 'a';
    np_face_polygon *p = &f->seg[bit];
    if (f->has_seg[bit] || (n - 2) / 2 > NP_FACE_MAX_POINTS)
      return fail(c, "duplicate segment or too many points");
    p->count = (n - 2) / 2;
    for (int i = 0; i < p->count; i++)
      if (!number(t[2 + 2 * i], -512, 512, &p->x[i]) ||
          !number(t[3 + 2 * i], -512, 512, &p->y[i]))
        return fail(c, "bad segment point");
    f->has_seg[bit] = true;
    return true;
  }
  /* "hole LETTER x y ...": a ring cut from the segment LETTER (after its "segment" line), filled
   * even-odd with the outline (the HP-19C roundel's counters). Old faces have none. */
  if (!strcmp(k, "hole") && n >= 8 && (n - 2) % 2 == 0) {
    if (strlen(t[1]) != 1 || t[1][0] < 'a' || t[1][0] >= 'a' + NP_FACE_MAX_SEGMENTS)
      return fail(c, "hole letter a-q");
    int bit = t[1][0] - 'a';
    np_face_polygon *p = &f->seg[bit];
    if (!f->has_seg[bit] || p->holes == NP_FACE_MAX_HOLES || (n - 2) / 2 > NP_FACE_MAX_POINTS)
      return fail(c, "hole needs its segment first, at most NP_FACE_MAX_HOLES holes, and too many points");
    int h = p->holes, m = (n - 2) / 2;
    p->hole_count[h] = m;
    for (int i = 0; i < m; i++)
      if (!number(t[2 + 2 * i], -512, 512, &p->hole_x[h][i]) ||
          !number(t[3 + 2 * i], -512, 512, &p->hole_y[h][i]))
        return fail(c, "bad hole point");
    p->holes++;
    return true;
  }
  if (!strcmp(k, "annunciator") && n >= 8 && q[n - 1]) {
    double index;
    int i = f->anns;
    /* Saturn: an optional weight before the text ("annunciator N ... bold
     * "TEXT""): the annunciators of a Saturn calculator are LCD segments, drawn
     * heavier than print. N is 0..NP_FACE_MAX_ANN here; its range by the kind of
     * face is checked at the end of np_face_load. */
    if (i == NP_FACE_MAX_ANN || !number(t[1], 0, NP_FACE_MAX_ANN, &index) ||
        index != floor(index) ||
        !box4(t + 2, &f->ax[i], &f->ay[i], &f->aw[i], &f->ah[i]) ||
        !number(t[6], 1, 256, &f->asz[i]))
      return fail(c, "annunciator N X Y W H SIZE [bold|medium] [yscale FACTOR] \"TEXT\"");
    int field = 7;
    f->abold[i] = field < n - 1 && weight(t[field]) >= 0;
    if (f->abold[i])
      field++;
    f->ayscale[i] = 1;
    if (field < n - 1 && !strcmp(t[field], "yscale")) {
      if (field + 1 >= n - 1 || !number(t[field + 1], 0.25, 4, &f->ayscale[i]))
        return fail(c, "bad annunciator yscale (expected 0.25 to 4)");
      field += 2;
    }
    if (field != n - 1)
      return fail(c, "annunciator N X Y W H SIZE [bold|medium] [yscale FACTOR] \"TEXT\"");
    for (int j = 0; j < i; j++)
      if (f->ann_index[j] == (int)index)
        return fail(c, "duplicate annunciator");
    if (!*t[n - 1] || strlen(t[n - 1]) > 32 || !(f->atext[i] = dup(t[n - 1])))
      return fail(c, "annunciator text must be 1-32 bytes");
    f->ann_group[i] = f->current_group;
    f->ann_index[i] = (int)index;
    f->anns++;
    return true;
  }
  return fail(c, "unknown statement or wrong number of fields");
}

/* Saturn: an item's bounds in design units: its box, a line's grown by half
 * its width, a path's over its vertices and controls, and a text's: its
 * advance and an em around its anchor. */
static void item_bounds(const np_face *f, const face_item *it, double *x0, double *y0,
                        double *x1, double *y1) {
  if (it->kind == NP_FACE_TEXT) {
    double w = np_face_text_width(f, it->text, it->size);
    *x0 = it->x - w * (it->align == NP_FACE_ALIGN_CENTER ? 0.5 : it->align == NP_FACE_ALIGN_RIGHT ? 1 : 0);
    *x1 = *x0 + w;
    *y0 = it->y - it->size * it->yscale;
    *y1 = it->y + it->size * it->yscale;
  } else if (it->kind == NP_FACE_PATH) {
    *x0 = *y0 = 1e30;
    *x1 = *y1 = -1e30;
    for (int i = 0; i < it->path_count; i++) {
      const np_face_path_vertex *p = &it->path[i];
      /* a line has no control point: the vertex carries 0 there, as the rasteriser reads it */
      double xs[3] = {p->x, p->type >= NP_FACE_PATH_QUAD ? p->cx : p->x, p->type == NP_FACE_PATH_CUBIC ? p->cx1 : p->x};
      double ys[3] = {p->y, p->type >= NP_FACE_PATH_QUAD ? p->cy : p->y, p->type == NP_FACE_PATH_CUBIC ? p->cy1 : p->y};
      for (int k = 0; k < 3; k++) {
        *x0 = fmin(*x0, xs[k]); *y0 = fmin(*y0, ys[k]);
        *x1 = fmax(*x1, xs[k]); *y1 = fmax(*y1, ys[k]);
      }
    }
  } else {
    double pad = it->kind == NP_FACE_LINE ? it->width / 2 : 0;
    *x0 = (it->w < 0 ? it->x + it->w : it->x) - pad;
    *y0 = (it->h < 0 ? it->y + it->h : it->y) - pad;
    *x1 = (it->w < 0 ? it->x : it->x + it->w) + pad;
    *y1 = (it->h < 0 ? it->y : it->y + it->h) + pad;
  }
}

static bool compact_box(parse_ctx *c, const np_face *f, int group, const char *element,
                        double x, double y, double w, double h, bool must_fit) {
  const compact_group *g = &f->groups[group];
  x += g->dx;
  y += g->dy;
  if (g->action_line)
    c->line = g->action_line;
  if (g->hide)
    return fail(c, "compact-hide cannot hide %s", element);
  if (must_fit && (x < f->cx || y < f->cy || x + w > f->cx + f->cw2 || y + h > f->cy + f->ch2))
    return fail(c, "%s lies outside the compact rectangle", element);
  const double starts[] = {x, y}, ends[] = {x + w, y + h};
  for (int axis = 0; axis < 2; axis++) {
    const compact_band *b = &f->collapse[axis];
    if (b->line && starts[axis] < b->start + b->length && ends[axis] > b->start) {
      c->line = b->line;
      return fail(c, "compact-collapse intersects %s", element);
    }
  }
  return true;
}

static bool validate_compact(parse_ctx *c, const np_face *f) {
  int end_line = c->line;
  if (!f->has_compact && (f->group_count || f->collapse[0].line || f->collapse[1].line))
    return fail(c, "compact directives require compact X Y W H");
  if (!f->has_compact)
    return true;
  const double start[] = {f->cx, f->cy}, length[] = {f->cw2, f->ch2};
  for (int axis = 0; axis < 2; axis++) {
    const compact_band *b = &f->collapse[axis];
    if (b->line && (b->start < start[axis] || b->start + b->length > start[axis] + length[axis] ||
                   length[axis] - b->length < NP_FACE_MIN_SIZE)) {
      c->line = b->line;
      return fail(c, "compact-collapse must lie inside the crop and leave at least %d pixels", NP_FACE_MIN_SIZE);
    }
  }
  #define BOX(group, name, x, y, w, h, fit) \
    do { \
      c->line = end_line; \
      if (!compact_box(c, f, group, name, x, y, w, h, fit)) return false; \
    } while (0)
  BOX(f->display_group, "the display", f->dx, f->dy, f->dw, f->dh, true);
  for (int i = 0; i < f->keys; i++) {
    BOX(f->key_group[i], "a key", f->kx[i], f->ky[i], f->kw[i], f->kh[i], true);
    const double *cover = f->key_cover[i];
    if (cover[2])
      BOX(f->key_group[i], "a key cover", cover[0], cover[1], cover[2], cover[3], false);
  }
  for (int i = 0; i < f->anns; i++) {
    if (f->digits && f->ann_group[i]) {
      c->line = end_line;
      return fail(c, "digit-display annunciators follow the display's compact group");
    }
    int group = f->digits ? f->display_group : f->ann_group[i];
    BOX(group, "an annunciator", f->ax[i], f->ay[i], f->aw[i], f->ah[i], false);
  }
  if (f->magnify_bottom)
    BOX(f->display_group, "the magnified display", f->magnify_left, f->magnify_top,
        f->magnify_right - f->magnify_left, f->magnify_bottom - f->magnify_top, false);
  if (f->has_paper)
    BOX(0, "the paper", f->px, f->py, f->pw, f->ph, false);
  if (f->has_paper_button)
    BOX(0, "the paper button", f->pbx, f->pby, f->pbw, f->pbh, false);
  for (int i = 0; i < f->switches; i++)
    BOX(0, "a switch area", f->sax[i], f->say[i], f->saw[i], f->sah[i], false);
  for (int i = 0; i < f->labels; i++)
    BOX(0, "a switch label", f->lbl_x[i], f->lbl_y[i], f->lbl_w[i], f->lbl_h[i], false);
  #undef BOX
  c->line = end_line;
  return true;
}

static bool read_font(const char *path, unsigned char **data, size_t *size) {
  FILE *in = fopen(path, "rb");
  if (!in)
    return false;
  unsigned char *buf = malloc(FACE_MAX_FONT + 1);
  size_t n = buf ? fread(buf, 1, FACE_MAX_FONT + 1, in) : 0;
  fclose(in);
  if (!buf || n < 12 || n > FACE_MAX_FONT) {
    free(buf);
    return false;
  }
  *data = buf;
  *size = n;
  return true;
}

np_face *np_face_load(const char *path, char *error, size_t error_size) {
  parse_ctx c = {path ? path : "(null)", 0, error, error_size};
  if (error && error_size)
    error[0] = 0;
  if (!path) {
    fail(&c, "no path");
    return NULL;
  }
  FILE *in = fopen(path, "rb");
  if (!in) {
    fail(&c, "cannot open face");
    return NULL;
  }
  char *text = malloc(FACE_MAX_FILE + 1);
  size_t size = text ? fread(text, 1, FACE_MAX_FILE + 1, in) : 0;
  fclose(in);
  np_face *f = text ? calloc(1, sizeof *f) : NULL;
  if (!f || size > FACE_MAX_FILE) {
    free(text);
    free(f);
    fail(&c, size > FACE_MAX_FILE ? "face file too large" : "out of memory");
    return NULL;
  }
  text[size] = 0;
  f->exact_stretch = FACE_EXACT_STRETCH;
  f->amin = f->amax = 1;
  bool have_version = false, have_size = false, ok = true;
  char *line = text;
  while (ok && line && *line) {
    char *next = strchr(line, '\n');
    if (next)
      *next++ = 0;
    c.line++;
    char *tok[FACE_MAX_TOKENS];
    bool quoted[FACE_MAX_TOKENS];
    int n = tokenize(line, tok, quoted);
    if (n < 0)
      ok = fail(&c, "unterminated string or too many fields");
    else if (n)
      ok = statement(&c, f, tok, quoted, n, &have_version, &have_size);
    line = next;
  }
  free(text);
  if (ok && !have_size)
    ok = fail(&c, "missing face 1 / size");
  if (ok && (!f->has_display || !(f->digits || f->cols) || !f->keys))
    ok = fail(&c, "a face needs display, digits and at least one key");
  if (ok && f->cols && f->digits)
    ok = fail(&c, "a face has a dot matrix or digits, not both");
  /* Saturn: the annunciators of a dot matrix face are numbered as the KML's
   * "Annunciator N" blocks are, from 1; a face with digits keeps 0..NP_FACE_MAX_ANN - 1. */
  for (int i = 0; ok && i < f->anns; i++)
    if (f->ann_index[i] < (f->cols ? 1 : 0) || f->ann_index[i] > NP_FACE_MAX_ANN - (f->cols ? 0 : 1))
      ok = fail(&c, f->cols ? "the annunciators of a dot matrix face are numbered as a KML's are, from 1"
                             : "annunciator N X Y W H SIZE \"TEXT\": N is 0..63");
  if (ok && !f->font[0])
    ok = fail(&c, "a face needs a regular font");
  for (int i = 0; ok && i < f->keys; i++) {
    if (f->kx[i] < 0 || f->ky[i] < 0 || f->kx[i] + f->kw[i] > f->w ||
        f->ky[i] + f->kh[i] > f->h)
      ok = fail(&c, "key outside the face");
    const double *shade = f->key_cover[i];
    if (shade[0] < 0 || shade[1] < 0 || shade[0] + shade[2] > f->w || shade[1] + shade[3] > f->h)
      ok = fail(&c, "key cover outside the face");
  }
  if (ok && (f->dx < 0 || f->dy < 0 || f->dx + f->dw > f->w || f->dy + f->dh > f->h))
    ok = fail(&c, "display outside the face");
  if (ok)
    ok = validate_compact(&c, f);
  if (ok && f->magnify_bottom &&
      (f->magnify_left > f->dx || f->magnify_right < f->dx + f->dw ||
       f->magnify_right > f->w || f->magnify_top > f->dy ||
       f->magnify_bottom < f->dy + f->dh || f->magnify_bottom > f->h || f->anns))
    ok = fail(&c, "magnification bounds must contain the display and require no annunciators");
  if (ok && f->has_paper && (f->px < 0 || f->py < 0 || f->px + f->pw > f->w || f->py + f->ph > f->h))
    ok = fail(&c, "paper outside the face");
  if (ok && f->has_paper_button &&
           (f->pbx < 0 || f->pby < 0 || f->pbx + f->pbw > f->w || f->pby + f->pbh > f->h))
    ok = fail(&c, "paperbutton outside the face");
  /* The labels, once every switch and key is known: each belongs to a
   * declared switch, selects one of its positions, may not repeat, and may
   * not take the knob's, another switch's or a key's click. */
  for (int l = 0; ok && l < f->labels; l++) {
    int i = switch_index(f, f->lbl_n[l]);
    if (i < 0)
      ok = fail(&c, "switchlabel N P: no such switch");
    else if (f->lbl_p[l] >= f->sw_positions[i])
      ok = fail(&c, "switchlabel N P: no such position");
    else if (f->swl[i][f->lbl_p[l]])
      ok = fail(&c, "switchlabel N P: duplicate");
    else {
      f->swl[i][f->lbl_p[l]] = true;
      f->swlx[i][f->lbl_p[l]] = f->lbl_x[l];
      f->swly[i][f->lbl_p[l]] = f->lbl_y[l];
      f->swlw[i][f->lbl_p[l]] = f->lbl_w[l];
      f->swlh[i][f->lbl_p[l]] = f->lbl_h[l];
      double lx = f->lbl_x[l], ly = f->lbl_y[l], lw = f->lbl_w[l], lh = f->lbl_h[l];
      if (lx < f->swx[i] + f->sww[i] && f->swx[i] < lx + lw &&
          ly < f->swy[i] + f->swh[i] && f->swy[i] < ly + lh)
        ok = fail(&c, "switchlabel overlaps the switch");
      for (int j = 0; j < f->keys; j++)
        if (lx < f->kx[j] + f->kw[j] && f->kx[j] < lx + lw &&
            ly < f->ky[j] + f->kh[j] && f->ky[j] < ly + lh)
          ok = fail(&c, "switchlabel overlaps a key");
      for (int j = 0; j < f->switches; j++)
        if (j != i && lx < f->swx[j] + f->sww[j] && f->swx[j] < lx + lw &&
            ly < f->swy[j] + f->swh[j] && f->swy[j] < ly + lh)
          ok = fail(&c, "switchlabel overlaps another switch");
    }
  }
  /* Every label target must select exactly one position. */
  for (int a = 0; ok && a < f->labels; a++)
    for (int b = a + 1; ok && b < f->labels; b++)
      if (f->lbl_x[a] < f->lbl_x[b] + f->lbl_w[b] &&
          f->lbl_x[b] < f->lbl_x[a] + f->lbl_w[a] &&
          f->lbl_y[a] < f->lbl_y[b] + f->lbl_h[b] &&
          f->lbl_y[b] < f->lbl_y[a] + f->lbl_h[a])
        ok = fail(&c, "switch labels overlap");
  if (ok && f->digits &&
           (f->gx < f->dx || f->gy < f->dy || edge_exceeds(f->gx + f->digits * f->cw, f->dx + f->dw) ||
            edge_exceeds(f->gy + f->ch, f->dy + f->dh)))
    ok = fail(&c, "digits outside the display");
  for (int i = 0; ok && i < NP_FACE_WEIGHTS; i++)
    if (f->font[i] && !read_font(f->font[i], &f->font_data[i], &f->font_size[i]))
      ok = fail(&c, "cannot read font file");
  if (ok && !np_face_fonts_valid(f, error, error_size))
    ok = false;
  /* Saturn: a "when key" item lies inside its key's cover, the rectangle
   * that is repainted while the key is pressed. */
  for (size_t i = 0; ok && i < f->item_count; i++) {
    const face_item *it = &f->items[i];
    double x0, y0, x1, y1;
    if (!it->when_key)
      continue;
    item_bounds(f, it, &x0, &y0, &x1, &y1);
    int k = key_index(f, it->key);
    const double *cover = f->key_cover[k];
    if (it->key_state) {
      y0 += f->key_travel[k];
      y1 += f->key_travel[k];
    }
    if (x0 < cover[0] || y0 < cover[1] || x1 > cover[0] + cover[2] || y1 > cover[1] + cover[3]) {
      c.line = it->line;
      ok = fail(&c, "when key item of key %d lies outside its cover (%.0f %.0f %.0f %.0f within %.0f %.0f %.0f %.0f)",
                it->key, x0, y0, x1, y1, cover[0], cover[1], cover[0] + cover[2], cover[1] + cover[3]);
    }
  }
  if (!ok) {
    np_face_free(f);
    return NULL;
  }
  return f;
}

void np_face_free(np_face *f) {
  if (!f)
    return;
  for (size_t i = 0; i < f->item_count; i++) {
    free(f->items[i].text);
    free(f->items[i].path);
    free(f->items[i].texture.light);
  }
  free(f->items);
  for (int i = 0; i < NP_FACE_WEIGHTS; i++) {
    free(f->font[i]);
    free(f->font_data[i]);
  }
  for (int i = 0; i < f->anns; i++)
    free(f->atext[i]);
  free(f);
}

int np_face_design_width(const np_face *f) { return f ? (int)lround(f->compact ? f->cw2 - f->collapse[0].length : f->w) : 0; }
int np_face_design_height(const np_face *f) { return f ? (int)lround(f->compact ? f->ch2 - f->collapse[1].length : f->h) : 0; }
/* A weight the face has no font for falls back to regular (medium:
 *  the Voyagers' shift legends). */
static int font_slot(const np_face *f, int w) {
  return f && w > 0 && w < NP_FACE_WEIGHTS && f->font[w] ? w : NP_FACE_REGULAR;
}

const unsigned char *np_face_font_data(const np_face *f, int bold, size_t *size) {
  int i = font_slot(f, bold);
  if (size)
    *size = f ? f->font_size[i] : 0;
  return f ? f->font_data[i] : NULL;
}

/* Entry i of the face's strings: drawing items (\"\" for non-text), then
 * annunciators; NULL past the end. Used to validate glyph coverage. */
const char *np_face_text(const np_face *f, size_t i, int *bold) {
  if (bold)
    *bold = 0;
  if (!f || i >= f->item_count + (size_t)f->anns)
    return NULL;
  if (i >= f->item_count)
    return f->atext[i - f->item_count];
  if (f->items[i].kind != NP_FACE_TEXT)
    return "";
  if (bold)
    *bold = f->items[i].bold;
  return f->items[i].text;
}

const char *np_face_font(const np_face *f, int bold) {
  return !f ? NULL : f->font[font_slot(f, bold)];
}

int np_face_key_count(const np_face *face) {
  return face ? face->keys : 0;
}

bool np_face_key(const np_face *face, int k, int *code, bool *has_down) {
  if (!face || k < 0 || k >= face->keys)
    return false;
  if (code)
    *code = face->key_code[k];
  if (has_down)
    *has_down = face->key_down[k];
  return true;
}

bool np_face_matrix(const np_face *face, int *cols, int *rows) {
  if (!face || !face->cols)
    return false;
  if (cols)
    *cols = face->cols;
  if (rows)
    *rows = face->rows;
  return true;
}

bool np_face_has_compact(const np_face *face) {
  return face && face->has_compact;
}

void np_face_set_compact(np_face *face, bool on) {
  if (face && face->has_compact && face->compact != on) {
    face->compact = on;
    face->source_width = face->source_height = 0;
  }
}

void np_face_set_source_size(np_face *face, int width, int height) {
  face->source_width = width;
  face->source_height = height;
}

bool np_face_compatible(const np_face *a, const np_face *b, char *error, size_t error_size) {
  const char *why = NULL;
  if (!a || !b)
    why = "missing face";
  else if (a->keys != b->keys)
    why = "the faces have different numbers of keys";
  else if (a->anns != b->anns)
    why = "the faces have different numbers of annunciators";
  else if (a->digits != b->digits)
    why = "the faces have different digit counts";
  else if (a->cols != b->cols || a->rows != b->rows)
    why = "the faces have different dot matrices";
  else if (a->has_paper != b->has_paper)
    why = "one face has paper and the other not";
  else if (a->has_paper_button != b->has_paper_button)
    why = "one face has a paper button and the other not";
  for (int i = 0; !why && i < a->keys; i++) {
    bool found = false;
    for (int j = 0; j < b->keys && !found; j++)
      found = a->key_code[i] == b->key_code[j];
    if (!found)
      why = "the faces have different key codes";
  }
  for (int i = 0; !why && i < a->anns; i++) {
    bool found = false;
    for (int j = 0; j < b->anns && !found; j++)
      found = a->ann_index[i] == b->ann_index[j];
    if (!found)
      why = "the faces have different annunciators";
  }
  for (int bit = 0; !why && bit < NP_FACE_MAX_SEGMENTS; bit++)
    if (a->has_seg[bit] != b->has_seg[bit])
      why = "the faces have different segments";
  if (!why && a->switches != b->switches)
    why = "the faces have different numbers of switches";
  for (int i = 0; !why && i < a->switches; i++) {
    int j = switch_index(b, a->sw_number[i]);
    if (j < 0 || a->sw_positions[i] != b->sw_positions[j] || a->sw_default[i] != b->sw_default[j])
      why = "the faces have different switches";
    /* The twin faces lay their labels out differently (portrait beside the
     * switch, landscape wherever its strip goes), but the same positions
     * must be reachable by their printed names in both. */
    for (int p = 0; !why && p < NP_FACE_MAX_POSITIONS; p++)
      if (a->swl[i][p] != b->swl[j][p])
        why = "one face has switch labels the other lacks";
  }
  if (why && error && error_size)
    snprintf(error, error_size, "%s", why);
  return !why;
}


static bool landscape(const np_face *f) { return f->w >= f->h; }
const np_face *np_face_pick(const np_face *current, const np_face *other, int width,
                            int height) {
  if (!current || !other || width <= 0 || height <= 0 || width == height ||
      landscape(current) == landscape(other))
    return current;
  return (width > height) == landscape(current) ? current : other;
}

/* ---- resolving ------------------------------------------------------- */

typedef struct { double sx, sy, s, ox, oy; bool stretched; } xform;
static double X(const xform *t, double x) { return t->ox + x * t->sx; }
static double Y(const xform *t, double y) { return t->oy + y * t->sy; }
/* Stretched box: both edges map, so adjacent boxes stay adjacent. */
static np_face_box stretched(const xform *t, double x, double y, double w, double h) {
  int x0 = (int)lround(X(t, x)), y0 = (int)lround(Y(t, y));
  int x1 = (int)lround(X(t, x + w)), y1 = (int)lround(Y(t, y + h));
  return (np_face_box){x0, y0, x1 - x0, y1 - y0};
}

/* A single zoom can round the two viewport dimensions in opposite directions.
 * The intervals [(width-.5)/w, (width+.5)/w] and the analogous height
 * interval must overlap for a uniform zoom of this source to be possible. */
static bool rounded_uniform_size(double w, double h, int width, int height) {
  return w > 0 && h > 0 && 2 * fabs(width * h - height * w) <= w + h;
}

/* The design mapped onto a raster: each axis stretches to the raster within
 * the face's aspect limits, and the face is centred in what is left. */
static bool resolve_xform(const np_face *f, int width, int height, xform *t) {
  if (!f || width < NP_FACE_MIN_SIZE || height < NP_FACE_MIN_SIZE ||
      width > NP_FACE_MAX_SIZE || height > NP_FACE_MAX_SIZE)
    return false;
  /* Saturn: the compact rectangle takes the place of the whole face */
  double x0 = f->compact ? f->cx : 0, y0 = f->compact ? f->cy : 0;
  double w = f->compact ? f->cw2 - f->collapse[0].length : f->w, h = f->compact ? f->ch2 - f->collapse[1].length : f->h;
  t->sx = width / w;
  t->sy = height / h;
  if (t->sx / t->sy > f->amax)
    t->sx = t->sy * f->amax;          /* too wide: letterbox left/right */
  else if (t->sx / t->sy < f->amin)
    t->sy = t->sx / f->amin;          /* too tall: letterbox top/bottom */
  t->stretched = t->sx != t->sy && (f->exact_stretch || (!rounded_uniform_size(w, h, width, height) &&
                 !rounded_uniform_size(f->source_width, f->source_height, width, height)));
  t->s = t->sx < t->sy ? t->sx : t->sy;
  t->ox = (width - w * t->sx) / 2 - x0 * t->sx;
  t->oy = (height - h * t->sy) / 2 - y0 * t->sy;
  return true;
}
/* The crop transform also positions artwork before bands are spliced out.
 * A validated geometry box lies entirely on one side of each band. */
static xform compact_xform(const np_face *f, const xform *base, int group, double x, double y) {
  xform t = *base;
  if (f->compact) {
    const compact_group *g = &f->groups[group];
    t.ox += g->dx * t.sx;
    t.oy += g->dy * t.sy;
    if (x + g->dx >= f->collapse[0].start + f->collapse[0].length)
      t.ox -= f->collapse[0].length * t.sx;
    if (y + g->dy >= f->collapse[1].start + f->collapse[1].length)
      t.oy -= f->collapse[1].length * t.sy;
  }
  return t;
}

static np_face_box resolved_box(const np_face *f, const xform *base, int group,
                                double x, double y, double w, double h) {
  xform t = compact_xform(f, base, group, x, y);
  return stretched(&t, x, y, w, h);
}

/* Each annunciator box holds its text's ink (the PRGM and USER of the 41,
 * and the g of the Voyagers, were cut off at many ratios). Sideways a box grows about
 * its centre by the whole pixels its ink overhangs (touching boxes, G and RAD, may then
 * overlap by those pixels: the paint keeps the greater coverage, so the text shows
 * whole). Downwards every box grows by one common amount, so that boxes of one height
 * stay on one baseline. */
static void hold_annunciator_ink(const np_face *f, np_face_layout *L) {
  for (int i = 0; i < f->anns; i++) {
    np_face_box ink;
    if (!np_face_annunciator_ink(f, L, i, &ink) || ink.w == 0)
      continue;
    np_face_box *b = &L->ann[i];
    double cx = b->x + b->w / 2.0;
    double over_x = fmax(cx - ink.x, ink.x + ink.w - cx) - b->w / 2.0;
    int ex = over_x > 0 ? (int)ceil(over_x) : 0;
    b->x -= ex;
    b->w += 2 * ex;
  }
  int grow_y = 0;
  for (int i = 0; i < f->anns; i++) {
    np_face_box ink;
    if (!np_face_annunciator_ink(f, L, i, &ink) || ink.w == 0)
      continue;
    np_face_box *b = &L->ann[i];
    double cy = b->y + b->h / 2.0;
    double over_y = fmax(cy - ink.y, ink.y + ink.h - cy) - b->h / 2.0;
    if (over_y > 0 && (int)ceil(over_y) > grow_y)
      grow_y = (int)ceil(over_y);
  }
  for (int i = 0; i < f->anns; i++) {
    L->ann[i].y -= grow_y;
    L->ann[i].h += 2 * grow_y;
  }
}

/* Saturn: the annunciators of a dot matrix face, where the face has them
 * (beside or in the glass), placed like keys. Below NP_FACE_ANN_MIN_PX their
 * text, and the boxes with it, grow by one common factor about their centres,
 * as those of a digit face do; then each box grows to hold its text's ink, as
 * hold_annunciator_ink() has it. */
static void resolve_matrix_annunciators(const np_face *f, const xform *base, np_face_layout *L) {
  double smallest = 1e9, grow = 1;
  int grow_y = 0;
  for (int i = 0; i < f->anns; i++)
    if (f->asz[i] < smallest)
      smallest = f->asz[i];
  if (f->anns && smallest * base->s < NP_FACE_ANN_MIN_PX)
    grow = NP_FACE_ANN_MIN_PX / (smallest * base->s);
  for (int i = 0; i < f->anns; i++) {
    xform mapped = compact_xform(f, base, f->ann_group[i], f->ax[i], f->ay[i]);
    const xform *t = &mapped;
    np_face_box b = stretched(t, f->ax[i], f->ay[i], f->aw[i], f->ah[i]);
    double cx = X(t, f->ax[i] + f->aw[i] / 2), cy = Y(t, f->ay[i] + f->ah[i] / 2);
    int w = (int)lround(b.w * grow), h = (int)lround(b.h * grow);
    L->ann_index[i] = f->ann_index[i];
    L->ann_bold[i] = f->abold[i];
    L->ann[i] = (np_face_box){(int)lround(cx) - w / 2 - L->display.x,
                              (int)lround(cy) - h / 2 - L->display.y, w, h};
    L->ann_size[i] = f->asz[i] * t->s * grow;
    L->ann_yscale[i] = f->ayscale[i];
    L->ann_text[i] = f->atext[i];
  }
  for (int i = 0; i < f->anns; i++) {
    np_face_box ink;
    if (!np_face_annunciator_ink_around(f, L, i, &ink) || ink.w == 0)
      continue;
    np_face_box *b = &L->ann[i];
    double cx = b->x + b->w / 2.0, cy = b->y + b->h / 2.0;
    double over_x = fmax(cx - ink.x, ink.x + ink.w - cx) - b->w / 2.0;
    double over_y = fmax(cy - ink.y, ink.y + ink.h - cy) - b->h / 2.0;
    int ex = over_x > 0 ? (int)ceil(over_x) : 0;
    b->x -= ex;
    b->w += 2 * ex;
    if (over_y > 0 && (int)ceil(over_y) > grow_y)
      grow_y = (int)ceil(over_y);
  }
  for (int i = 0; i < f->anns; i++) {
    L->ann[i].y -= grow_y;
    L->ann[i].h += 2 * grow_y;
  }
}

bool np_face_resolve(const np_face *f, int width, int height, np_face_layout *L) {
#ifdef NP_FACE_WIN32_DISPATCH
  extern __typeof__(np_face_resolve) np_face_resolve_sse2;
  if (f && f->precise_layout && __builtin_cpu_supports("sse2"))
    return np_face_resolve_sse2(f, width, height, L);
#endif
  if (!L)
    return false;
  memset(L, 0, sizeof *L);
  xform t;
  if (!resolve_xform(f, width, height, &t))
    return false;
  L->width = width;
  L->compact = f->compact;
  L->dense_grain = f->dense_grain;
  L->height = height;
  L->sx = t.sx; L->sy = t.sy; L->s = t.s; L->ox = t.ox; L->oy = t.oy;
  L->background = f->background ? f->background : 0xff000000u;
  if (f->compact) {
    L->compact_clip = stretched(&t, f->cx, f->cy,
                                f->cw2 - f->collapse[0].length, f->ch2 - f->collapse[1].length);
    L->seam_x = (int)lround(X(&t, f->collapse[0].start));
    L->seam_y = (int)lround(Y(&t, f->collapse[1].start));
    L->cut_x = f->collapse[0].length * t.sx;
    L->cut_y = f->collapse[1].length * t.sy;
  }
  L->key_count = f->keys;
  for (int i = 0; i < f->keys; i++) {
    L->key_code[i] = f->key_code[i];
    L->key[i] = resolved_box(f, &t, f->key_group[i], f->kx[i], f->ky[i], f->kw[i], f->kh[i]);
    const double *shade = f->key_cover[i];
    if (shade[2]) {
      xform box = compact_xform(f, &t, f->key_group[i], shade[0], shade[1]);
      /* Rounded artwork still covers fractions of the edge pixels. */
      int x0 = (int)floor(X(&box, shade[0])), y0 = (int)floor(Y(&box, shade[1]));
      int x1 = (int)ceil(X(&box, shade[0] + shade[2])), y1 = (int)ceil(Y(&box, shade[1] + shade[3]));
      L->key_cover[i] = (np_face_box){x0, y0, x1 - x0, y1 - y0};
    }
  }
  xform display = compact_xform(f, &t, f->display_group, f->dx, f->dy);
  L->display = stretched(&display, f->dx, f->dy, f->dw, f->dh);
  if (f->cols && f->amin == 0) {
    /* The glass stretches, but matrix characters keep their proportions. */
    int w = (int)lround(f->dw * t.s), h = (int)lround(f->dh * t.s);
    if (w > L->display.w) w = L->display.w;
    if (h > L->display.h) h = L->display.h;
    L->dm_matrix = (np_face_box){L->display.x + (L->display.w - w) / 2,
                                L->display.y + (L->display.h - h) / 2, w, h};
  }
  if (f->magnify_bottom)
    L->magnified_glass = resolved_box(f, &t, f->display_group, f->magnify_left, f->magnify_top,
                                   f->magnify_right - f->magnify_left,
                                   f->magnify_bottom - f->magnify_top);
  L->has_paper = f->has_paper;
  if (f->has_paper)
    L->paper = resolved_box(f, &t, 0, f->px, f->py, f->pw, f->ph);
  L->has_paper_button = f->has_paper_button;
  if (f->has_paper_button)
    L->paper_button = resolved_box(f, &t, 0, f->pbx, f->pby, f->pbw, f->pbh);
  L->lcd_bg = f->lcd_bg;
  L->lcd_fg = f->lcd_fg;
  /* The digit block keeps its proportions (it is text-like): uniform cells,
   * centred where the design block's centre maps. */
  L->digit_count = f->digits;
  L->cell_w = f->cw;
  L->cell_h = f->ch;
  /* Round cells down so the block never outgrows the stretched glass. */
  int cw = (int)floor(f->cw * t.s + 1e-9), ch = (int)floor(f->ch * t.s + 1e-9);
  if (f->digits && (cw < 2 || ch < 2))
    return false;
  double cx = X(&display, f->gx + f->digits * f->cw / 2), cy = Y(&display, f->gy + f->ch / 2);
  int gx = (int)lround(cx - f->digits * cw / 2.0), gy = (int)lround(cy - ch / 2.0);
  if (gx < L->display.x) gx = L->display.x;
  if (gy < L->display.y) gy = L->display.y;
  L->digits = (np_face_box){gx, gy, cw, ch};
  if (f->digits && (gx + f->digits * cw > L->display.x + L->display.w ||
                    gy + ch > L->display.y + L->display.h))
    return false;
  /* Annunciators keep their place relative to the digits. Below
   * NP_FACE_ANN_MIN_PX their text, and the boxes with it, grow by one common
   * factor (unreadable at small sizes), so boxes of one
   * height stay on one baseline. Boxes that touch (the 15C's G and RAD read
   * GRAD) grow together about their group's centre, others about their own,
   * and no further than keeps 2 design pixels between neighbours. Grown boxes stay
   * inside the glass. */
  L->ann_count = f->anns;
  double grow = 1e9, smallest = 1e9, centre[NP_FACE_MAX_ANN];
#define SAME_LINE(i, j) (f->ay[j] < f->ay[i] + f->ah[i] && f->ay[i] < f->ay[j] + f->ah[j])
  for (int i = 0; i < f->anns; i++) {
    double lo = f->ax[i], hi = f->ax[i] + f->aw[i];
    for (bool more = true; more;) {   /* extend over touching neighbours */
      more = false;
      for (int j = 0; j < f->anns; j++)
        if (j != i && SAME_LINE(i, j) &&
            ((fabs(f->ax[j] + f->aw[j] - lo) < 1 && f->ax[j] < lo) ||
             (fabs(f->ax[j] - hi) < 1 && f->ax[j] + f->aw[j] > hi))) {
          lo = fmin(lo, f->ax[j]);
          hi = fmax(hi, f->ax[j] + f->aw[j]);
          more = true;
        }
    }
    centre[i] = (lo + hi) / 2;
    if (f->asz[i] < smallest) smallest = f->asz[i];
  }
  for (int i = 0; i < f->anns; i++)
    for (int j = 0; j < f->anns; j++)
      if (j != i && SAME_LINE(i, j) && f->ax[j] >= f->ax[i] + f->aw[i] + 1) {
        /* The gap between i's right edge and j's left edge, centre[j] -
         * centre[i] - k * grow, keeps at least 2 design pixels (less if the
         * face drew less). */
        double k = (f->ax[i] + f->aw[i] - centre[i]) - (f->ax[j] - centre[j]);
        double keep = fmin(2, f->ax[j] - f->ax[i] - f->aw[i]);
        if (k > 0 && (centre[j] - centre[i] - keep) / k < grow)
          grow = (centre[j] - centre[i] - keep) / k;
      }
#undef SAME_LINE
  if (f->anns) {
    double want = smallest * t.s < NP_FACE_ANN_MIN_PX ? NP_FACE_ANN_MIN_PX / (smallest * t.s) : 1;
    grow = fmax(1, fmin(grow, want));
  }
  for (int i = 0; i < f->anns; i++) {
    double size = f->asz[i] * t.s;
    double w = f->aw[i] * t.s * grow, h = f->ah[i] * t.s * grow;
    double ax = gx + (centre[i] - f->gx + (f->ax[i] - centre[i]) * grow) * t.s;
    double ay = gy + (f->ay[i] + f->ah[i] / 2 - f->gy) * t.s - h / 2;
    if (ay + h > L->display.y + L->display.h)
      ay = L->display.y + L->display.h - h;
    if (ax < L->display.x)
      ax = L->display.x;
    if (ax + w > L->display.x + L->display.w)
      ax = L->display.x + L->display.w - w;
    int x0 = (int)lround(ax), y0 = (int)lround(ay);
    int x1 = (int)lround(ax + w), y1 = (int)lround(ay + h);
    L->ann_index[i] = f->ann_index[i];
    L->ann_bold[i] = f->abold[i];
    L->ann[i] = (np_face_box){x0 - L->display.x, y0 - L->display.y, x1 - x0, y1 - y0};
    L->ann_size[i] = size * grow;
    L->ann_yscale[i] = f->ayscale[i];
    L->ann_text[i] = f->atext[i];
  }
  /* Each box holds its text's ink: hold_annunciator_ink. */
  hold_annunciator_ink(f, L);
  /* Saturn: a dot matrix face has no digit block. Its annunciators are placed like
   * keys, where the face has them, beside or in the glass, in place of the above. */
  if (!f->digits)
    resolve_matrix_annunciators(f, &t, L);
  for (int b = 0; b < NP_FACE_MAX_SEGMENTS; b++)
    L->segment[b] = f->has_seg[b] ? &f->seg[b] : NULL;
  L->switch_count = f->switches;
  for (int i = 0; i < f->switches; i++) {
    L->switch_number[i] = f->sw_number[i];
    L->switch_box[i] = resolved_box(f, &t, 0, f->swx[i], f->swy[i], f->sww[i], f->swh[i]);
    L->switch_area[i] = resolved_box(f, &t, 0, f->sax[i], f->say[i], f->saw[i], f->sah[i]);
    L->switch_positions[i] = f->sw_positions[i];
    L->switch_default[i] = f->sw_default[i];
    for (int p = 0; p < NP_FACE_MAX_POSITIONS; p++) {
      L->switch_has_label[i][p] = f->swl[i][p];
      if (f->swl[i][p])
        L->switch_label[i][p] = resolved_box(f, &t, 0, f->swlx[i][p], f->swly[i][p],
                                          f->swlw[i][p], f->swlh[i][p]);
    }
    L->position[f->sw_number[i]] = f->sw_default[i];
  }
  L->draw = f->item_count ? calloc(f->item_count, sizeof *L->draw) : NULL;
  if (f->item_count && !L->draw) {
    memset(L, 0, sizeof *L);
    return false;
  }
  for (size_t i = 0; i < f->item_count; i++) {
    const face_item *it = &f->items[i];
    const compact_group *g = &f->groups[f->compact ? it->compact_group : 0];
    if (g->hide)
      continue;
    np_face_draw *d = &L->draw[L->draw_count++];
    xform item = t;
    item.ox += g->dx * t.sx;
    item.oy += g->dy * t.sy;
    double dy = it->when_key && it->key_state ? f->key_travel[key_index(f, it->key)] * t.sy : 0;
    d->kind = it->kind;
    d->gradient = it->gradient;
    d->horizontal = it->horizontal;
    d->texture = it->texture;
    if (d->texture.item_phase)
      d->texture.seed ^= ((uint32_t)i + 1u) * 0x9e3779b1u;
    if (it->texture.density) L->dense_grain = true;
    if (d->texture.adaptive_height || d->texture.fade_height) {
      np_face_box bounds = f->compact ? L->compact_clip : stretched(&t, 0, 0, f->w, f->h);
      if (d->texture.adaptive_height)
        d->texture.adaptive_height = bounds.h > 0 ? bounds.h : 1;
      if (d->texture.fade_height && bounds.h < d->texture.fade_height) {
        /* Fixed-point smoothstep of rendered face height, shared by frame and key tiles. */
        unsigned u = 256u * (unsigned)bounds.h / (unsigned)d->texture.fade_height;
        unsigned gain = (u * u * (768u - 2u * u) + 32768u) >> 16;
        d->texture.strength = (d->texture.strength * gain + 128u) >> 8;
        d->texture.speckles = (d->texture.speckles * gain + 128u) >> 8;
      }
      d->texture.origin_x = bounds.x;
      d->texture.origin_y = bounds.y;
    }
    d->fill = it->fill; d->fill2 = it->fill2; d->stroke = it->stroke;
    d->radius = it->radius * t.s;
    d->width = it->width * t.s;
    d->align = it->align; d->bold = it->bold; d->text = it->text;
    d->when = it->when; d->when_position = it->when_position;
    /* Keep the authored transform (and its rounding) at the natural aspect.
     * Only on a non-uniform layout do all members share the stretch anchor. */
    bool grouped = it->stretch.active && t.stretched;
    bool uniform = grouped || it->uniform;
    double ux = grouped ? it->stretch.x : it->ux, uy = grouped ? it->stretch.y : it->uy;
    if (grouped && f->compact) {
      ux = it->stretch.compact_x - (it->stretch.destination_x ? g->dx : 0);
      uy = it->stretch.compact_y;
    }
    d->uniform = uniform;
    d->tag = it->tag;
    d->when_key = it->when_key; d->key = it->key; d->key_state = it->key_state;
    if (it->kind == NP_FACE_PATH) {   /* its vertices map as the clause says */
      d->path = it->path;
      d->path_count = it->path_count;
      d->psx = uniform ? t.s : t.sx;
      d->psy = uniform ? t.s : t.sy;
      d->px = uniform ? X(&item, ux) - ux * t.s : item.ox;
      d->py = (uniform ? Y(&item, uy) - uy * t.s : item.oy) + dy;
    } else if (it->kind == NP_FACE_TEXT) {
      d->x = uniform ? X(&item, ux) + (it->x - ux) * t.s
                         : X(&item, it->x);  /* anchor follows the layout */
      d->y = (uniform ? Y(&item, uy) + (it->y - uy) * t.s : Y(&item, it->y)) + dy;
      d->size = it->size * t.s;
      d->yscale = it->yscale;
    } else if (uniform) {       /* about its anchor, like text */
      d->x = X(&item, ux) + (it->x - ux) * t.s;
      d->y = Y(&item, uy) + (it->y - uy) * t.s + dy;
      d->w = it->w * t.s;
      d->h = it->h * t.s;
    } else {                        /* shapes and lines stretch per axis */
      d->x = X(&item, it->x);
      d->y = Y(&item, it->y) + dy;
      d->w = it->w * t.sx;
      d->h = it->h * t.sy;
    }
  }
  return true;
}

bool np_face_colour(const np_face *face, const char *name, uint32_t *out) {
  if (!face || !name || !out) return false;
  for (int i = 0; i < face->colors; i++)
    if (!strcmp(face->color_name[i], name)) { *out = face->color_value[i]; return true; }
  return false;
}
void np_face_layout_free(np_face_layout *L) {
  if (!L)
    return;
  free(L->draw);
  free(L->overlay_memory);
  memset(L, 0, sizeof *L);
}

#ifndef NP_FACE_EMBED
/* ---- np_app integration ---------------------------------------------- */

/* Segment chart supersampling: the chart is drawn in exact KML colours at
 * this multiple of the cell, and segment_coverage.c area-averages it to the
 * cell, giving SS*SS coverage levels without changing the display code. */
#define FACE_CHART_SS 4
static const uint8_t segment_rgb[NP_FACE_MAX_SEGMENTS][3] = {
  {255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 0}, {255, 0, 255},
  {0, 255, 255}, {255, 128, 0}, {255, 0, 128}, {128, 0, 0}, {0, 128, 0},
  {0, 0, 128}, {128, 128, 0}, {128, 0, 128}, {0, 128, 128}, {128, 128, 255},
  {255, 128, 128}, {128, 255, 128}};

typedef struct {
  np_face_layout layout;
  uint32_t *switch_image[NP_FACE_MAX_SWITCHES][NP_FACE_MAX_POSITIONS]; /* by number */
  uint32_t *base, *pixels, *ann, *chart, *masks;
  int chart_w, chart_h;
  struct np_segment_coverage *coverage;
} face_build;

static void build_free(face_build *b) {
  for (int i = 0; i < NP_FACE_MAX_SWITCHES; i++)
    for (int p = 0; p < NP_FACE_MAX_POSITIONS; p++)
      free(b->switch_image[i][p]);
  np_face_layout_free(&b->layout);
  free(b->base); free(b->pixels); free(b->ann); free(b->chart); free(b->masks);
  np_segment_coverage_free(b->coverage);
  memset(b, 0, sizeof *b);
}

/* The lit segments' horizontal extent as a fraction of the digit cell
 * (0..1): how much of a cell one glyph can fill, so packed cells keep the
 * glyphs apart. */
static double glyph_width_frac(const np_face *f) {
  double lo = 1, hi = 0;
  for (int b = 0; b < NP_FACE_MAX_SEGMENTS; b++)
    if (f->has_seg[b]) {
      const np_face_polygon *p = &f->seg[b];
      if (!p->count)
        continue;
      double x0 = p->x[0], x1 = p->x[0];
      for (int i = 1; i < p->count; i++) {
        x0 = fmin(x0, p->x[i]);
        x1 = fmax(x1, p->x[i]);
      }
      lo = fmin(lo, x0 / f->cw);
      hi = fmax(hi, x1 / f->cw);
    }
  return hi > lo ? fmin(1.0, hi - lo) : 1.0;
}

int np_hp10_compact_digits(np_face_box *cell, int count) {
  int w = (cell->w + 1) / 2, h = (cell->h + 1) / 2;
  int span = 0;
  if (count > 1)
    span = count * cell->w - w;
  else
    cell->x += (cell->w - w) / 2;
  cell->y += (cell->h - h) / 2;
  cell->w = w;
  cell->h = h;
  return span;
}

bool np_face_magnify_layout(const np_face_box *display, const np_face_box *block,
                            int digit_count, const np_face_box *anns, int ann_count,
                            double glyph_frac, np_face_magnified *out) {
  if (!display || !block || !out || digit_count < 1 || display->w < 4 ||
      display->h < 4 || block->w < 2 || block->h < 2)
    return false;
  memset(out, 0, sizeof *out);
  out->x = block->x;
  out->y = block->y;
  out->w = block->w;
  out->h = block->h;
  out->pitch = block->w;
  if (glyph_frac <= 0 || glyph_frac > 1)
    glyph_frac = 1;
  /* The glass keeps a small margin around the digits, and adjacent glyphs
   * a small gap, at every render size. */
  int m = (int)lround(fmin(display->w, display->h) * 0.015);
  if (m < 1) m = 1;
  int gap = (int)lround(block->w / 16.0);
  if (gap < 1) gap = 1;
  /* Vertical: the room above and below the digit band, less what
   * annunciators overlapping its x span occupy. */
  double top = block->y - (display->y + m);
  double bot = (display->y + display->h - m) - (block->y + block->h);
  for (int i = 0; i < ann_count; i++) {
    int ax = display->x + anns[i].x, ay = display->y + anns[i].y;
    if (ax < block->x + digit_count * block->w && block->x < ax + anns[i].w) {
      if (ay + anns[i].h <= block->y)
        top = fmin(top, (double)block->y - (ay + anns[i].h) - m);
      else if (ay >= block->y + block->h)
        bot = fmin(bot, (double)ay - (block->y + block->h) - m);
    }
  }
  double span_top = block->y - fmax(0.0, top);
  double fit_h = block->h + fmax(0.0, top) + fmax(0.0, bot);
  /* Horizontal: the room left and right of the band, less flanking
   * annunciators; the N cells pack to glyph_frac of the new width plus the
   * gap between glyphs. */
  double left = block->x - (display->x + m);
  double right = (display->x + display->w - m) - (block->x + digit_count * block->w);
  for (int i = 0; i < ann_count; i++) {
    int ax = display->x + anns[i].x, ay = display->y + anns[i].y;
    if (ay < block->y + block->h && block->y < ay + anns[i].h) {
      if (ax + anns[i].w <= block->x)
        left = fmin(left, (double)block->x - (ax + anns[i].w) - m);
      else if (ax >= block->x + digit_count * block->w)
        right = fmin(right, (double)ax - (block->x + digit_count * block->w) - m);
    }
  }
  double span_l = block->x - fmax(0.0, left);
  double avail = digit_count * block->w + fmax(0.0, left) + fmax(0.0, right);
  double fit_w = (avail - (digit_count - 1) * gap) /
                 (glyph_frac * (digit_count - 1) + 1);
  bool grew = false;
  double new_w = block->w, new_h = block->h;
  if (fit_h > block->h + 0.5) {
    new_h = fit_h;
    grew = true;
  }
  if (fit_w > block->w + 0.5) {
    new_w = fit_w;
    grew = true;
  }
  if (!grew)
    return false;
  /* The cell aspect may stretch or squat by at most half, as the faces
   * themselves do between their aspect limits. */
  for (int pass = 0; pass < 2; pass++) {
    if (new_h > 1.5 * block->h / block->w * new_w)
      new_h = 1.5 * block->h / block->w * new_w;
    if (new_w > 1.5 * block->w / block->h * new_h)
      new_w = 1.5 * block->w / block->h * new_h;
  }
  /* Round the cells down; the pitch follows so the band still fits. */
  int cell_w = (int)floor(new_w + 1e-9), cell_h = (int)floor(new_h + 1e-9);
  if (cell_w < block->w || cell_h < block->h)
    return false;                        /* rounding ate the growth */
  int pitch = cell_w;
  if (cell_w > block->w) {
    int need = (int)ceil(glyph_frac * cell_w) + gap;   /* glyph plus gap */
    pitch = (int)((avail - cell_w) / (digit_count - 1));
    while ((pitch < need || pitch < 1) && cell_w > block->w) {
      need = (int)ceil(glyph_frac * --cell_w) + gap;
      pitch = (int)((avail - cell_w) / (digit_count - 1));
    }
    if (pitch < need || pitch < 1) {
      cell_w = block->w;           /* no packed fit: keep the declared width */
      pitch = block->w;
    }
  }
  out->w = cell_w;
  out->h = cell_h;
  out->pitch = pitch;
  /* Centre the band in the span each axis may use. */
  double band_w = (digit_count - 1) * pitch + cell_w;
  out->x = (int)lround(span_l + (avail - band_w) / 2);
  out->y = (int)lround(span_top + (fmax(fit_h, block->h) - cell_h) / 2);
  return cell_w > block->w || cell_h > block->h;
}

/* The right side of the DM Style glass, :
 *
 *   f g     C      PRGM
 *   GRAD           USER
 *   D.MY           BEGIN
 *
 * A label's place is its text's: three rows.  The first column starts by the dot matrix
 * (g follows f with a gap; G and RAD touch, so that they read GRAD: RAD alone is
 * radians), C is centred in the middle of its row, and PRGM, USER and BEGIN start at the
 * same place.  The stock "*", which no Voyager ROM lights, and a label the sketch has no
 * place for take the middle column, its rows in turn.  The font is as large as the widest
 * row allows. */
void np_face_layout_dm_display(const np_face *f, np_face_layout *L, bool magnify) {
  const np_face_box *glass = &L->display;
  int margin = (int)fmax(1, fmin(glass->w, glass->h) / 16);
  int split = magnify ? glass->w * 7 / 10 : glass->w * 2 / 3;
  int matrix_w = (int)fmax(1, fmin(split - 2 * margin,
                                  (glass->h - 2 * margin) * NP_DM_TEXT_COLS / NP_DM_STACK_ROWS));
  int matrix_h = (int)fmax(1, lround((double)matrix_w * NP_DM_STACK_ROWS / NP_DM_TEXT_COLS));
  /* The box sets the original 84x16 pitch. The added row and column use
   * the surrounding glass, keeping all stack cells at their original scale. */
  int matrix_y = (glass->h - matrix_h) / 2;
  if (matrix_y + np_dm_painted_height(matrix_h) > glass->h)
    matrix_y = (int)fmax(0, glass->h - np_dm_painted_height(matrix_h));
  L->dm_matrix = (np_face_box){glass->x + (split - matrix_w) / 2,
                              glass->y + matrix_y,
                              matrix_w, matrix_h};
  enum { COLUMN_LEFT, COLUMN_MIDDLE, COLUMN_RIGHT, COLUMNS };
  enum { ROWS = 3 };
  enum { AT_F, AT_G, AT_C, AT_PRGM, AT_GRAD, AT_RAD, AT_USER, AT_STAR, AT_DMY, AT_BEGIN, PLACES };
  static const struct { const char *text; unsigned char row, column; } places[PLACES] = {
      [AT_F] = {"f", 0, COLUMN_LEFT},         [AT_G] = {"g", 0, COLUMN_LEFT},
      [AT_C] = {"C", 0, COLUMN_MIDDLE},       [AT_PRGM] = {"PRGM", 0, COLUMN_RIGHT},
      [AT_GRAD] = {"G", 1, COLUMN_LEFT},      [AT_RAD] = {"RAD", 1, COLUMN_LEFT},
      [AT_USER] = {"USER", 1, COLUMN_RIGHT},  [AT_STAR] = {"*", 1, COLUMN_MIDDLE},
      [AT_DMY] = {"D.MY", 2, COLUMN_LEFT},    [AT_BEGIN] = {"BEGIN", 2, COLUMN_RIGHT}};
  const double after_f = 0.16;    /* where g starts, in widths of the rest of the glass */
  const double middle = 0.45;     /* where C, and *, are centred */
  const double right = 0.60;      /* where PRGM, USER and BEGIN start */
  const double gap = 0.4;         /* at least this between neighbours, in em of the font */
  double left = split + margin;   /* the rest of the glass, from its own origin */
  double w = fmax(1, glass->w - split - 2 * margin), h = fmax(1, glass->h - 2 * margin);
  int row[NP_FACE_MAX_ANN], column[NP_FACE_MAX_ANN], at[NP_FACE_MAX_ANN], spare = 0;
  double advance[PLACES] = {0};                /* the sketched labels, at font size 1 */
  double widest[ROWS][COLUMNS] = {{0}};        /* the widest label of a row and column */
  for (int i = 0; i < L->ann_count; i++) {
    int p;
    for (p = 0; p < PLACES && strcmp(places[p].text, L->ann_text[i]); p++)
      ;
    bool sketched = p < PLACES;
    row[i] = sketched ? places[p].row : spare++ % ROWS;   /* a label without a place: the middle column */
    column[i] = sketched ? places[p].column : COLUMN_MIDDLE;
    at[i] = p;
    double a = np_face_text_width(f, L->ann_text[i], 1);
    if (sketched)
      advance[p] = a;
    if (a > widest[row[i]][column[i]])
      widest[row[i]][column[i]] = a;
  }
  /* G and RAD are one word, as wide as both. */
  widest[1][COLUMN_LEFT] = fmax(widest[1][COLUMN_LEFT], advance[AT_GRAD] + advance[AT_RAD]);
  /* The font: every label fits its row, between its neighbours and the edge of the glass. */
  double size = 0.85 * h / ROWS;
  for (int r = 0; r < ROWS; r++) {
    if (widest[r][COLUMN_RIGHT] > 0)             /* the last column ends at the edge */
      size = fmin(size, (1 - right) * w / widest[r][COLUMN_RIGHT]);
    if (r > 0 && widest[r][COLUMN_LEFT] > 0)     /* the first column ends before the middle */
      size = fmin(size, middle * w / (widest[r][COLUMN_LEFT] + widest[r][COLUMN_MIDDLE] / 2 + 2 * gap));
    if (widest[r][COLUMN_MIDDLE] > 0)            /* the middle ends before the last column */
      size = fmin(size, (right - middle) * w / (widest[r][COLUMN_MIDDLE] / 2 + gap));
  }
  if (advance[AT_F] > 0)                         /* f, then g */
    size = fmin(size, after_f * w / (advance[AT_F] + gap));
  if (advance[AT_G] > 0 || advance[AT_C] > 0)    /* g, then C */
    size = fmin(size, (middle - after_f) * w / (advance[AT_G] + advance[AT_C] / 2 + 2 * gap));
  size = fmax(1, size);
  for (int i = 0; i < L->ann_count; i++) {
    double a = np_face_text_width(f, L->ann_text[i], size);
    int p = at[i];
    double start = column[i] == COLUMN_RIGHT ? right * w
                 : column[i] == COLUMN_MIDDLE ? middle * w - a / 2
                 : p == AT_G ? after_f * w
                 : p == AT_RAD ? np_face_text_width(f, places[AT_GRAD].text, size)   /* right after G */
                 : 0;
    int x0 = (int)lround(left + start) - (p == AT_RAD ? 0 : 1);     /* G and RAD: no margin between them */
    int x1 = (int)lround(left + start + a) + (p == AT_GRAD ? 0 : 1);
    int y0 = margin + (int)lround(h * row[i] / ROWS);
    int y1 = margin + (int)lround(h * (row[i] + 1) / ROWS);
    L->ann[i] = (np_face_box){x0, y0, fmax(1, x1 - x0), fmax(1, y1 - y0)};
    L->ann_size[i] = size;
  }
  hold_annunciator_ink(f, L);
}

static bool build(const np_face *f, int width, int height, const np_overlay *overlay,
                  bool magnify, const kml_t *kml, face_build *b) {
  memset(b, 0, sizeof *b);
  if (!np_face_resolve(f, width, height, &b->layout))
    return false;
  np_face_layout *L = &b->layout;
  int floor_w = L->digits.w, floor_x = L->digits.x;
  /* With the display magnified the digit cells grow
   * inside the glass (the segment polygons, and so the chart, coverage and
   * masks below, all scale with the cell); annunciators keep their place. */
  if (kml->dm_style)
    np_face_layout_dm_display(f, L, magnify);
  else if (kml->model && !strcmp(kml->model, "10")) {
    if (!magnify) {
      L->digit_span = np_hp10_compact_digits(&L->digits, L->digit_count);
      if (L->digit_span)
        L->digit_pitch = L->digit_span / (L->digit_count - 1);
    }
  } else if (magnify && L->digit_count > 0 && L->display.w > 3 && L->display.h > 3) {
    np_face_box glass = L->magnified_glass.w ? L->magnified_glass : L->display;
    np_face_magnified grown;
    if (np_face_magnify_layout(&glass, &L->digits, L->digit_count, L->ann,
                               L->ann_count, glyph_width_frac(f), &grown)) {
      if (glass.w != L->display.w || glass.h != L->display.h ||
          glass.x != L->display.x || glass.y != L->display.y) {
        double sx = (double)glass.w / L->display.w, sy = (double)glass.h / L->display.h;
        for (size_t i = 0; i < L->draw_count; i++) {
          np_face_draw *draw = &L->draw[i];
          if (draw->tag != NP_FACE_TAG_DISPLAY_FRAME || draw->kind != NP_FACE_RECT) continue;
          draw->x = glass.x + (draw->x - L->display.x) * sx;
          draw->y = glass.y + (draw->y - L->display.y) * sy;
          draw->w *= sx;
          draw->h *= sy;
        }
      }
      L->display = glass;
      L->digits.x = grown.x;
      L->digits.y = grown.y;
      L->digits.w = grown.w;
      L->digits.h = grown.h;
      L->digit_pitch = grown.pitch;
    }
  }
  /* An HP-41 overlay re-lays the faceplate before it is painted. */
  if (overlay && !np_overlay_apply(overlay, &b->layout)) {
    np_face_layout_free(&b->layout);
    return false;
  }
  size_t px = (size_t)width * height;
  b->base = malloc(px * 4);
  b->pixels = malloc(px * 4);
  b->ann = calloc((size_t)L->display.w * L->display.h, 4);
  b->chart_w = L->digits.w * FACE_CHART_SS;
  b->chart_h = L->digits.h * FACE_CHART_SS;
  b->chart = malloc((size_t)b->chart_w * b->chart_h * 4);
  b->masks = calloc((size_t)L->digits.w * L->digits.h, sizeof(uint32_t));
  if (!b->base || !b->pixels || !b->ann || !b->chart || !b->masks) {
    build_free(b);
    return false;
  }
  if (!np_face_paint(f, L, b->base) || !np_face_paint_annunciators(f, L, b->ann)) {
    build_free(b);
    return false;
  }
  /* Each switch position: its area repainted with the switch there. */
  for (int i = 0; i < L->switch_count; i++)
    for (int p = 0; p < L->switch_positions[i]; p++) {
      np_face_box box = L->switch_area[i];
      uint32_t **img = &b->switch_image[L->switch_number[i]][p];
      if (box.w < 1 || box.h < 1 || !(*img = malloc((size_t)box.w * box.h * 4)) ||
          !np_face_paint_switch(f, L, i, p, *img)) {
        build_free(b);
        return false;
      }
    }
  uint32_t colors[NP_FACE_MAX_SEGMENTS], bits[NP_FACE_MAX_SEGMENTS];
  size_t count = 0;
  for (int bit = 0; bit < NP_FACE_MAX_SEGMENTS; bit++)
    if (L->segment[bit]) {
      colors[count] = (uint32_t)segment_rgb[bit][0] << 16 |
                      (uint32_t)segment_rgb[bit][1] << 8 | segment_rgb[bit][2];
      bits[count++] = 1u << bit;
    }
  uint32_t by_bit[NP_FACE_MAX_SEGMENTS];
  for (int bit = 0; bit < NP_FACE_MAX_SEGMENTS; bit++)
    by_bit[bit] = (uint32_t)segment_rgb[bit][0] << 16 |
                  (uint32_t)segment_rgb[bit][1] << 8 | segment_rgb[bit][2];
  /* The packed pitch must clear the ink the coverage really draws: the
   * area filter's edges move with the cell size, so measure and tighten
   * (a cell narrower each round, never under the resolved one). */
  for (;;) {
    np_face_paint_segment_chart(L, b->chart, b->chart_w, b->chart_h, by_bit);
    np_segment_coverage_free(b->coverage);
    b->coverage = np_segment_coverage_create(b->chart, b->chart_w, b->chart_h, 0, 0,
        b->chart_w, b->chart_h, L->digits.w, L->digits.h, colors, bits, count);
    if (!b->coverage) {
      build_free(b);
      return false;
    }
    free(b->masks);
    b->masks = calloc((size_t)L->digits.w * L->digits.h, sizeof(uint32_t));
    if (!b->masks) {
      build_free(b);
      return false;
    }
    for (int y = 0; y < L->digits.h; y++)
      for (int x = 0; x < L->digits.w; x++) {
        uint32_t c = b->chart[(y * FACE_CHART_SS + FACE_CHART_SS / 2) * b->chart_w +
                              x * FACE_CHART_SS + FACE_CHART_SS / 2] & 0xffffff;
        for (size_t i = 0; i < count; i++)
          if (c == colors[i])
            b->masks[y * L->digits.w + x] |= bits[i];
      }
    int pitch = L->digit_pitch > 0 ? L->digit_pitch : L->digits.w;
    if (pitch >= L->digits.w)
      break;                       /* not packed: the cells cannot touch */
    uint8_t *ink = malloc((size_t)L->digits.w * L->digits.h);
    int lo = 0, hi = L->digits.w;
    if (ink) {
      lo = L->digits.w;
      np_segment_coverage_mask(b->coverage, 0xffffffffu, ink);
      for (int y = 0; y < L->digits.h; y++)
        for (int x = 0; x < L->digits.w; x++)
          if (ink[y * L->digits.w + x]) {
            if (x < lo) lo = x;
            if (x + 1 > hi) hi = x + 1;
          }
      free(ink);
    }                                /* else: assume the full cell, tighten */
    if (pitch >= hi - lo + 1)
      break;                       /* the glyphs clear each other by a pixel */
    if (L->digits.w <= floor_w) {  /* nothing left to trade: the plain band */
      L->digits.w = floor_w;
      L->digits.x = floor_x;
      L->digit_pitch = 0;
      b->chart_w = L->digits.w * FACE_CHART_SS;
      free(b->chart);
      b->chart = malloc((size_t)b->chart_w * b->chart_h * 4);
      if (!b->chart) {
        build_free(b);
        return false;
      }
      continue;                    /* rebuild, then break (pitch == width) */
    }
    L->digits.w--;
    b->chart_w = L->digits.w * FACE_CHART_SS;
    free(b->chart);
    b->chart = malloc((size_t)b->chart_w * b->chart_h * 4);
    if (!b->chart) {
      build_free(b);
      return false;
    }
  }
  return true;
}

static color_t *rgb(uint32_t argb) {
  color_t *c = calloc(1, sizeof *c);
  if (c) {
    c->r = argb >> 16 & 255;
    c->g = argb >> 8 & 255;
    c->b = argb & 255;
  }
  return c;
}

static kml_button_t *button_for(kml_t *k, int code) {
  for (int i = 0; i < k->button_count; i++)
    if (k->button[i] && k->button[i]->user_keycode == code)
      return k->button[i];
  return NULL;
}

/* Give the kml_t the resolved geometry. Allocates the button, colour,
 * segment and annunciator records on first use; later calls only move them. */
static bool apply_kml(kml_t *k, const np_face_layout *L) {
  if (!k->button_count) {
    for (int i = 0; i < L->key_count; i++) {
      if (!(k->button[i] = calloc(1, sizeof *k->button[i])))
        return false;
      k->button[i]->user_keycode = L->key_code[i];
      k->button_count = i + 1;
    }
    for (int i = 0; i < 3; i++)
      if (!(k->display_color[i] = rgb(i == 2 ? L->lcd_fg : L->lcd_bg)))
        return false;
    for (int bit = 0; bit < NP_FACE_MAX_SEGMENTS; bit++)
      if (L->segment[bit]) {
        if (!(k->segment[bit] = calloc(1, sizeof *k->segment[bit])))
          return false;
        k->segment[bit]->color = (color_t){segment_rgb[bit][0], segment_rgb[bit][1],
                                           segment_rgb[bit][2]};
      }
    for (int i = 0; i < L->ann_count; i++)
      if (!(k->annunciator[L->ann_index[i]] =
                calloc(1, sizeof *k->annunciator[0])))
        return false;
    for (int i = 0; i < L->switch_count; i++) {
      int n = L->switch_number[i];
      kml_switch_t *sw = k->kswitch[n] ? NULL : calloc(1, sizeof *sw);
      if (!sw)
        return false;               /* also: the KML declared it too */
      k->kswitch[n] = sw;
      sw->default_position = L->switch_default[i];
      for (int p = 0; p < L->switch_positions[i]; p++)
        if (!(sw->position[p] = calloc(1, sizeof *sw->position[p])))
          return false;
    }
  } else {
    /* A later layout, possibly of the KML's other face: the buttons keep
     * their records and order (a held key stays held), found by key code.
     * Check every one before moving any. */
    if (k->button_count != L->key_count)
      return false;
    for (int i = 0; i < L->key_count; i++)
      if (!button_for(k, L->key_code[i]))
        return false;
    for (int i = 0; i < L->ann_count; i++)
      if (!k->annunciator[L->ann_index[i]])
        return false;
    for (int bit = 0; bit < NP_FACE_MAX_SEGMENTS; bit++)
      if (!k->segment[bit] != !L->segment[bit])
        return false;
    for (int i = 0; i < L->switch_count; i++)
      if (!k->kswitch[L->switch_number[i]])
        return false;
  }
  for (int i = 0; i < L->switch_count; i++) {
    kml_switch_t *sw = k->kswitch[L->switch_number[i]];
    sw->offset = (kml_offset_t){L->switch_box[i].x, L->switch_box[i].y};
    sw->size = (kml_size_t){L->switch_box[i].w, L->switch_box[i].h};
    for (int p = 0; p < KML_MAX_SWITCH_POSITION; p++) {
      sw->has_label[p] = L->switch_has_label[i][p];
      if (L->switch_has_label[i][p]) {
        sw->label_offset[p] = (kml_offset_t){L->switch_label[i][p].x, L->switch_label[i][p].y};
        sw->label_size[p] = (kml_size_t){L->switch_label[i][p].w, L->switch_label[i][p].h};
      }
    }
  }
  for (int i = 0; i < 3; i++) {
    uint32_t c = i == 2 ? L->lcd_fg : L->lcd_bg;
    *k->display_color[i] = (color_t){c >> 16 & 255, c >> 8 & 255, c & 255};
  }
  for (int i = 0; i < L->key_count; i++) {
    kml_button_t *button = button_for(k, L->key_code[i]);
    button->offset = (kml_offset_t){L->key[i].x, L->key[i].y};
    button->size = (kml_size_t){L->key[i].w, L->key[i].h};
    np_face_box shade = L->key_cover[i];
    button->shade_offset = (kml_offset_t){shade.x, shade.y};
    button->shade_size = (kml_size_t){shade.w, shade.h};
  }
  k->has_paper = L->has_paper;
  if (L->has_paper) {
    k->paper_offset = (kml_offset_t){L->paper.x, L->paper.y};
    k->paper_size = (kml_size_t){L->paper.w, L->paper.h};
  }
  k->has_paper_button = L->has_paper_button;
  if (L->has_paper_button) {
    k->paper_button_offset = (kml_offset_t){L->paper_button.x, L->paper_button.y};
    k->paper_button_size = (kml_size_t){L->paper_button.w, L->paper_button.h};
  }
  k->display_offset = (kml_offset_t){L->display.x, L->display.y};
  k->display_size = (kml_size_t){L->display.w, L->display.h};
  k->display_digits = L->digit_count;
  k->digit_size = (kml_size_t){L->digits.w, L->digits.h};
  k->digit_offset = (kml_offset_t){L->digits.x - L->display.x, L->digits.y - L->display.y};
  k->digit_span = L->digit_span;
  k->digit_pitch = L->digit_pitch > 0 ? L->digit_pitch : L->digits.w;
  k->has_segment_image_offset = k->has_segment_image_size = true;
  k->segment_image_offset = (kml_offset_t){0, 0};
  k->segment_image_size = (kml_size_t){L->digits.w * FACE_CHART_SS, L->digits.h * FACE_CHART_SS};
  for (int i = 0; i < L->ann_count; i++) {
    kml_annunciator_t *an = k->annunciator[L->ann_index[i]];
    an->offset = (kml_offset_t){L->ann[i].x, L->ann[i].y};
    an->size = (kml_size_t){L->ann[i].w, L->ann[i].h};
  }
  k->orientation = L->width >= L->height ? KML_ORIENTATION_HORIZONTAL
                                         : KML_ORIENTATION_VERTICAL;
  return true;
}

static void install(np_app *a, face_build *b) {
  free(a->base); free(a->pixels); free(a->ann); free(a->segments); free(a->segment_masks);
  np_segment_coverage_free(a->segment_coverage);
  a->base = b->base; a->pixels = b->pixels; a->ann = b->ann;
  a->segments = b->chart; a->segment_masks = b->masks; a->segment_coverage = b->coverage;
  a->width = b->layout.width; a->height = b->layout.height;
  a->sw = b->chart_w; a->sh = b->chart_h;
  a->dm_matrix = b->layout.dm_matrix;
  a->aw = b->layout.display.w; a->ah = b->layout.display.h;
  for (int i = 0; i < NP_FACE_MAX_SWITCHES && i < KML_MAX_SWITCH; i++)
    for (int p = 0; p < NP_FACE_MAX_POSITIONS && p < KML_MAX_SWITCH_POSITION; p++) {
      free(a->switch_images[i][p]);
      a->switch_images[i][p] = b->switch_image[i][p];
      b->switch_image[i][p] = NULL;
      a->switch_width[i][p] = a->switch_height[i][p] = 0;
    }
  for (int i = 0; i < KML_MAX_SWITCH; i++)
    a->switch_dx[i] = a->switch_dy[i] = 0;
  for (int i = 0; i < b->layout.switch_count; i++) {
    int n = b->layout.switch_number[i];
    for (int p = 0; p < b->layout.switch_positions[i]; p++) {
      a->switch_width[n][p] = b->layout.switch_area[i].w;
      a->switch_height[n][p] = b->layout.switch_area[i].h;
    }
    a->switch_dx[n] = b->layout.switch_area[i].x - b->layout.switch_box[i].x;
    a->switch_dy[n] = b->layout.switch_area[i].y - b->layout.switch_box[i].y;
  }
  b->base = b->pixels = b->ann = b->chart = b->masks = NULL;
  b->coverage = NULL;
  memcpy(a->pixels, a->base, (size_t)a->width * a->height * 4);
  a->dirty = true;
}

np_face *np_face_load_beside(const char *kml_path, const char *face_name, char *error,
                             size_t error_size) {
  char *path = kml_path && face_name ? sibling(kml_path, face_name) : NULL;
  if (!path) {
    if (error && error_size)
      snprintf(error, error_size, "The face must be a plain file name beside the KML.");
    return NULL;
  }
  np_face *f = np_face_load(path, error, error_size);
  free(path);
  return f;
}

bool np_face_open(np_app *a, const char *kml_path) {
  char error[512];
  np_face *f = np_face_load_beside(kml_path, a->kml->face_fn, error, sizeof error);
  if (!f) {
    fprintf(stderr, "%s\n", error);
    return false;
  }
  if (a->kml->image_fn || a->kml->button_count || a->kml->display_digits ||
      a->kml->has_paper) {
    fprintf(stderr, "%s: a face skin must not also declare images, buttons, "
            "a display or paper\n", kml_path);
    np_face_free(f);
    return false;
  }
  np_face *alt = NULL;
  if (a->kml->face_alt_fn) {
    alt = np_face_load_beside(kml_path, a->kml->face_alt_fn, error, sizeof error);
    if (!alt || !np_face_compatible(f, alt, error, sizeof error)) {
      fprintf(stderr, "%s: %s\n", kml_path, error);
      np_face_free(alt);
      np_face_free(f);
      return false;
    }
  }
  face_build b;
  if (a->kml->dm_style && (f->digits != NP_DM_CELLS || f->anns > 12)) {
    np_face_free(alt);
    np_face_free(f);
    return false;
  }
  if (!build(f, np_face_design_width(f), np_face_design_height(f), NULL,
             a->magnify, a->kml, &b) ||
      !apply_kml(a->kml, &b.layout)) {
    build_free(&b);
    np_face_free(alt);
    np_face_free(f);
    return false;
  }
  a->face = f;
  a->face_alt = alt;
  a->face_standard = f;
  np_overlay_free(a->overlay);       /* a new skin shows the plain faceplate */
  a->overlay = NULL;
  a->overlay_choice = 0;
  a->overlay_from_module = false;
  install(a, &b);
  build_free(&b);
  return true;
}

bool np_is_adaptive(const np_app *a) { return a && a->face; }

bool np_face_background(const np_app *a, uint32_t *colour) {
  if (!a || !a->face || !colour)
    return false;
  *colour = a->face->background ? a->face->background : 0xff000000u;
  return true;
}

void np_set_orientation_lock(np_app *a, char lock) {
  if (a) a->orientation_lock = lock == 'L' || lock == 'P' ? lock : 0;
}
char np_orientation_lock(const np_app *a) { return a ? a->orientation_lock : 0; }
bool np_show_locked_face(np_app *a) {
  if (!a || !a->orientation_lock || !np_has_two_orientations(a))
    return false;
  const np_face *f = landscape(a->face) == (a->orientation_lock == 'L') ? a->face : a->face_alt;
  return np_set_render_size(a, (int)lround(f->w), (int)lround(f->h));
}
char np_standard_orientation(const np_app *a) {
  return a && a->face_standard ? (landscape(a->face_standard) ? 'L' : 'P') : 0;
}
bool np_has_two_orientations(const np_app *a) {
  return a && a->face && a->face_alt && landscape(a->face) != landscape(a->face_alt);
}

/* The face np_set_render_size shows at width x height: np_face_pick's choice
 * for the shape, or the locked face whatever the shape. */
static const np_face *face_for(const np_app *a, int width, int height) {
  const np_face *pick = np_face_pick(a->face, a->face_alt, width, height);
  if (a->orientation_lock && np_has_two_orientations(a))
    pick = landscape(a->face) == (a->orientation_lock == 'L') ? a->face : a->face_alt;
  return pick;
}

bool np_set_render_size_fitted(np_app *a, int width, int height) {
  if (!a || !a->face || width <= 0 || height <= 0) return false;
  const np_face *face = face_for(a, width, height);
  double scale = fmin(width / face->w, height / face->h);
  return np_set_render_size(a, (int)lround(face->w * scale), (int)lround(face->h * scale));
}

bool np_set_render_size(np_app *a, int width, int height) {
  if (!a || !a->face)
    return false;
  const np_face *pick = face_for(a, width, height);
  if (width == a->width && height == a->height && pick == a->face)
    return true;
  face_build b;
  if (!build(pick, width, height, a->overlay, a->magnify, a->kml, &b))
    return false;
  /* The faces were checked compatible at open, so this cannot fail. */
  if (!apply_kml(a->kml, &b.layout)) {
    build_free(&b);
    return false;
  }
  if (pick != a->face) {           /* keep the other face for the next resize */
    a->face_alt = a->face;
    a->face = (np_face *)pick;
  }
  install(a, &b);
  build_free(&b);
  return true;
}

bool np_face_rect(struct np_app *a, int width, int height, int rect[5]) {
  if (!a || !a->face || !rect)
    return false;
  const np_face *pick = face_for(a, width, height);
  xform t;
  if (!resolve_xform(pick, width, height, &t))
    return false;
  *rect++ = (int)lround(t.ox);
  *rect++ = (int)lround(t.oy);
  *rect++ = lround(t.ox + pick->w * t.sx) - lround(t.ox);
  *rect++ = lround(t.oy + pick->h * t.sy) - lround(t.oy);
  *rect = landscape(pick) ? 'L' : 'P';
  return true;
}
/* app.c: a bitmap skin's magnified digit geometry, coverage and masks. */
void np_bitmap_magnify(np_app *a);


bool np_magnify(const np_app *a) { return a && a->magnify; }

void np_set_magnify(np_app *a, bool on) {
  if (!a)
    return;
  a->magnify = on;
  if (a->face) {                     /* adaptive: rebuild the resolved face */
    face_build b;
    if (!build(a->face, a->width, a->height, a->overlay, on, a->kml, &b))
      return;                        /* the previous build stays on screen */
    if (!apply_kml(a->kml, &b.layout)) {
      build_free(&b);
      return;
    }
    install(a, &b);
    build_free(&b);
  } else
    np_bitmap_magnify(a);            /* a bitmap skin's geometry (app.c) */
}

const np_overlay *np_overlay_shown(const np_app *a) { return a ? a->overlay : NULL; }

bool np_set_overlay(np_app *a, np_overlay *overlay, char *error, size_t error_size) {
  if (error && error_size)
    *error = 0;
  if (!a || !a->face) {
    np_overlay_free(overlay);
    if (error && error_size)
      snprintf(error, error_size, "Overlays need the adaptive HP-41 skin.");
    return false;
  }
  /* The legends must be in the fonts of both faces (the portrait and the landscape one). */
  if (overlay && (!np_overlay_fonts_cover(overlay, a->face, error, error_size) ||
                  (a->face_alt && !np_overlay_fonts_cover(overlay, a->face_alt, error, error_size)))) {
    np_overlay_free(overlay);
    return false;
  }
  face_build b;
  if (!build(a->face, a->width, a->height, overlay, a->magnify, a->kml, &b)) {
    np_overlay_free(overlay);
    if (error && error_size)
      snprintf(error, error_size, "This skin's faceplate cannot take an overlay.");
    return false;
  }
  np_overlay_free(a->overlay);
  a->overlay = overlay;
  install(a, &b);
  build_free(&b);
  return true;
}

#endif /* NP_FACE_EMBED */
