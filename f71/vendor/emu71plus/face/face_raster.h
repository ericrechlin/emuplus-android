/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Rasterization of resolved adaptive faces (native/face.h). The Saturn
 * emulators use, beside np_face_paint: np_face_paint_key() and
 * np_face_annunciator_ink_around(), marked Saturn below. */
#ifndef NP_FACE_RASTER_H
#define NP_FACE_RASTER_H
#include "face.h"

/* Paint the face into width*height ARGB pixels (opaque), each switch at
 * layout->position[N]. */
bool np_face_paint(const np_face *face, const np_face_layout *layout,
                   uint32_t *pixels);
/* Paint only switch i's area (layout->switch_area[i]) with that switch at
 * position, the others at layout->position: area.w*area.h ARGB pixels,
 * opaque, equal to that region of a whole paint (tests/face.c switch). */
bool np_face_paint_switch(const np_face *face, const np_face_layout *layout, int i,
                          int position, uint32_t *pixels);
/* Paint annunciator text into a display-sized ARGB buffer (transparent
 * background, opaque dark ink), as np_render expects. */
bool np_face_paint_annunciators(const np_face *face, const np_face_layout *layout,
                                uint32_t *ann);
/* Annunciator i's text ink, unclipped, as a box relative to the display
 * origin (w = h = 0 for no ink). Its box must hold this, or the text is
 * cut off (tests/face.c annunciators). */
bool np_face_annunciator_ink(const np_face *face, const np_face_layout *layout, int i,
                             np_face_box *ink);
/* The advance width of a text in the face's regular font at a size (design pixels). */
double np_face_text_width(const np_face *face, const char *text, double size);
/* Draw the segment polygons in exact per-bit colours into a chart of
 * width*height pixels covering one digit cell (white elsewhere). */
void np_face_paint_segment_chart(const np_face_layout *layout, uint32_t *chart,
                                 int width, int height,
                                 const uint32_t bit_rgb[NP_FACE_MAX_SEGMENTS]);
/* Saturn: repaint box (layout pixels, as np_face_paint_switch does for a
 * switch's area) with key CODE pressed: its "when key CODE 1" items are
 * drawn and its "when key CODE 0" items are not, every other item as always.
 * box.w*box.h ARGB pixels, opaque, equal to that region of a whole paint
 * made with the key down. */
bool np_face_paint_key(const np_face *face, const np_face_layout *layout, int code,
                       np_face_box box, uint32_t *pixels);
/* Saturn: annunciator i's text drawn in its box (layout->ann[i]), as
 * np_face_annunciator_ink does, into box.w*box.h ARGB pixels: transparent
 * where there is no ink, black with the coverage in the alpha channel. */
bool np_face_paint_annunciator(const np_face *face, const np_face_layout *layout, int i,
                               uint32_t *pixels);
/* Saturn: like np_face_annunciator_ink, but a canvas as large again as the
 * box on every side of it, so ink outside the glass is seen too (a dot
 * matrix face has its annunciators beside the display). */
bool np_face_annunciator_ink_around(const np_face *face, const np_face_layout *layout, int i,
                                    np_face_box *ink);
/* Test hook: clear width*height pixels to opaque black and draw one item in
 * opaque white (to measure a single legend's ink). */
bool np_face_paint_item(const np_face *face, const np_face_draw *item,
                        uint32_t *pixels, int width, int height);
/* True when both fonts parse and contain every character the face prints;
 * otherwise writes a message. Called by np_face_load. */
bool np_face_fonts_valid(const np_face *face, char *error, size_t error_size);
/* Fonts and draw lists outside an adaptive face (the back-label diagrams,
 * native/back_diagram.c): fonts[0] regular, fonts[1] bold, TrueType data. */
typedef struct { const unsigned char *data; size_t size; } np_raster_font;
/* Paint a width*height ARGB window at (x,y) in the items' coordinate space. */
bool np_raster_paint(const np_raster_font fonts[2], const np_face_draw *items, size_t count,
                     uint32_t background, uint32_t *pixels, int width, int height, int x, int y);
/* Advance width in pixels of UTF-8 text at em size; < 0 when the font is unusable. */
double np_raster_text_width(const np_raster_font *font, const char *text, double size);
/* Vertical extent of the text anchor and outlines at an em of one. */
void np_raster_text_vertical_bounds(const np_raster_font *font, const char *text,
                                    double *top, double *bottom);
/* True when the font has a glyph for every character of text. */
bool np_raster_covers(const np_raster_font *font, const char *text);
/* Rasterize at the requested cell size with ceil(width) * ceil(height)
 * bytes per glyph. Missing glyphs keep their fallback coverage. With a
 * null output, validate the font only. */
bool np_raster_mono_atlas(const np_raster_font *font, const int *codepoints,
                          size_t count, double cell_width, double cell_height, unsigned char *out);
#endif
