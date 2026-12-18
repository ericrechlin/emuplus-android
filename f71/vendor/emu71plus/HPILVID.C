/* Windows adapter for the embedded ILVideo80 device. GPL-2.0-or-later. */
#include "pch.h"
#include "Emu71.h"
#include "scalewin.h"
#include "HPILVID.H"
#include "hpil.h"
#include "ilvideo/video.h"

static IlVideo *video;
#ifdef EMUPLUS_PORT_WEB
typedef PVOID PINIT_ONCE;
static BOOL videoReady;						// the first caller initializes the device
#define InitOnceExecuteOnce(once,init,param,context) (videoReady ? (void) 0 : (void) (videoReady = TRUE, init(NULL,NULL,NULL)))
#else
static INIT_ONCE initVideo = INIT_ONCE_STATIC_INIT;
#endif
static CRITICAL_SECTION videoLock;
static volatile LONG videoPosted, videoOrder, videoReset;
static HANDLE videoTrace, frameTrace;
static BOOL attached;						// the HP-IL interface with the video device exists
static BOOL calculatorShown;				// the screen last showed the display line of the calculator
static volatile LONG internalScreen = 1;	// View, Show Internal Screen: the last row of the screen is the display line of the calculator
static int gridCols = 80, gridRows = 25;	// the screen of the window, as Emu71/DOS has the screen of the PC

static HANDLE OpenTrace(LPCTSTR env)
{
	TCHAR name[MAX_PATH];
	DWORD length = GetEnvironmentVariable(env,name,ARRAYSIZEOF(name));
	if (!length || length >= ARRAYSIZEOF(name)) return INVALID_HANDLE_VALUE;
	return CreateFile(name,GENERIC_WRITE,FILE_SHARE_READ,NULL,CREATE_ALWAYS,0,NULL);
}

static BOOL CALLBACK InitVideo(PINIT_ONCE once, PVOID param, PVOID *context)
{
	UNREFERENCED_PARAMETER(once);
	UNREFERENCED_PARAMETER(param);
	UNREFERENCED_PARAMETER(context);
	InitializeCriticalSection(&videoLock);
	video = IlVideoCreate(80,25);
	videoTrace = OpenTrace(_T("EMU71_VIDEO_TRACE"));
	frameTrace = OpenTrace(_T("EMU71_HPIL_TRACE"));
	return TRUE;
}

void HpilVideoInit(void)
{
	attached = TRUE;
	InitOnceExecuteOnce(&initVideo,InitVideo,NULL,NULL);
	InterlockedExchange(&videoReset,1);
}

void HpilVideoDetach(void)
{
	InitOnceExecuteOnce(&initVideo,InitVideo,NULL,NULL);
	attached = FALSE;
	calculatorShown = FALSE;
	HpilVideoOrder(HPIL_VIDEO_OFF);
	HpilVideoLock();
	if (video) TerminalHardReset(IlVideoScreen(video));
	HpilVideoUnlock();
}

#ifdef EMUPLUS_PORT_WEB
BOOL HpilVideoPending(void) { return InterlockedCompareExchange(&videoPosted,0,0) != 0; }
#endif
void HpilVideoLock(void) { EnterCriticalSection(&videoLock); }
void HpilVideoUnlock(void) { LeaveCriticalSection(&videoLock); }
const Terminal *HpilVideoScreen(void) { return IlVideoScreen(video); }

void HpilVideoOrder(int order)
{
	InterlockedExchange(&videoOrder,order);
}

int HpilVideoGetOrder(void)
{
	return (int) InterlockedCompareExchange(&videoOrder,0,0);
}

// The rows of the loop display: the screen without the row for the internal
// screen of the calculator, which Emu71/DOS reserves under its display area too
static int Reserved(void)
{
	return InterlockedCompareExchange(&internalScreen,0,0) && gridRows > 1 ? 1 : 0;
}

// cols x rows is the screen of the window
BOOL HpilVideoSize(int cols, int rows)
{
	InitOnceExecuteOnce(&initVideo,InitVideo,NULL,NULL);
	gridCols = cols;
	gridRows = rows;
	HpilVideoLock();
	if (video) IlVideoResize(video,cols,rows - Reserved());
	HpilVideoUnlock();
	return video != NULL;
}

BOOL HpilVideoInternalScreen(void)
{
	return InterlockedCompareExchange(&internalScreen,0,0) != 0;
}

// The setting changed: the loop display gives its last row up or takes it
// back, with the text that it has in the rows that stay. The window shows the
// result when it takes the next message (HpilVideoMessage)
void HpilVideoShowInternalScreen(BOOL on)
{
	InitOnceExecuteOnce(&initVideo,InitVideo,NULL,NULL);
	InterlockedExchange(&internalScreen,on != FALSE);
	HpilVideoLock();
	if (video) IlVideoResize(video,gridCols,gridRows - Reserved());
	HpilVideoUnlock();
}

