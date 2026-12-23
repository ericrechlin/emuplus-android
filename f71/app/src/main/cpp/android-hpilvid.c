// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

// The HP-IL video device of the Large Screen for Android: the
// adapter of the embedded ILVideo80 device (ilvideo/), as HPILVID.C is for
// Windows. The device lives on the thread that delivers the frames of the
// loop (the thread of the calculator). The view takes a copy of its screen on
// the UI thread, and the repaint is requested through the UI callbacks.

#include <stdatomic.h>
#include <pthread.h>

#include "pch.h"
#include "Emu71.h"
#include "hpil.h"
#include "scalewin.h"
#include "android-hpil.h"
#include "line-seen.h"
#include "ilvideo/video.h"

static IlVideo *video;
static pthread_mutex_t videoLock = PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t videoOnce = PTHREAD_ONCE_INIT;
static atomic_int videoPosted, videoOrder, videoReset;
static BOOL attached;						// the HP-IL interface with the video device exists
static BOOL calculatorShown;				// the screen last showed the display line of the calculator
static atomic_int internalScreen = 1;		// View, Show Internal Screen: the last row of the screen is the display line of the calculator
static int gridCols = 80, gridRows = 25;	// the screen of the window, as Emu71/DOS has the screen of the PC

static void InitVideo(void)
{
	video = IlVideoCreate(80,25);
}

static void EnsureVideo(void)
{
	pthread_once(&videoOnce,InitVideo);
}

void HpilVideoInit(void)
{
	attached = TRUE;
	EnsureVideo();
	atomic_store(&videoReset,1);
}

void HpilVideoDetach(void)
{
	EnsureVideo();
	attached = FALSE;
	calculatorShown = FALSE;
	HpilVideoOrder(HPIL_VIDEO_OFF);
	HpilVideoLock();
	if (video) TerminalHardReset(IlVideoScreen(video));
	HpilVideoUnlock();
}

void HpilVideoLock(void) { pthread_mutex_lock(&videoLock); }
void HpilVideoUnlock(void) { pthread_mutex_unlock(&videoLock); }
const Terminal *HpilVideoScreen(void) { return IlVideoScreen(video); }

void HpilVideoOrder(int order)
{
	atomic_store(&videoOrder,order);
}

int HpilVideoGetOrder(void)
{
	return atomic_load(&videoOrder);
}

// The rows of the loop display: the screen without the row for the internal screen of the
// calculator, which Emu71/DOS reserves under its display area too
static int Reserved(void)
{
	return atomic_load(&internalScreen) && gridRows > 1 ? 1 : 0;
}

// cols x rows is the screen of the window
BOOL HpilVideoSize(int cols, int rows)
{
	EnsureVideo();
	HpilVideoLock();
	gridCols = cols;
	gridRows = rows;
	if (video) IlVideoResize(video,cols,rows - Reserved());
	HpilVideoUnlock();
	return video != NULL;
}

BOOL HpilVideoInternalScreen(void)
{
	return atomic_load(&internalScreen) != 0;
}

// The setting changed: the loop display gives its last row up or takes it back, with the text
// that it has in the rows that stay. The view shows the result when it takes the next message
void HpilVideoShowInternalScreen(BOOL on)
{
	EnsureVideo();
	atomic_store(&internalScreen,on != FALSE);
	HpilVideoLock();
	if (video) IlVideoResize(video,gridCols,gridRows - Reserved());
	HpilVideoUnlock();
	atomic_store(&videoPosted,0);
}

// The frames of the loop come from the thread of the calculator: the UI
// thread takes the screen when it paints (ScaleVideoMessage())
static void VideoChanged(void)
{
	int expected = 0;

	if (atomic_compare_exchange_strong(&videoPosted,&expected,1))
	{
		AndroidGlassInvalidate();			// android-terminal.c: the glass is stale, the view paints it
	}
}

// The display line of the calculator, 96 characters in two nibbles each
#define DSPBUF		0x2F480
// The state of the ROM's display device and its address, one and four nibbles (HPIL.C)
#define DSPSET		0x2F7B1
#define DSPDEV		0x2F78D

