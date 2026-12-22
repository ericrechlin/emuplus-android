//
//   scale.h
//
//   Resizable KML window: geometry and pixel routines that do not depend on
//   Windows.  SCALEWIN.C feeds them the skin, the KML elements and the LCD
//   state; tests/scale_test.c drives the same code on the host.
//
//   Lengths are in pixels.  "Source" pixels belong to the skin bitmap as the
//   KML authored it, "client" pixels to the window.
//
//   Free software, under the terms of the GNU General Public License as
//   published by the Free Software Foundation: version 2 of the License, or
//   (at your option) any later version.  It comes without any warranty.
//

#if !defined _SCALE_H
#define _SCALE_H

// 64 bit integers: Visual C++ 6 has __int64, not long long
#if defined(_MSC_VER) && _MSC_VER < 1300
typedef __int64 ScaleInt64;
typedef unsigned __int64 ScaleUint64;
#else
typedef long long ScaleInt64;
typedef unsigned long long ScaleUint64;
#endif

// Visual C++ 6 cannot convert an unsigned 64 bit integer to a floating point number (C2520), but a signed one
#if defined(_MSC_VER) && _MSC_VER < 1300
#define ScaleUint64ToDouble(n) ((double) (ScaleInt64) (n))
#else
#define ScaleUint64ToDouble(n) ((double) (n))
#endif

#include "TERMINAL.H"						// the screen of the HP-IL video device

typedef unsigned int ScalePixel;				// 0x00BBGGRR, the byte order of a 32 bit DIB

typedef struct ScaleRect
{
	int x, y, w, h;
} ScaleRect;

typedef struct ScaleSurface						// pix points to the top left pixel
{
	ScalePixel *pix;
	int w, h;
	int pitch;									// pixels per row, negative for a bottom up DIB
} ScaleSurface;

typedef struct ScaleRatio						// client pixels per source pixel
{
	int mul, div;								// div > 0
} ScaleRatio;

typedef struct ScaleMap							// client = client0 + (source - src0) * ratio, per axis
{
	ScaleRatio rx, ry;
	int srcX, srcY, clientX, clientY;
} ScaleMap;

typedef struct ScaleSettings
{
	int allow, lockProportions, smoothScreen, snapToInteger;
} ScaleSettings;

//################
//#
//#    Geometry
//#
//################

int ScaleMulDiv(int v, int mul, int div);		// round(v * mul / div)
ScaleRatio ScaleRatioMake(int mul, int div);	// reduced, div > 0
int ScaleRatioCmp(ScaleRatio a, ScaleRatio b);	// sign of a - b
int ScaleMapX(const ScaleMap *m, int src);
int ScaleMapY(const ScaleMap *m, int src);
ScaleRect ScaleMapRect(const ScaleMap *m, ScaleRect r);		// the edges of r rounded, each on its own
ScaleRect ScaleMapExact(const ScaleMap *m, ScaleRect r);		// the size the scale gives r, round(w * ratio) x round(h * ratio), centred on the scaled r
ScaleRect ScaleIntersect(ScaleRect a, ScaleRect b);
ScaleRect ScaleUnion(ScaleRect a, ScaleRect b);
int ScaleIsEmpty(ScaleRect r);

//################
//#
//#    Snap to whole LCD pixels
//#
//#    A dot of the LCD takes zoomX x zoomY source pixels in the script.  Below
//#    the size of the script the snap points are the scales at which an axis
//#    takes whole client pixels per dot: k / zoomX and k / zoomY below 1,
//#    k = 1, 2, ...  With Zoom 4 they are 1/4, 1/2 and 3/4 of the size of the
//#    script, with Zoomxy 8 12 every k / 8 and k / 12 below it.  From the size
//#    of the script up the points are its whole multiples, 1, 2, 3, ..., as
//#    with Snap to Integer before.
//#
//#    Around a point the window holds it as soon as a drag reaches the band of
//#    the point, and follows the mouse again only outside it.  On either side
//#    of its point a band reaches 0.1, or half the distance to the next point
//#    where the points lie nearer together than 0.2: the bands of two
//#    neighbours meet halfway between them, and a drag that leaves one band
//#    into the other takes that point at once.  So the band of a whole
//#    multiple reaches 0.1 upwards, as before.  A window that rests inside a
//#    band, not at its point, is snapped when the drag enters the band from
//#    outside, as before.
//#
//################

typedef struct ScaleSnap
{
	int zoomX, zoomY;							// source pixels per dot of the LCD
	int den;									// their least common multiple: a point is locked / den
	int locked;									// the point held, as locked / den; 0 = none
	ScaleRatio last;							// the previous unsnapped scale
	int whole, limit;								// whole zoom step and last allowed point (0 = unlimited)
	int below;									// only the points up to the size of the script count
} ScaleSnap;

