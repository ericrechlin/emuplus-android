// Picture buffers of the calculator: the emulator paints one, the view draws another, and a finished picture
// changes hands by swapping roles, never by copying the whole picture and never under the emulator's drawing
// lock.
//
// Four buffers have one role each (or none):
//   back     the emulator paints here
//   latest   the last picture the emulator finished (the view's next frame)
//   viewing  what the view drew in its latest frame (the renderer may still read it)
//   prior    what the view drew one frame before (the renderer is done with it by the time a new frame is recorded
//            only if it is not this one, so it keeps its role for one more frame)
//
// The emulator paints in rectangles. A buffer that becomes the back buffer misses what was painted into the other
// buffers since it was last up to date, so the paint rectangles are remembered per buffer and only those are copied
// into a new back buffer (typically a key or the display, the whole picture only after a full repaint).
//
// One small lock guards the roles and the rectangles. It is held for a few instructions, never while painting or
// copying pixels, and it is not the drawing lock.

#ifndef PICTURE_SWAP_H
#define PICTURE_SWAP_H

#include <pthread.h>

#define PICTURE_COUNT 4

typedef struct {
	int left, top, right, bottom;			// empty when right <= left or bottom <= top
} PictureRect;

typedef struct {
	pthread_mutex_t lock;
	int width, height;
	int back, latest, viewing, prior;		// buffer numbers, -1 for none
	PictureRect stale[PICTURE_COUNT];		// what each buffer misses of the latest picture
	PictureRect dirty;						// painted into the back buffer since the last publish
} PictureSwap;

#define PICTURE_SWAP_INITIALIZER { PTHREAD_MUTEX_INITIALIZER, 0, 0, 0, -1, -1, -1, {{0,0,0,0}}, {0,0,0,0} }

// What to copy after a publish so the new back buffer holds the picture just published.
typedef struct {
	int from, to;
	PictureRect rect;
} PictureCatchUp;

// New buffers of this size: nothing is published, buffer 0 is the back buffer, the others miss everything.
void picture_init(PictureSwap *p, int width, int height);

// The emulator painted this rectangle into the back buffer.
void picture_damage(PictureSwap *p, int left, int top, int right, int bottom);

// The emulator finished a picture. Returns 0 when nothing was painted since the last publish; else the back buffer
// becomes the latest picture, another buffer becomes the back buffer, and *catchUp says what to copy into it
// (an empty rectangle when nothing).
int picture_publish(PictureSwap *p, PictureCatchUp *catchUp);

// The view wants the latest finished picture: its buffer number, or -1 when none was published yet.
int picture_acquire(PictureSwap *p);

// The buffer the emulator paints.
int picture_back(PictureSwap *p);

int picture_rect_empty(const PictureRect *r);

#endif