static void VideoChanged(void)
{
#ifdef EMUPLUS_PORT_WEB
	InterlockedCompareExchange(&videoPosted,1,0);	// the page asks HpilVideoPending() every frame and calls HpilVideoMessage()
#else
	if (InterlockedCompareExchange(&videoPosted,1,0) == 0)
		if (!PostMessage(hWnd,WM_SCALE_VIDEO,0,0)) InterlockedExchange(&videoPosted,0);
#endif
}

// The screen in a saved calculator (FILES.C): its size (0 without the video
// device on the loop), the bytes, and taking them back when the calculator is
// opened. The screen keeps the size of the window: a saved screen of another
// size is cut or widened as when the window changes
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

	InitOnceExecuteOnce(&initVideo,InitVideo,NULL,NULL);
	if (!video) return FALSE;
	HpilVideoLock();
	ok = TerminalLoadState(IlVideoScreen(video),pbyData,dwSize);
	if (ok) IlVideoResize(video,gridCols,gridRows - Reserved());
	HpilVideoUnlock();
	if (ok) VideoChanged();
	return ok;
}

// The display line of the calculator, 96 characters in two nibbles each
#define DSPBUF		0x2F480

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

// The internal screen of the calculator under the loop display: the row is the
// display line of the calculator, as many characters of it as the screen is
// wide, in the colour of its own (the renderer takes it from lcdRows). Emu71/DOS
// has its LCD line there at all times, in white on the green of the display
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
	for (i = 0; i < cols; ++i)
	{
		BYTE ch = i < 96 ? (BYTE) (pbyLine[2 * i] | (pbyLine[2 * i + 1] << 4)) : 0x20;

		// bit 7 is inverse, as it is on the LCD: with the Roman-8 character set of the
		// loop display the cells have no inverse and the character is plain
		line[i] = (ch & 0x7F) > 31 && (ch & 0x7F) < 127 ? (BYTE) (t->roman8 ? ch & 0x7F : ch) : 0x20;
	}
	t->rows = rows + 1;
	if (t->bufferRows < t->rows) t->bufferRows = t->rows;
	t->lcdRows = 1;
}

// The screen of the window: the loop display, and with the internal screen on
// its row under it
void HpilVideoSnapshot(Terminal *snapshot)
{
	HpilVideoLock();
	*snapshot = *IlVideoScreen(video);
	HpilVideoUnlock();
	snapshot->lcdRows = 0;
	if (HpilVideoInternalScreen()) InternalLine(snapshot);
}

void HpilVideoMessage(void)
{
	Terminal snapshot;

	InterlockedExchange(&videoPosted,0);
	// without the Large Screen the message only follows the display of the calculator
	if (attached && ScaleLcdShown()) { HpilDisplayState(); return; }
	HpilVideoSnapshot(&snapshot);
	if (attached) HpilDisplayState();
	// the internal screen has its own row; the inverse line is for the calculator
	// that displays there when the screen has no such row
	calculatorShown = attached && HpilDisplayOnCalculator() && !snapshot.lcdRows;
	if (calculatorShown) CalculatorLine(&snapshot);
	ScaleVideoScreen(&snapshot);
	ScaleVideoMessage();
}

// The display of the calculator changed: without the Large Screen the display
// device of the ROM is followed; with it, the line of the calculator is shown
// from the moment the ROM gave the loop display up until the calculator
// displays on the loop again
void HpilVideoLcdChanged(void)
{
	if ((attached && (ScaleLcdShown() || HpilDisplayOnCalculator())) || calculatorShown ||
		(HpilVideoInternalScreen() && !ScaleLcdShown())) VideoChanged();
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

static void Trace(HANDLE handle, const char *line)
{
	DWORD written;
	WriteFile(handle,line,(DWORD) strlen(line),&written,NULL);
}

WORD HpilVideoFrame(WORD frame)
{
	WORD result;
	unsigned serial;
	BOOL changed;
	int listened;
	char line[16];
	Terminal *screen;

	if (!video) return frame;
	HpilVideoLock();
	if (InterlockedExchange(&videoReset,0)) IlVideoResetAddress(video);
	screen = IlVideoScreen(video);
	serial = screen->serial;
	result = IlVideoFrame(video,frame,&listened);
	changed = serial != screen->serial;
	HpilVideoUnlock();

	if (listened && videoTrace != INVALID_HANDLE_VALUE)
	{
		unsigned data = frame & 255;
		if (data < 32 || data > 126) sprintf(line,"[%u]\n",data);
		else sprintf(line,"%c\n",data);
		Trace(videoTrace,line);
	}
	if (frameTrace != INVALID_HANDLE_VALUE)
	{
		sprintf(line,"%03X > %03X\n",frame,result);
		Trace(frameTrace,line);
	}
	if (changed) VideoChanged();
	return result;
}