void ScaleSnapStart(ScaleSnap *s, ScaleRatio now, int zoomX, int zoomY);
ScaleRatio ScaleSnapApply(ScaleSnap *s, ScaleRatio raw);
void ScaleSnapFace(ScaleSnap *s, int units, ScaleRatio maxZoom);
void ScaleSnapFaceStep(ScaleSnap *s, ScaleRatio step, ScaleRatio maxZoom);

// The face window's outer size, including any width-dependent menu rows.
typedef struct ScaleFaceViewport
{
	int width, height, frameW, frameH;
	int (*menuHeight)(int);
} ScaleFaceViewport;

int ScaleFaceClientFits(int w, int h, const ScaleFaceViewport *view);
int ScaleFaceMinZoom(int srcW, int srcH, int units);
int ScaleFaceMaxZoom(int srcW, int srcH, int units, const ScaleFaceViewport *view);
ScaleRatio ScaleFaceDefaultZoom(int srcW, int srcH, int units, const ScaleFaceViewport *view);

//################
//#
//#    Window size
//#
//################

#define SCALE_MAX_SIDE 8192					// longest window side
#define SCALE_FACE_MAX_PIXELS (SCALE_MAX_SIDE * SCALE_MAX_SIDE)
#define SCALE_MAX_PIXELS 16777216			// client pixels, 64 MB as 32 bit pixels

typedef struct ScaleSizeState
{
	ScaleSnap snapX, snapY;
	int maxPixels;
	int startW, startH;						// client size when the drag began
} ScaleSizeState;

// zoomX, zoomY: the source pixels per dot of the LCD, which tell the snap where the whole ones are
void ScaleSizeStart(ScaleSizeState *st, ScaleRatio nowX, ScaleRatio nowY, int clientW, int clientH,
					int zoomX, int zoomY);
void ScaleSizeLimit(int srcW, int srcH, int *pnMinW, int *pnMinH);
// drive: 0 = the width follows the request, 1 = the height, -1 = the axis that moved further.
// With snapToInteger the scale catches at every point; with the screen taking whole pixels per dot
// (smoothScreen 0) it catches up to the size of the script without snapToInteger
void ScaleSizeFit(const ScaleSettings *set, ScaleSizeState *st, int srcW, int srcH,
				  int reqW, int reqH, int drive,
				  ScaleRatio *outX, ScaleRatio *outY, int *pnClientW, int *pnClientH);

// A dragged window: which edge is dragged, per axis
#define SCALE_EDGE_NONE 0
#define SCALE_EDGE_LOW  1						// left, top
#define SCALE_EDGE_HIGH 2						// right, bottom

typedef struct ScaleWinRect
{
	int left, top, right, bottom;
} ScaleWinRect;

// Put a client area of w x h into a dragged window rectangle, frame included;
// the edge opposite the dragged one stays where it is.
void ScalePlaceDragged(ScaleWinRect *r, int hEdge, int vEdge, int frameW, int frameH, int w, int h);
// The largest client area that is a whole multiple of srcW x srcH and fits into availW x availH
void ScaleSizeMaximize(int srcW, int srcH, int availW, int availH, int *pnW, int *pnH);

//################
//#
//#    Preferred zoom levels
//#
//################

// The zoom levels a user picks from: below the size of the script every scale at which a dot of the LCD
// takes whole pixels, then the whole multiples as far as the window takes them and up to four.
// zoomX, zoomY: the source pixels per dot of the LCD, 1 without a dot matrix; srcW, srcH: the size of the script
int ScaleZoomCount(int zoomX, int zoomY, int srcW, int srcH);
// The ratio of level i, 0 to ScaleZoomCount() - 1, from the smallest
ScaleRatio ScaleZoomLevel(int zoomX, int zoomY, int srcW, int srcH, int i);
// The level the window of nowX x nowY is at: its ratio, or the closest client size within one pixel on both axes; -1 at none of them
int ScaleZoomIndex(int zoomX, int zoomY, int srcW, int srcH, ScaleRatio nowX, ScaleRatio nowY);
// The level Zoom In (nDirection above 0) or Zoom Out (below 0) goes to from that window; -1 when there is none
int ScaleZoomStep(int zoomX, int zoomY, int srcW, int srcH, ScaleRatio nowX, ScaleRatio nowY, int nDirection);
// The level a window opens at: -1 when a window of the scale nowX x nowY fits into availW x availH with
// extraW x extraH of window around its client area; else the largest level whose window does, or the smallest one
int ScaleZoomFit(int zoomX, int zoomY, int srcW, int srcH, int extraW, int extraH,
				 int availW, int availH, ScaleRatio nowX, ScaleRatio nowY);