// The line of the calculator on the last rows of the screen, inverse, as the
// calculator itself shows it while the ROM displays there and not on the
// loop display: the Large Screen has no display of its own
static void CalculatorLine(Terminal *t)
{
	LPBYTE pbyLine = IRAM(DSPBUF);
	int rows = (96 + t->cols - 1) / t->cols, i, at = (t->firstRow + t->rows - rows) * t->cols;

	if (rows > t->rows) { rows = t->rows; at = t->firstRow * t->cols; }
	ZeroMemory(t->cells + (size_t) at,(size_t) rows * t->cols);
	for (i = 0; i < 96 && i < rows * t->cols; ++i)
	{
		BYTE ch = pbyLine[2 * i] | (pbyLine[2 * i + 1] << 4);

		// bit 7 is inverse there too: an inverse character on the inverse line is plain
		t->cells[(size_t) at + i] =
			(ch & 0x7F) > 31 && (ch & 0x7F) < 127 ? (BYTE) ((ch & 0x80) ? ch & 0x7F : ch | 0x80) : 0xA0;
	}
	for (; i < rows * t->cols; ++i) t->cells[(size_t) at + i] = 0xA0;
	t->cursorOn = 0;
}

// The internal screen of the calculator under the loop display (HPILVID.C of the Windows program): the
// row is the display line of the calculator, as many characters of it as the screen is wide, in the
// color of its own (the renderer takes it from lcdRows)
static BYTE InternalChar(const BYTE *pbyLine, int i, int roman8)
{
	BYTE ch = i < 96 ? (BYTE) (pbyLine[2 * i] | (pbyLine[2 * i + 1] << 4)) : 0x20;

	// bit 7 is inverse, as it is on the LCD: with the Roman-8 character set of the loop display
	// the cells have no inverse and the character is plain
	return (ch & 0x7F) > 31 && (ch & 0x7F) < 127 ? (BYTE) (roman8 ? ch & 0x7F : ch) : 0x20;
}

static void InternalLine(Terminal *t)
{
	LPBYTE pbyLine = IRAM(DSPBUF);
	int rows = t->rows, cols = t->cols, i;
	unsigned char *line;

	if (rows + 1 > TERMINAL_BUFFER_ROWS) return;
	if (t->firstRow)							// the rows from the top of the buffer on
	{
		memmove(t->cells,t->cells + (size_t) t->firstRow * cols,(size_t) rows * cols);
		t->firstRow = 0;
	}
	line = t->cells + (size_t) rows * cols;
	for (i = 0; i < cols; ++i) line[i] = InternalChar(pbyLine,i,t->roman8);
	t->rows = rows + 1;
	if (t->bufferRows < t->rows) t->bufferRows = t->rows;
	t->lcdRows = 1;
}

// The screen in a saved calculator (core/files.c), as HPILVID.C has it for
// Windows: its size (0 without the video device on the loop), the bytes, and
// taking them back when the calculator is opened. The screen keeps the size of
// the view; the view's timer sees the new serial and repaints
DWORD HpilVideoStateSize(void)
{
	DWORD size;

	if (!attached || !video) return 0;
	HpilVideoLock();
	size = (DWORD) TerminalStateSize(IlVideoScreen(video));
	HpilVideoUnlock();
	return size;
}

DWORD HpilVideoSaveState(BYTE *pbyData, DWORD dwSize)
{
	DWORD written;

	if (!attached || !video) return 0;
	HpilVideoLock();
	written = (DWORD) TerminalSaveState(IlVideoScreen(video),pbyData,dwSize);
	HpilVideoUnlock();
	return written;
}

BOOL HpilVideoLoadState(const BYTE *pbyData, DWORD dwSize)
{
	BOOL ok;

	EnsureVideo();
	if (!video) return FALSE;
	HpilVideoLock();
	ok = TerminalLoadState(IlVideoScreen(video),pbyData,dwSize);
	if (ok) IlVideoResize(video,gridCols,gridRows - Reserved());
	HpilVideoUnlock();
	return ok;
}

// The screen of the window: the loop display, and with the internal screen on its row under it
void HpilVideoSnapshot(Terminal *out)
{
	HpilVideoLock();
	*out = *IlVideoScreen(video);
	HpilVideoUnlock();
	out->lcdRows = 0;
	if (HpilVideoInternalScreen()) InternalLine(out);
}

static Terminal snapshot;

