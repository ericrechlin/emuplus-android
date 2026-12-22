//
//   face.h
//
//   A .face skin in the resizable KML window: the frame. The format is
//   Nonpareil's (face/face.h, face/face_raster.h); FACEWIN.C loads the face a
//   KML names and SCALEWIN.C shows it in a frame whose face member is set.
//
//   The face is resolved and rasterised once, for each client size; a frame
//   then copies that picture and draws the LCD, the annunciators that are on
//   and the buttons that are pressed over it, as WM_PAINT does for a bitmap.
//   Without Windows, like SCALE.H: tests/face_test.c drives the same code on
//   the host.
//
//   Free software, under the terms of the GNU General Public License as
//   published by the Free Software Foundation: version 2 of the License, or
//   (at your option) any later version.  It comes without any warranty.
//

#if !defined _FACE_H
#define _FACE_H

#include "SCALE.H"
#if defined EMUPLUS_VC6 || defined EMUPLUS_FACE89
#define FACE_HEADER "face89/face.h"			// the renderer in C89 (tools/face89.py), which Visual C++ 6 compiles
#define FACE_RASTER_HEADER "face89/face_raster.h"
#else
#define FACE_HEADER "face/face.h"
#define FACE_RASTER_HEADER "face/face_raster.h"
#endif
#include FACE_HEADER

typedef struct
{
	int key;								// the key of the face this button shows, -1: none
	ScaleRect pos;							// client pixels
	ScaleRect cover;						// what a press repaints
} FaceButton;

typedef struct
{
	int index;								// the annunciator of the face, -1: none
	ScaleRect box;							// client pixels
	unsigned char *cov;						// its text as ink, once it was lit: np_face_paint_annunciator()
	int stride;								// bytes per row of cov
} FaceAnnunciator;

struct FaceFrame
{
	const np_face *face;					// borrowed: FACEWIN.C owns it
	int designHeight, viewHeight;           // terminal keyboard can crop the artwork
	int sideWithHints;
	ScaleRatio bitmapZoom;
	int rowsCropped, topPixels;
	int rowsOmitted, omitAt, omitPixels;    // hidden hint strip in the artwork
	int bottomRim, rimAt, rimSource;        // design height and destination/source rows of the bottom rim
	int sourceW, sourceH;					// canvas dimensions at the source LCD zoom, if constrained
	int w, h;								// the client size of layout and pix
	ScalePixel *pix;						// the face rasterised for w x h, top down
	np_face_layout layout;					// resolved for w x h
	int keys;								// keys of the face
	bool *down;								// per key: "when key" items draw it pressed
	ScalePixel **tile;						// per key: its cover as pressed, once it was pressed
	int nBtn;
	FaceButton *btn;
	ScaleButton *view;						// the buttons in client pixels, for the KML button types
	int nAnn;
	FaceAnnunciator *ann;
	unsigned char *termInk;					// the screen of the HP-IL video device: the coverage of every glyph, once a window size asked for it
	const unsigned char *termFont;
	int termFontChoice, termGlyphCount;
	double termW, termH;						// the cell of that screen the coverages are for, in client pixels
	ScaleRect hintStrip;                   // cached Heros legends in the background
	int hintPressed;                       // 1 through 12, or zero
};
typedef struct FaceFrame FaceFrame;

// The frame of a face. keyOf[i] is the key of the face that button i of the
// KML shows, -1 for none; nAnn annunciators, by their number in the emulator.
// The face is borrowed: FACEWIN.C frees it with FaceFrameFree().
int FaceFrameSizeValid(int w, int h);
FaceFrame *FaceFrameNew(const np_face *face, const int *keyOf, int nBtn, int nAnn);
void FaceFrameFree(FaceFrame *ff);
// Forget the picture and what was made for its size: the next layout resolves
// the face again (the compact view was switched)
void FaceFrameInvalidate(FaceFrame *ff);

// ScaleKmlStart() to ScaleKmlStop() of SCALEWIN.C: the face the KML names is
// shown in the window
int FaceSkinActive(void);
// The frame of that face. NULL without one, or out of memory
FaceFrame *FaceSkinStart(void);
void FaceSkinStop(void);
int FaceAlternateSize(int *width, int *height);
// Install the other prepared skin. The caller holds the GDI lock.
int FaceSwitchOrientation(FaceFrame **frame);

// Relayout() of SCALEWIN.C, after ImportButtons(): the buttons in client
// pixels. A button shows a key of the face where the face has that key
void FaceImportButtons(ScaleButton *btn, int nBtn, const ScaleFrame *f);
// Relayout(), after the annunciators were imported: those the face has, in
// client pixels
void FaceImportAnnunciators(ScaleAnnunciator *ann, int nAnn, const ScaleFrame *f);
// ScaleLayoutFrame() for a frame with a face: resolve and rasterise the face
// for the client area, and lay out the LCD in its display rectangle
void FaceFrameLayout(ScaleFrame *f, int smooth);
// ScalePaint() for a frame with a face
void FaceFramePaint(const ScaleFrame *f, const ScaleRect *client);
ScaleRect FaceHintBounds(const FaceFrame *ff, int hint);
ScaleRatio FaceBitmapZoom(const FaceFrame *ff, int width, int cols, int rows, int inset);
const ScalePixel *FaceArtworkRow(const FaceFrame *ff, int y);
// Map a changed LCD rectangle from the skin's coordinates to client pixels.
ScaleRect FaceLcdRect(const ScaleFrame *f, ScaleRect skin);

#endif