// Include the extra height of wrapped menu rows at a given client width.
int ScaleZoomFitMenu(int zoomX, int zoomY, int srcW, int srcH, int extraW, int extraH,
				 int availW, int availH, ScaleRatio nowX, ScaleRatio nowY, int limitToOne, int (*menuHeight)(int));

//################
//#
//#    Pixel primitives
//#
//################

// Write the sr rectangle of src to the dr rectangle of dst.  Only the part of
// dr inside clip is computed; clip may be NULL for all of dr.
void ScaleResample(ScaleSurface *dst, const ScaleRect *clip, const ScaleRect *dr,
				   const ScaleSurface *src, const ScaleRect *sr);
// The same, but treat src as a mask of the pixels that differ from its upper
// left pixel and blend color over dst by the filtered mask.
void ScaleBlendMask(ScaleSurface *dst, const ScaleRect *clip, const ScaleRect *dr,
					const ScaleSurface *src, const ScaleRect *sr, ScalePixel color);
// A grid of cols x rows dots at x, y, each stepX x stepY in 1/256 client pixel.
// An on dot has the colour on; with opaque an off dot has the colour off, else
// the pixel below it stays.  dots[ix + iy * stride] is 0 for off, maxLevel for on.
void ScaleDrawGrid(ScaleSurface *dst, const ScaleRect *clip, int x, int y, int stepX, int stepY,
				   int cols, int rows, const unsigned char *dots, int stride, int maxLevel,
				   ScalePixel on, ScalePixel off, int opaque);
// The same, but multiply src onto what is in dr, channel by channel.
void ScaleMultiply(ScaleSurface *dst, const ScaleRect *clip, const ScaleRect *dr,
				   const ScaleSurface *src, const ScaleRect *sr);

//################
//#
//#    Annunciators: how the Opaque command of a KML script draws one
//#
//################

#define SCALE_OPAQUE_OMITTED	(-1)			// the script has no Opaque command for it
#define SCALE_MODE_TRANSPARENT	0				// a mask of the pixels of its sprite takes the ink
#define SCALE_MODE_OPAQUE		1				// the sprite is copied over what lies below it
#define SCALE_MODE_BLEND		2				// the sprite is multiplied onto what lies below it

#define SCALE_COLOR_UNDEFINED	0xFFFFFFFFu		// a KML colour that the script left undefined

// The mode of an annunciator: the value of its Opaque command, or nDefault when it is omitted
int ScaleOpaqueMode(int nValue, int nDefault);
// What the record of an annunciator takes for the parameter of its Opaque
// command: 0, 1 or 2 as given, and opaque for any other value, as a script
// that knew only 0 and 1 meant it
int ScaleOpaqueValue(unsigned long nParam);
// Whether it is shown: while the calculator has set it and the display is
// lit; a transparent one also needs its ink.
int ScaleAnnunciatorOn(int mode, int set, int lit, ScalePixel ink);
// A colour channel of the base with one of the sprite multiplied onto it,
// (base * sprite + 127) / 255: white leaves the base, black gives black
int ScaleMultiplyChannel(int base, int sprite);

//################
//#
//#    The frame: skin, LCD and KML elements at the current window scale
//#
//################

#define SCALE_LCD_NONE 0						// no LCD
#define SCALE_LCD_DOTS 1						// dot matrix, drawn from the dot states
#define SCALE_LCD_ART  2						// 7-segment: a composed image, resampled like the skin

typedef struct ScaleLcd
{
	int kind;
	ScaleRect src;								// LCD rectangle in the skin
	const ScaleSurface *art;					// ART: the composed image, src.w x src.h
	const unsigned char *dots;					// DOTS: dot states, 0 = off, maxLevel = on
	int maxLevel;
	int cols, rows, stride;						// DOTS, one matrix: columns, rows and dots per line
	int zoomX, zoomY;							// DOTS: source pixels per dot
	int cells, cellCols, cellRows;				// DOTS: > 1: digit cells of cellCols x cellRows dots
	int cellX, cellY, cellPitch;				//      the first cell, at (cellX, cellY) from the corner of the
												//      LCD rectangle, in source pixels; cellPitch: cell distance
	int hasOff;									// DOTS, one matrix: the screen has a background colour
	const unsigned char *rowOn;					// DOTS, one matrix: which dot rows are driven, one byte each;
												//      NULL: all.  A row that is not driven shows the skin, dots or not
	int opaqueCells;							// DOTS, cells: off dots have a colour of their own
	ScalePixel off, on;							// DOTS: the colours of an off and an on dot
	int annInLcd;								// the annunciators of the script lie inside the LCD rectangle
} ScaleLcd;

