/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Adaptive (parametric vector) calculator faces, see
 * doc/native/adaptive-skins-poc.md.
 *
 * A face description (*.face) is resolved for any target width x height:
 * shapes, keys and spacing stretch per axis (sx, sy); text, corner radii,
 * stroke widths and the LCD digit cells scale uniformly by s = min(sx, sy).
 * The result fills an ordinary kml_t (buttons, display, digits, segments,
 * annunciators) plus pixel buffers, so the rest of the core is unchanged.
 *
 * Saturn: the Saturn emulators (Emu71, Emu48, ...) vendor face.c
 * and face_raster.c, compiled with NP_FACE_EMBED, and read a face through
 * np_face_key_count(), np_face_key(), np_face_matrix(), np_face_has_compact()
 * and np_face_set_compact(). A face with a "matrix" has a dot matrix display
 * instead of digits; its annunciators lie where the face puts them, beside or
 * in the glass, numbered as the KML's "Annunciator N" blocks are, from 1, and
 * may be bold; a key may have pressed artwork ("when key CODE 1 ..."),
 * painted by np_face_paint_key(); a gradient may run sideways ("gradient C1
 * C2 horizontal"). "compact X Y W H" names the display and keyboard without
 * the bezel. Everything a face had before reads as before. */
#ifndef NP_FACE_H
#define NP_FACE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NP_FACE_MAX_KEYS 96
#define NP_FACE_MAX_ANN 64
#define NP_FACE_MAX_SEGMENTS 17      /* KML_MAX_SEGMENT */
#define NP_FACE_MAX_POINTS 60        /* per segment outline and per hole (the HP-19C roundel is 57; a line holds 62) */
#define NP_FACE_MAX_HOLES 4          /* per segment: "hole" rings, filled even-odd with the outline (the 19C ring: inner circle and two letters) */
#define NP_FACE_MAX_SWITCHES 4       /* KML_MAX_SWITCH */
#define NP_FACE_MAX_POSITIONS 4      /* KML_MAX_SWITCH_POSITION */
#define NP_FACE_MIN_SIZE 64          /* smallest resolved canvas side */
#define NP_FACE_MAX_SIZE 8192        /* largest resolved canvas side */

/* Smallest annunciator text, in pixels, at any render size. */
#define NP_FACE_ANN_MIN_PX 7.0

/* Text weights, and the face's font slot for each (a face may name a
 * regular, a bold and a medium font; a missing weight uses regular). */
enum { NP_FACE_REGULAR, NP_FACE_BOLD, NP_FACE_MEDIUM, NP_FACE_WEIGHTS };

typedef struct np_face np_face;

enum { NP_FACE_ALIGN_LEFT, NP_FACE_ALIGN_CENTER, NP_FACE_ALIGN_RIGHT };
/* A face's "tag NAME" marks following items until "tag none". Overlays
 * recolour the frame and panel and replace legends. Magnification scales
 * tagged display-frame rectangles together with the display glass. */
enum {
  NP_FACE_TAG_NONE, NP_FACE_TAG_FRAME, NP_FACE_TAG_PANEL,
  NP_FACE_TAG_LEGEND, NP_FACE_TAG_DISPLAY_FRAME,
  NP_FACE_TAG_OVERLAY_UP, NP_FACE_TAG_OVERLAY_DOWN
};
enum { NP_FACE_RECT = 1, NP_FACE_ELLIPSE, NP_FACE_LINE, NP_FACE_TEXT, NP_FACE_PATH };
/* A filled path's commands ("path"): move, line, quadratic curve (cx, cy the
 * control point). Contours close themselves; nonzero winding. */
enum { NP_FACE_PATH_MOVE = 1, NP_FACE_PATH_LINE, NP_FACE_PATH_QUAD, NP_FACE_PATH_CUBIC };
/* QUAD: control (cx, cy). CUBIC: controls (cx, cy) and (cx1, cy1). */
typedef struct { int type; double x, y, cx, cy, cx1, cy1; } np_face_path_vertex;

typedef struct { int x, y, w, h; } np_face_box;

/* A fill modifier sampled at absolute target pixel coordinates. */
enum { NP_FACE_TEXTURE_NONE, NP_FACE_TEXTURE_SHEEN, NP_FACE_TEXTURE_BRUSHED,
       NP_FACE_TEXTURE_GRAIN };
typedef struct {
  int kind;
  int strength;           /* maximum RGB channel adjustment, 0..32 */
  int scale;              /* grain footprint/spacing or brush pitch in device pixels, sheen density divisor */
  int density;            /* extra grain centres per cell, 0..12 */
  bool item_phase, signed_sheen;
  int fade_height;        /* signed sheen reaches full strength at this rendered height */
  unsigned speckles;      /* selected samples per 256 pixels at scale 1 */
  int columns, rows;      /* optional lighting samples across the full shape */
  unsigned char *light;   /* immutable after parse, owned by the face item */
  int adaptive_height;    /* adaptive grain: -1 before resolve, then face height in pixels */
  int origin_x, origin_y; /* adaptive grain origin on a letterboxed canvas */
  int nx, ny;             /* brushed direction's normal, in 1/4096 units */
  uint32_t seed;
} np_face_texture;

/* One resolved drawing operation, in target pixels (floating point). */
typedef struct {
  int kind;
  double x, y, w, h;      /* rect/ellipse bounds; line: (x,y)-(x+w,y+h) */
  double radius;          /* rect corner radius */
  double width;           /* stroke or line width */
  uint32_t fill, fill2;   /* ARGB */
  bool gradient;            /* gradient fill->fill2 */
  bool horizontal;          /* Saturn: the gradient runs along x, not y */
  np_face_texture texture;
  uint32_t stroke;        /* ARGB stroke colour, 0 = none */
  double size;            /* text em size in pixels */
  double yscale;          /* Saturn: vertical text scale, zero means default */
  int align;              /* text horizontal alignment at x */
  int bold;               /* text weight: NP_FACE_REGULAR, _BOLD or _MEDIUM */
  const char *text;       /* UTF-8, owned by the face; y is the cap-height centre */
  int baseline;           /* text: y is the baseline instead (back labels) */
  int when;               /* 0: always drawn; N + 1: only while switch N is at */
  int when_position;      /* this position (face statement "when N P ...") */
  int when_key;           /* Saturn: only while key "key" is pressed (key_state 1) or is not (0) */
  int key, key_state;
  int uniform;            /* a shape scaled by s about its anchor ("uniform") */
  int tag;                /* NP_FACE_TAG_*: the item's role for an overlay or magnification */
  const np_face_path_vertex *path; /* NP_FACE_PATH: design vertices, owned by */
  int path_count;         /* the face; target = (px + x * psx, py + y * psy) */
  double px, py, psx, psy;
} np_face_draw;

typedef struct {
  int count;              /* points */
  double x[NP_FACE_MAX_POINTS], y[NP_FACE_MAX_POINTS]; /* design cell units */
  int holes;              /* "hole" rings after the outline, filled even-odd: a point inside the */
  int hole_count[NP_FACE_MAX_HOLES];          /* outline and inside an odd number of holes is */
  double hole_x[NP_FACE_MAX_HOLES][NP_FACE_MAX_POINTS], /* unlit (the roundel's counters) */
         hole_y[NP_FACE_MAX_HOLES][NP_FACE_MAX_POINTS];
} np_face_polygon;

typedef struct {
  int width, height;      /* target canvas */
  double sx, sy, s;       /* per-axis scales after aspect limits; s = min */
  double ox, oy;          /* letterbox offset when the aspect limits apply */
  uint32_t background;    /* canvas/letterbox fill */
  int key_count;
  int key_code[NP_FACE_MAX_KEYS];
  np_face_box key[NP_FACE_MAX_KEYS];
  np_face_box key_cover[NP_FACE_MAX_KEYS];  /* optional press shading beyond the rounded hit box */
  np_face_box display;    /* display glass, absolute */
  np_face_box dm_matrix;  /* dot matrix, absolute, when enabled */
  np_face_box magnified_glass; /* optional alternate display glass */
  uint32_t lcd_bg, lcd_fg;
  int digit_count;
  np_face_box digits;     /* x,y absolute origin of digit 0; w,h one cell */
  int digit_span;         /* first to last digit origin, for evenly spread cells */

  int digit_pitch;        /* x advance per digit; 0 = digits.w (magnified
                           * layouts may pack the cells closer than the cell
                           * width, the gap being inside the cell design) */
  double cell_w, cell_h;  /* design cell size */
  bool dense_grain;       /* opt in to reproducible Win32 outline coverage */
  int ann_count;
  int ann_index[NP_FACE_MAX_ANN];      /* KML annunciator number = digit 0..15; a dot matrix face: the
                                        * number of the KML's "Annunciator N" block, from 1 */
  bool ann_bold[NP_FACE_MAX_ANN];      /* Saturn: the text is in the bold font */
  np_face_box ann[NP_FACE_MAX_ANN];    /* relative to the display origin */
  double ann_size[NP_FACE_MAX_ANN];
  double ann_yscale[NP_FACE_MAX_ANN];
  const char *ann_text[NP_FACE_MAX_ANN];
  const np_face_polygon *segment[NP_FACE_MAX_SEGMENTS]; /* by KML bit */
  /* Slide switches ("switch N X Y W H POSITIONS DEFAULT [area X Y W H]"):
   * the box (hit area) and the area repainted per position (the box unless
   * given) resolve like keys. position[N] is what np_face_paint draws switch
   * N at: its default after resolve. */
  int switch_count;
  int switch_number[NP_FACE_MAX_SWITCHES];
  np_face_box switch_box[NP_FACE_MAX_SWITCHES];
  np_face_box switch_area[NP_FACE_MAX_SWITCHES]; /* repainted per position */
  int switch_positions[NP_FACE_MAX_SWITCHES], switch_default[NP_FACE_MAX_SWITCHES];
  int position[NP_FACE_MAX_SWITCHES];  /* by switch number */
  /* Each position's printed label rectangle, resolved like
   * the switch box; a tap there selects that position. */
  bool switch_has_label[NP_FACE_MAX_SWITCHES][NP_FACE_MAX_POSITIONS];
  np_face_box switch_label[NP_FACE_MAX_SWITCHES][NP_FACE_MAX_POSITIONS];
  /* Printer paper ("paper X Y W H", the HP-10): the
   * rectangle np_render prints into, resolved like a key. */
  bool has_paper;
  np_face_box paper;
  /* The printer's own button ("paperbutton X Y W H", the Topcats';
   * right of the printer): pressing it clears the paper. Resolved like a key. */
  bool has_paper_button;
  np_face_box paper_button;
  size_t draw_count;
  np_face_draw *draw;     /* allocated by np_face_resolve */
  bool overlay_shown;     /* selects overlay-up or overlay-down artwork */
  void *overlay_memory;   /* path vertices of an applied overlay (np_overlay_apply) */
  int compact;            /* Saturn: the "compact" rectangle was resolved */
  np_face_box compact_clip; /* target viewport of the compact crop */
  int seam_x, seam_y;     /* compact artwork is spliced at these raster edges */
  double cut_x, cut_y;    /* scroll the source artwork by these amounts past the seams */
} np_face_layout;

/* Parse a face file. On failure returns NULL and writes a message. */
np_face *np_printer_face(const char *bytes, size_t size, char *error, size_t error_size);
void np_face_free(np_face *face);
/* Load the face a KML names (a plain file name beside the KML). */
np_face *np_face_load_beside(const char *kml_path, const char *face_name,
                             char *error, size_t error_size);
int np_face_design_width(const np_face *face);
int np_face_design_height(const np_face *face);
/* The design size: what np_face_resolve maps onto a canvas, the whole face
 * or, after np_face_set_compact(face, true), its compact rectangle. */
const char *np_face_font(const np_face *face, int bold); /* path or NULL */
/* Font bytes of a weight (a missing weight falls back to regular). */
const unsigned char *np_face_font_data(const np_face *face, int bold, size_t *size);
/* Entry i of the face's strings: drawing items ("" for non-text), then
 * annunciators; NULL past the end. Used to validate glyph coverage. */
const char *np_face_text(const np_face *face, size_t i, int *bold);

/* Resolve for width x height. Returns false for out-of-range sizes or
 * allocation failure, leaving *out zeroed. Free with np_face_layout_free. */
bool np_face_resolve(const np_face *face, int width, int height,
                     np_face_layout *out);
void np_face_layout_free(np_face_layout *layout);
/* The ARGB value of the face's named colour (its "color NAME #hex" statement). */
bool np_face_colour(const np_face *face, const char *name, uint32_t *out);
/* ---- Saturn emulators ---------------------------------------- */
/* The keys in file order: how many, and key k's code and whether "when key"
 * items draw it pressed (np_face_paint_key). */
int np_face_key_count(const np_face *face);
bool np_face_key(const np_face *face, int k, int *code, bool *has_down);
/* "matrix COLS ROWS": the dot matrix filling the display rectangle, each dot
 * W / COLS x H / ROWS design pixels. False without one (a face with digits). */
bool np_face_matrix(const np_face *face, int *cols, int *rows);
/* The annunciators of a dot matrix face, "annunciator N X Y W H SIZE [bold]
 * "TEXT"", are numbered as the KML's "Annunciator N" blocks: from 1
 * (np_face_layout.ann_index). A face with digits keeps its numbers from 0. */
/* "compact X Y W H": the display and the keyboard without the bezel. */
bool np_face_has_compact(const np_face *face);
/* Enable or disable the compact layout. Resolving it applies the crop,
 * group edits and band removal. A face without "compact" stays full. */
void np_face_set_compact(np_face *face, bool on);
/* Record the natural source canvas after KML FacePixels rounding, before zoom.
 * Changing the Compact setting clears this optional reference size. */
void np_face_set_source_size(np_face *face, int width, int height);

/* Faces a KML may name together (a landscape and a portrait arrangement of
 * one calculator) must agree on everything the rest of the
 * core sees by number: key codes, annunciator indices, segment bits and the
 * digit count. False with a message otherwise. */
bool np_face_compatible(const np_face *a, const np_face *b, char *error,
                        size_t error_size);
/* The face to show at width x height, current or other (other may be NULL):
 * the portrait face when the window is taller than square, the landscape face
 * when it is wider, and current when it is exactly square (for
 * one adaptive skin per model). A face is landscape when its design is at
 * least as wide as tall. */
const np_face *np_face_pick(const np_face *current, const np_face *other,
                            int width, int height);

/* View > Magnify Display: grow the digit cells inside
 * the display glass of an already-resolved layout. display is the glass,
 * block the digit band (origin of digit 0, one cell w/h, pitch = w) of
 * digit_count cells, anns[N] the annunciator keep-outs (all target pixels,
 * anns relative to the display origin), glyph_frac the width the lit
 * segments span as a fraction of the cell. Each axis grows into the space
 * the glass and the annunciators leave, the cells may pack a little closer
 * (pitch under the cell width, never under the glyph plus a gap) and the
 * cell aspect moves by at most half; a blocked axis stays as it is. out
 * receives the new cell size, digit-0 origin and pitch; false (nothing
 * changed) when there is no room at all. The annunciators are not moved. */
typedef struct {
  int x, y, w, h, pitch;
} np_face_magnified;
bool np_face_magnify_layout(const np_face_box *display, const np_face_box *block,
                            int digit_count, const np_face_box *anns, int ann_count,
                            double glyph_frac, np_face_magnified *out);

/* DM Style: re-lay the resolved glass of a Voyager for
 * the Voyager dot matrix, which takes the left of it (L->dm_matrix), and its
 * annunciators in the three rows on the right, a place per text: f g C
 * PRGM / GRAD USER / D.MY BEGIN (G and RAD touch). The annunciators keep
 * their numbers. */
void np_face_layout_dm_display(const np_face *face, np_face_layout *layout, bool magnify);

struct np_app;
/* Open-time hook: the KML named a face (and perhaps a second one). Loads
 * them, resolves the first at its design size and fills the kml_t and image
 * buffers. */
bool np_face_open(struct np_app *a, const char *kml_path);
/* Re-resolve an adaptive face for a new canvas, switching to the KML's other
 * face when np_face_pick prefers it (the face not shown is kept for the next
 * resize). Calculator state, keys held, paper and peripherals are untouched;
 * geometry and pixels are rebuilt, and buttons keep their kml_t records (they
 * are matched by key code). A failure leaves the previous face and size in
 * place. No-op false for bitmap skins. */
/* Halve the HP-10 cell, keep it vertically centered, and return the
 * first-to-last origin distance that preserves the original row width. */
int np_hp10_compact_digits(np_face_box *cell, int count);
/* Fit the orientation selected for the available area at its design aspect. */
bool np_set_render_size_fitted(struct np_app *a, int width, int height);
bool np_set_render_size(struct np_app *a, int width, int height);
/* The rectangle {x, y, w, h} the face shown at
 * width x height takes in that raster, by np_face_resolve's arithmetic alone
 * (nothing is resolved or painted), and in rect[4] which face that is ('L'
 * or 'P'), chosen as np_set_render_size would choose it. A frontend that
 * stretches a raster it already holds onto a new canvas maps the old
 * rectangle onto the new one, and lays out again only when the face would
 * change. False for a bitmap skin or a size np_face_resolve refuses. */
bool np_face_rect(struct np_app *a, int width, int height, int rect[5]);
/* "Lock orientation". 0 lets the window's shape choose the
 * face; 'L' or 'P' keeps the landscape or the portrait face whatever the
 * shape (it letterboxes). The menu item locks np_standard_orientation; a user
 * migrated from a portrait-first twin skin is locked 'P'. Applies at the next
 * np_set_render_size. No effect on a skin with one face. */
void np_set_orientation_lock(struct np_app *a, char lock);
char np_orientation_lock(const struct np_app *a);
/* With a lock set: show the locked face at its design size (switching face if
 * needed), so a frontend that sizes its window or canvas from the design size
 * opens in the locked orientation. False when nothing changed. */
bool np_show_locked_face(struct np_app *a);
/* 'L' or 'P': the orientation of the KML's first face, the model's standard
 * one (landscape for the Voyagers, portrait for the upright models); 0 for a
 * bitmap skin. */
char np_standard_orientation(const struct np_app *a);
/* True when the skin has a landscape and a portrait face to choose from. */
bool np_has_two_orientations(const struct np_app *a);
bool np_is_adaptive(const struct np_app *a);
/* View > Magnify Display. True makes every later build
 * of the open calculator draw its digits grown inside the glass (adaptive
 * faces re-resolve now; a bitmap skin's digit geometry, segment coverage
 * and masks are rebuilt). Calculator state is untouched; the setting is
 * the frontend's to persist (per calculator on Windows). */
void np_set_magnify(struct np_app *a, bool on);
bool np_magnify(const struct np_app *a);

struct np_overlay;
/* Show an HP-41 keyboard overlay (native/overlay.h) on the adaptive face, at
 * the current size, or the plain faceplate for NULL. Takes ownership of the
 * overlay (it is freed with the app, or when replaced) whatever the result.
 * False, with a message, when the skin is a bitmap one, or the overlay's text
 * is not in the face's fonts (the plate is then left as it was). */
bool np_set_overlay(struct np_app *a, struct np_overlay *overlay, char *error, size_t error_size);
const struct np_overlay *np_overlay_shown(const struct np_app *a);
/* The colour the face paints outside its faceplate (the rounded corners and
 * any letterbox bars): its "background", black when it names none. False for
 * bitmap skins. The window outline of Windows follows what this leaves. */
bool np_face_background(const struct np_app *a, uint32_t *colour);
#endif