// The timer of the view: true when the screen of the device is not the one the view last took, or the
// line of the calculator is on it. This covers a change whose repaint request the view dropped.
BOOL HpilVideoStale(void)
{
	BOOL stale;

	if (!video) return FALSE;
	HpilVideoLock();
	stale = IlVideoScreen(video)->serial != snapshot.serial;
	HpilVideoUnlock();
	if (!stale && HpilVideoInternalScreen() && bDocumentAvail)
	{
		// the row of the internal screen is the display line of the calculator: has it changed?
		if (!snapshot.lcdRows || snapshot.rows < 1) stale = TRUE;
		else
		{
			LPBYTE pbyLine = IRAM(DSPBUF);
			const unsigned char *row = snapshot.cells + (size_t) (snapshot.rows - 1) * snapshot.cols;

			for (int i = 0; i < snapshot.cols && !stale; ++i)
				stale = row[i] != InternalChar(pbyLine,i,snapshot.roman8);
		}
	}
	if (stale) atomic_store(&videoPosted,0);
	return stale || calculatorShown;
}

// The UI thread: the screen changed, take it
void HpilVideoMessage(void)
{

	atomic_store(&videoPosted,0);
	// without the Large Screen the message only follows the display of the calculator
	if (attached && ScaleLcdShown()) { HpilDisplayState(); return; }
	if (!video) return;
	HpilVideoSnapshot(&snapshot);
	if (attached) HpilDisplayState();
	// the internal screen has its own row; the inverse line is for the calculator that displays
	// there when the screen has no such row
	calculatorShown = attached && HpilDisplayOnCalculator() && !snapshot.lcdRows;
	if (calculatorShown) CalculatorLine(&snapshot);
	ScaleVideoScreen(&snapshot);
}

// The display of the calculator changed: without the Large Screen the display
// device of the ROM is followed; with it, the line of the calculator is shown
// from the moment the ROM gave the loop display up until the calculator
// displays on the loop again
// With the Large Screen the core calls this at every tick of its display timer, about 60 times a second,
// also when nothing changed. Only another display line, or a line that comes or goes, is painted then: a
// phone would otherwise paint the screen without a pause while the calculator waits. The state of the ROM's
// display device counts too, as the view follows it when it paints (HpilDisplayState()). A repaint that the
// view dropped is found by its timer (HpilVideoStale())
void HpilVideoLcdChanged(void)
{
	static LineSeen seen = { .state = -1 };
	BOOL changed;
	int state;

	if (!((attached && (ScaleLcdShown() || HpilDisplayOnCalculator())) || calculatorShown ||
		(HpilVideoInternalScreen() && !ScaleLcdShown()))) return;
	if (!ScaleLcdShown() && bDocumentAvail)
	{
		state = (attached ? 1 : 0) | (HpilDisplayOnCalculator() ? 2 : 0) | (calculatorShown ? 4 : 0) |
			(HpilVideoInternalScreen() ? 8 : 0);
		HpilVideoLock();
		changed = LineSeenChanged(&seen,state,IRAM(DSPBUF),IRAM(DSPSET),IRAM(DSPDEV));
		HpilVideoUnlock();
		if (!changed) return;
	}
	VideoChanged();
}

// The timer of the terminal follows the display of the calculator. When ON
// interrupted an HP-IL transfer that waited for its device, the ROM gave the
// loop display up: it is selected again, with the loop addressed anew, so
// that the calculator displays on it from its next output on, as after
// DISPLAY IS DISPLAY
void HpilVideoTimer(void)
{
	if (!attached || nState != SM_RUN) return;
	HpilDisplayState();
	if (HpilDisplayDropped())
	{
		SwitchToState(SM_INVALID);			// the calculator is paused while its ROM's display device is written
		HpilTopologyChanged();
		SwitchToState(SM_RUN);
	}
}

WORD HpilVideoFrame(WORD frame)
{
	WORD result;
	unsigned serial;
	BOOL changed;
	int listened;
	Terminal *screen;

	if (!video) return frame;
	HpilVideoLock();
	if (atomic_exchange(&videoReset,0)) IlVideoResetAddress(video);
	screen = IlVideoScreen(video);
	serial = screen->serial;
	result = IlVideoFrame(video,frame,&listened);
	changed = serial != screen->serial;
	HpilVideoUnlock();

	if (changed) VideoChanged();
	return result;
}