typedef struct ScaleLcdLayout					// where the LCD draws at the window scale
{
	int levelX, levelY;							// client pixels per dot when whole; 0: the window scale
	ScaleRect area;								// client rectangle the LCD may use: its rectangle of the skin with the size the window scale gives it
	ScaleRect rect;								// client rectangle the matrix fills; digit cells: their row as it is drawn,
												// which the rounding of the scale can put a pixel outside the area
	int x, y, stepX, stepY, pitch;				// grid origin, dot pitch, cell pitch; 1/256 client pixel
} ScaleLcdLayout;

typedef struct ScaleAnnunciator
{
	ScaleRect pos;								// Offset in the skin
	ScaleRect down;								// Down in the sprite bitmap, or in the skin without one
	int mode;									// SCALE_MODE_TRANSPARENT, SCALE_MODE_OPAQUE or SCALE_MODE_BLEND
	int on;
	ScalePixel color;							// the ink
	const unsigned char *mask;					// TRANSPARENT: which pixels of the sprite take the ink, one byte each, row by
												//      row from its upper left corner; NULL: those that differ from it
} ScaleAnnunciator;

typedef struct ScaleButton
{
	ScaleRect pos;								// Offset and Size in the skin
	ScaleRect down;								// Down in the skin
	int type;									// KML Type
	int onLcd;									// mostly over the LCD: follows the LCD transform
	int pressed;
} ScaleButton;

struct FaceFrame;							// FACE.C: a .face skin, drawn as vectors at the window size

typedef struct ScaleFrame
{
	const ScaleSurface *bg;						// the skin as loaded
	ScaleRect bgRect;							// the Background block inside it
	ScaleMap map;								// the window scale
	ScaleSurface *out;							// the window, client pixels
	ScaleLcd lcd;
	ScaleLcdLayout layout;
	int stretchPixels;                          // allow independent horizontal and vertical dot scales
	ScaleMap lcdMap;							// the transform of the LCD softkeys
	const ScaleSurface *sprites;				// annunciator bitmap of the Lcd block, else NULL
	const ScaleAnnunciator *ann;
	int nAnn;
	const ScaleButton *btn;
	int nBtn;
	struct FaceFrame *face;						// a .face skin (FACEWIN.C): the frame draws it, bg is NULL
	TerminalStyle termStyle;
	const Terminal *term;						// the screen of the HP-IL video device over the glass of the face, else NULL: the dots
} ScaleFrame;

// at least half of pos lies inside lcd
int ScaleMostlyOnLcd(ScaleRect pos, ScaleRect lcd);
// smooth: 0 = a dot matrix takes whole pixels per dot as far as the window allows
void ScaleLayoutFrame(ScaleFrame *f, int smooth);
// The client rectangle that holds every pixel a change of the part r of the LCD, in source pixels, can alter
ScaleRect ScaleLcdPartRect(const ScaleFrame *f, ScaleRect r);
// Client bounds of a native artwork change, including the filter footprint.
ScaleRect ScaleArtworkBounds(const ScaleFrame *f, ScaleRect pos, int onLcd);
// Bring the client rectangle up to date: skin, LCD, the annunciators that are on, the buttons that are pressed
void ScalePaint(const ScaleFrame *f, const ScaleRect *client);
int ScaleHitButton(const ScaleFrame *f, int i, int x, int y);
//################
//#    A .face skin (FACE.C)
//################

// The least window side ScaleSizeLimit() allows: 32, as before, until a skin
// needs more (a face is resolved from 64)
void ScaleMinSide(int px);
// The dot matrix of the frame in the client rectangle area: the matrix
// without cells of ScaleLayoutFrame(), for a frame whose LCD rectangle is in
// client pixels already. smooth as in ScaleLayoutFrame()
void ScaleLayoutMatrix(ScaleFrame *f, ScaleRect area, int smooth);
// One matrix without cells, every row driven: the background colour where the
// LCD has one, then the dots, as far as clip
void ScalePaintDots(ScaleSurface *dst, const ScaleRect *clip, const ScaleLcd *lcd, const ScaleLcdLayout *l);
// The pressed button i as its KML Type draws it, every type but 0, whose
// artwork ScalePaint() composes from the skin
void ScalePaintButton(const ScaleFrame *f, int i, const ScaleRect *clip);
// Blend color over dst by a coverage of 0..255, cov[y * stride + x], of the
// w x h rectangle at (x, y), as far as clip
void ScaleBlendInk(ScaleSurface *dst, const ScaleRect *clip, int x, int y,
				   const unsigned char *cov, int stride, int w, int h, ScalePixel color);

#endif
