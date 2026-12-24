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

// The Large Screen on Android: the screen of the HP-IL video
// device in the glass of a face whose KML script has a Terminal command. It
// is the part of SCALEWIN.C of the Windows program that draws the glass, keeps
// the choices of the Large Screen menu, takes the key hints and the keyboard of
// a PC (the "Emu71/DOS keyboard"); the rest of the face is drawn as every
// Adaptive face of the app is (facewin-plus.c builds its picture).

#include <jni.h>
#include <stdatomic.h>
#include <time.h>
#include <android/bitmap.h>

#include "pch.h"
#include "Emu71.h"
#include "kml.h"
#include "scalewin.h"
#include "FACEWIN.H"
#include "FACE.H"
#include "face/face_raster.h"
#include "android-hpil.h"

extern CRITICAL_SECTION csGDILock;
extern jobject mainActivity;
extern char szAppFilesDir[];
extern void mainViewUpdateCallback(void);
extern void draw(void);							// android-emu.c: OnPaint()

// The view paints the glass natively, not through its bitmap alone: a change marks the glass dirty and the
// view's onDraw() has it painted (paintIfDirty)
static atomic_int glassDirty;

// Repaint counters (LargeScreen.counters()): the Large Screen's native paints, the
// repaints GdiFlush() asks for, by thread, and who marked the glass dirty
#include <unistd.h>
static atomic_long nPaints, nFullPaints, nGdiUi, nGdiOther, nPaintMicros, nFullPaintMicros;
#define NSOURCES 16
static const char *_Atomic sourceName[NSOURCES];
static atomic_long sourceCount[NSOURCES];

int AndroidGdiFlushSeen(void)
{
	if (gettid() == getpid()) atomic_fetch_add(&nGdiUi,1); else atomic_fetch_add(&nGdiOther,1);
	return 0;
}

// 1 when the next paint must cover the whole window: the glass was made, or a
// change other than the screen of the device or the cursor's blink is pending.
// Those two change the glass alone, and the view then paints the glass alone.
static atomic_int fullPaint = 1;
static ScaleRect glassRect;					// the glass, in the coordinates of the background (below)
extern void AndroidPaintLimit(const RECT *limit);	// android-emu.c

static BOOL GlassOnlyChange(const char *who)
{
	return !strcmp(who,"VideoChanged") || !strcmp(who,"Java_org_emulator_calculator_LargeScreen_tick");
}

// OnPaint(): did a paint limited to r keep the glass inside it?
BOOL AndroidTerminalGlassIn(const RECT *r)
{
	return !atomic_load(&fullPaint) && glassRect.w > 0 && glassRect.h > 0 &&
		glassRect.x - (INT) nBackgroundX >= r->left && glassRect.y - (INT) nBackgroundY >= r->top &&
		glassRect.x - (INT) nBackgroundX + glassRect.w <= r->right &&
		glassRect.y - (INT) nBackgroundY + glassRect.h <= r->bottom;
}

void AndroidGlassInvalidateAt(const char *who)
{
	if (!GlassOnlyChange(who)) atomic_store(&fullPaint,1);
	for (int i = 0; i < NSOURCES; ++i)
	{
		const char *none = NULL;
		if (atomic_load(&sourceName[i]) == who ||
			atomic_compare_exchange_strong(&sourceName[i],&none,who) || none == who)
		{
			atomic_fetch_add(&sourceCount[i],1);
			break;
		}
	}
	atomic_store(&glassDirty,1);
	mainViewUpdateCallback();
}
extern void mainViewResizeCallback(int x, int y);
extern BOOL AndroidReloadKmlBegin(UINT *oldState);
extern void AndroidReloadKmlEnd(BOOL ok, UINT oldState);
// The face is made on a worker thread (command()) and installed on the UI thread (finishReload()):
// in between the view must not touch the native state
static atomic_int reloadBusy;
static BOOL reloadOk;
static UINT reloadState;
BOOL AndroidReloadBusy(void) { return atomic_load(&reloadBusy) ? TRUE : FALSE; }
extern void draw(void);
extern void GetScaledLcd(ScaleLcd *lcd);

// The values the Large Screen menu keeps, as the Windows program saves them
// in its settings (section "Large Screen"): the Java side makes them last
static const struct
{
	int cols, rows;
} terminalSizes[] = { {40,25}, {80,25}, {80,43}, {80,50}, {80,60} };

static const struct
{
	int font;
	const char *asset;
} terminalFonts[] = {
	{TERMINAL_SPLEEN,NULL}, {TERMINAL_TERMINUS,NULL},
	{TERMINAL_INCONSOLATA,"Inconsolata-Regular.ttf"},
	{TERMINAL_JETBRAINS_MONO,"JetBrainsMono-Terminal.ttf"},
	{TERMINAL_CASCADIA_CODE,"Emu71TerminalCode-Regular.ttf"},
	{TERMINAL_CUSTOM,NULL}
};

static int setSize = -1, setFont = TERMINAL_SPLEEN, setKeyboard = TERMINAL_FULL, setOrder = HPIL_VIDEO_FIRST;
static BOOL setDos = FALSE, setHints = FALSE, setInternal = TRUE;	// View, Show Internal Screen: on by default
static char setFontFile[MAX_PATH];

static ScaleFrame sFrame;							// the frame of the view: face, style and screen
static ScaleSurface sOut;							// the picture the frame is laid out for, and the glass is painted in
static Terminal sVideo;								// the screen of the video device as the view last took it
static BOOL terminalShown;							// the face on the screen is the Large Screen
static int terminalKeyboard, terminalOrder, terminalCols, terminalRows;
static BOOL terminalDos, terminalHints;
static BYTE *terminalFontData;
static volatile BOOL blinkOff;
static HDC hGlassDC;
static HBITMAP hGlassBitmap;
static ScaleRect glassRect;
static UINT terminalHeld[512];						// the button each key of the keyboard holds
static UINT terminalHintButton;

//################
//#
//#    What the other parts of the app ask
//#
//################

BOOL ScaleLcdShown(void)
{
	return !terminalShown;
}

DWORD AndroidAnnunciatorInk(UINT i, DWORD ink)
{
	(void) i;
	return terminalShown ? 0xf6dfbc : ink;		// the ink of the Large Screen (FACE.C)
}

VOID ScaleVideoScreen(const Terminal *t)
{
	EnterCriticalSection(&csGDILock);
	sVideo = *t;
	LeaveCriticalSection(&csGDILock);
}

// any thread: the screen of the device changed; the view takes it when it paints
VOID ScaleVideoChanged(void)
{
}

//################
//#
//#    The font of the screen
//#
//################

static BOOL LoadTerminalFont(int font, const char *path)
{
	BYTE *data = NULL;
	DWORD length = 0;

	for (UINT i = 0; i < ARRAYSIZEOF(terminalFonts); ++i)
		if (terminalFonts[i].font == font && terminalFonts[i].asset) path = terminalFonts[i].asset;
	if (font != TERMINAL_SPLEEN && font != TERMINAL_TERMINUS)
	{
		HANDLE file;
		DWORD read = 0;
		BOOL ok = FALSE;

		if (!path || !path[0]) return FALSE;
		SetCurrentDirectory(szEmuDirectory);
		file = CreateFile(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
		SetCurrentDirectory(szCurrentDirectory);
		if (file == INVALID_HANDLE_VALUE) return FALSE;
		length = GetFileSize(file,NULL);
		if (length > 0 && length <= 32 * 1024 * 1024)
		{
			data = malloc(length);
			if (data && ReadFile(file,data,length,&read,NULL) && read == length)
			{
				np_raster_font candidate = {data,length};
				ok = np_raster_mono_atlas(&candidate,NULL,0,0,0,NULL);
			}
		}
		CloseHandle(file);
		if (!ok)
		{
			free(data);
			return FALSE;
		}
	}
	EnterCriticalSection(&csGDILock);
	if (sFrame.face && sFrame.face->termInk)
	{
		free(sFrame.face->termInk);
		sFrame.face->termInk = NULL;
	}
	free(terminalFontData);
	terminalFontData = data;
	sFrame.termStyle.fontData = data;
	sFrame.termStyle.fontSize = length;
	sFrame.termStyle.font = font;
	LeaveCriticalSection(&csGDILock);
	return TRUE;
}

//################
//#
//#    Start, layout, stop
//#
//################

// InitKML() of a script with a Terminal command: the frame of the face for
// the grid, the keyboard and the hints the user chose
BOOL AndroidTerminalStart(void)
{
	INT cols, rows;

	if (!FaceTerminalSize(&cols,&rows)) return FALSE;
	terminalKeyboard = setKeyboard;
	terminalOrder = setOrder;
	terminalDos = setDos;
	if (setSize >= 0 && setSize < (int) ARRAYSIZEOF(terminalSizes))
	{
		cols = terminalSizes[setSize].cols;
		rows = terminalSizes[setSize].rows;
	}
	if (!FaceTerminalKeyboardAvailable(terminalKeyboard)) terminalKeyboard = TERMINAL_FULL;
	if (terminalOrder < HPIL_VIDEO_OFF || terminalOrder > HPIL_VIDEO_LAST) terminalOrder = HPIL_VIDEO_FIRST;
	sFrame.termStyle = *FaceTerminalStyle();
	terminalHints = setHints;
	sFrame.termStyle.hints = sFrame.termStyle.hintHeight && terminalDos && terminalHints;
	sFrame.face = NULL;
	if (!FaceTerminalFrame(&sFrame.face,cols,rows,terminalKeyboard,sFrame.termStyle.hints)) return FALSE;
	if (setFont >= TERMINAL_SPLEEN && setFont < TERMINAL_FONT_COUNT) LoadTerminalFont(setFont,setFontFile);
	HpilVideoShowInternalScreen(setInternal);
	if (!HpilVideoSize(cols,rows)) return FALSE;
	terminalCols = cols;
	terminalRows = rows;
	HpilVideoSnapshot(&sVideo);
	sFrame.term = &sVideo;
	HpilVideoOrder(terminalOrder);
	GetScaledLcd(&sFrame.lcd);
	return TRUE;
}

// The frame laid out for a picture of w x h pixels (the face as the view shows it)
BOOL AndroidTerminalLayout(struct FaceFrame *ff, int w, int h)
{
	ScaleButton btn[256];
	ScaleAnnunciator ann[ARRAYSIZEOF(pAnnunciator)];

	if (ff != sFrame.face || !sFrame.term) return FALSE;
	ZeroMemory(btn,sizeof(btn));
	ZeroMemory(ann,sizeof(ann));
	free(sOut.pix);
	sOut.pix = NULL;
	sOut.w = w;
	sOut.h = h;
	sOut.pitch = w;
	sFrame.out = &sOut;
	GetScaledLcd(&sFrame.lcd);
	FaceFrameLayout(&sFrame,1);
	if (ff->pix == NULL || ff->w != w) return FALSE;
	FaceImportButtons(btn,ff->nBtn < 256 ? ff->nBtn : 256,&sFrame);
	FaceImportAnnunciators(ann,ARRAYSIZEOF(ann),&sFrame);
	return TRUE;
}

static void FreeGlass(void)
{
	if (hGlassDC) DeleteDC(hGlassDC);
	if (hGlassBitmap) DeleteObject(hGlassBitmap);
	hGlassDC = NULL;
	hGlassBitmap = NULL;
	free(sOut.pix);
	sOut.pix = NULL;
}

// The buffers of the glass. The device context of the window may not exist yet when the skin is
// installed on the first start of the document: the view tries again when it paints.
static void CreateGlass(void)
{
	FaceFrame *ff = sFrame.face;
	BITMAPINFO bmi;
	VOID *bits = NULL;

	FreeGlass();
	terminalShown = FALSE;
	atomic_store(&fullPaint,1);				// a new glass: the whole window is painted
	if (!ff || sOut.w <= 0 || sOut.h <= 0 || !hWindowDC) return;
	sOut.pix = (ScalePixel *) calloc((size_t) sOut.w * sOut.h,sizeof(ScalePixel));
	glassRect.x = ff->layout.display.x;
	glassRect.y = ff->layout.display.y - ff->topPixels;
	glassRect.w = ff->layout.display.w;
	glassRect.h = ff->layout.display.h;
	if (!sOut.pix || glassRect.w <= 0 || glassRect.h <= 0) return;
	ZeroMemory(&bmi,sizeof(bmi));
	bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth = glassRect.w;
	bmi.bmiHeader.biHeight = glassRect.h;
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 32;
	bmi.bmiHeader.biCompression = BI_RGB;
	hGlassBitmap = CreateDIBSection(hWindowDC,&bmi,DIB_RGB_COLORS,&bits,NULL,0);
	hGlassDC = CreateCompatibleDC(hWindowDC);
	if (!hGlassBitmap || !hGlassDC || !bits)
	{
		FreeGlass();
		return;
	}
	SelectObject(hGlassDC,hGlassBitmap);
	terminalShown = TRUE;
}

// The picture of the skin is installed: the buffers of the glass
void AndroidTerminalSkinChanged(void)
{
	CreateGlass();
}

// ScaleKmlStop(): the script goes away, with its face
void AndroidTerminalStop(void)
{
	terminalShown = FALSE;
	AndroidTerminalReleaseKeys();
	HpilVideoOrder(HPIL_VIDEO_OFF);
	EnterCriticalSection(&csGDILock);
	FreeGlass();
	sFrame.face = NULL;						// FaceFree() let the frame go
	sFrame.term = NULL;
	sFrame.out = NULL;
	free(terminalFontData);
	terminalFontData = NULL;
	sFrame.termStyle.fontData = NULL;
	LeaveCriticalSection(&csGDILock);
}

//################
//#
//#    The glass
//#
//################

// The screen of the video device over the glass, in the picture the view shows
BOOL AndroidTerminalPaint(HDC target, INT dx, INT dy)
{
	ScaleFrame paint;
	ScalePixel *dst;
	const ScalePixel *src;
	INT y, x;
	BITMAP info;
	LPBYTE bits;

	if (!terminalShown && sFrame.face && sOut.w > 0 && hWindowDC) CreateGlass();
	if (!terminalShown || !sFrame.face || !sOut.pix || !hGlassBitmap) return FALSE;
	HpilVideoMessage();						// take the screen of the device
	paint = sFrame;
	paint.nBtn = paint.nAnn = 0;			// the keys and the annunciators come from the picture
	paint.term = &sVideo;
	paint.termStyle.blinkOff = blinkOff;
	paint.out = &sOut;
	FaceFramePaint(&paint,&glassRect);
	if (!GetObject(hGlassBitmap,sizeof(info),&info) || !info.bmBits) return TRUE;
	bits = (LPBYTE) info.bmBits;
	for (y = 0; y < glassRect.h; ++y)
	{
		src = sOut.pix + (size_t) (glassRect.y + y) * sOut.pitch + glassRect.x;
		dst = (ScalePixel *) (bits + (size_t) (glassRect.h - 1 - y) * glassRect.w * sizeof(ScalePixel));
		for (x = 0; x < glassRect.w; ++x)
		{
			ScalePixel s = src[x];			// 0x00RRGGBB; the layer copies a 32 bit DIB as RGBA bytes
			dst[x] = 0xFF000000u | ((s & 255) << 16) | (s & 0xFF00) | ((s >> 16) & 255);
		}
	}
	BitBlt(target,glassRect.x - dx,glassRect.y - dy,glassRect.w,glassRect.h,hGlassDC,0,0,SRCCOPY);
	return TRUE;
}

//################
//#
//#    The key hints
//#
//################

int ScaleTerminalHintAt(int x, int y)
{
	int hit = 0;

	EnterCriticalSection(&csGDILock);
	if (terminalShown && sFrame.face && sFrame.termStyle.hints)
	{
		for (int hint = 1; hint <= 12; ++hint)
		{
			ScaleRect r = FaceHintBounds(sFrame.face,hint);

			if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h)
			{
				hit = hint;
				break;
			}
		}
	}
	LeaveCriticalSection(&csGDILock);
	return hit;
}

void ScaleTerminalHintPress(int hint)
{
	EnterCriticalSection(&csGDILock);
	if (terminalShown && sFrame.face) sFrame.face->hintPressed = hint;
	LeaveCriticalSection(&csGDILock);
	AndroidGlassInvalidate();
}

//################
//#
//#    The keyboard of the PC: the Emu71/DOS keyboard
//#
//################

// The button of the HP-71B that a key code of the DOS keyboard presses, and the f or g key to tap before it (0: none)
static UINT KeyButton(int key, UINT *prefix)
{
	int base;

	*prefix = 0;
	if (!key) return 0;
	if (key == TERMINAL_DOS_F || key == TERMINAL_DOS_G) key = key == TERMINAL_DOS_F ? 44 : 45;
	base = (key - 1) % 56;
	if (key > 112) *prefix = 403;
	else if (key > 56) *prefix = 402;
	return (base / 14 + 1) * 100 + base % 14 + 1;
}

void AndroidTerminalReleaseKeys(void)
{
	for (UINT i = 0; i < ARRAYSIZEOF(terminalHeld); ++i)
	{
		if (terminalHeld[i]) KmlTerminalKey(terminalHeld[i],FALSE);
		terminalHeld[i] = 0;
	}
	if (terminalHintButton)
	{
		KmlTerminalKey(terminalHintButton,FALSE);
		terminalHintButton = 0;
		ScaleTerminalHintPress(0);
	}
}

// The f or g key that a key hint needs before its own key, 0 for none
UINT AndroidTerminalHintPrefix(int hint)
{
	UINT prefix = 0;

	if (hint >= 1 && hint <= 12) KeyButton(TerminalDosKey(TERMINAL_KEY_F1 + hint - 1,FALSE,FALSE),&prefix);
	return prefix;
}

// The press of a key function of a hint (an unshifted F1 ... F12), after its prefix key
BOOL AndroidTerminalHintDown(int hint)
{
	UINT prefix;

	if (terminalHintButton || hint < 1 || hint > 12) return FALSE;
	terminalHintButton = KeyButton(TerminalDosKey(TERMINAL_KEY_F1 + hint - 1,FALSE,FALSE),&prefix);
	KmlTerminalKey(terminalHintButton,TRUE);
	ScaleTerminalHintPress(hint);
	return TRUE;
}

BOOL AndroidTerminalHintUp(void)
{
	UINT button = terminalHintButton;

	if (!button) return FALSE;
	terminalHintButton = 0;
	ScaleTerminalHintPress(0);
	KmlTerminalKey(button,FALSE);
	return TRUE;
}

BOOL AndroidTerminalHintHeld(void)
{
	return terminalHintButton != 0;
}

BOOL AndroidTerminalDosKeyboard(void)
{
	return terminalShown && terminalDos;
}

// key: the key of the PC in the codes of TERMINAL.H, or its ASCII character. What it does on the HP-71B, one
// change of a button after the other: its number to press it, the negative number to let it go. A button that
// is pressed last is held until the key comes up. The number of the steps, -1 when the key has none
static int KeySteps(int key, BOOL shift, BOOL ctrl, jint step[4])
{
	int code = TerminalDosKey(key,shift,ctrl), n = 0;
	UINT prefix, button;

	if (code == TERMINAL_DOS_EXIT) return 0;			// the calculator is not closed from its keyboard
	if (code == TERMINAL_DOS_RECOVER)
	{
		/* Real HP-71B ON-/ chord. The loaded ROM handles recovery. */
		step[0] = 114; step[1] = 401; step[2] = -401; step[3] = -114;
		return 4;
	}
	button = KeyButton(code,&prefix);
	if (!button) return -1;
	if (prefix) { step[n++] = (jint) prefix; step[n++] = -(jint) prefix; }
	step[n++] = (jint) button;
	return n;
}

//################
//#
//#    JNI: org.emulator.calculator.LargeScreen
//#
//################

#define JNI(ret,name) JNIEXPORT ret JNICALL Java_org_emulator_calculator_LargeScreen_##name

JNI(void,setFilesDir)(JNIEnv *env, jclass cls, jstring path)
{
	const char *utf = (*env)->GetStringUTFChars(env,path,NULL);

	snprintf(szAppFilesDir,PATH_MAX,"%s",utf);
	(*env)->ReleaseStringUTFChars(env,path,utf);
}

// size (a menu index, -1 for the grid of the script), font, keyboard, display order, DOS keyboard, hints
JNI(void,setSettings)(JNIEnv *env, jclass cls, jint size, jint font, jint keyboard, jint order, jboolean dos,
                      jboolean hints, jboolean internal, jstring fontFile)
{
	const char *utf = fontFile ? (*env)->GetStringUTFChars(env,fontFile,NULL) : NULL;

	setSize = size;
	setFont = font;
	setKeyboard = keyboard;
	setOrder = order;
	setDos = dos ? TRUE : FALSE;
	setHints = hints ? TRUE : FALSE;
	setInternal = internal ? TRUE : FALSE;
	snprintf(setFontFile,sizeof(setFontFile),"%s",utf ? utf : "");
	if (utf) (*env)->ReleaseStringUTFChars(env,fontFile,utf);
}

JNI(jintArray,getSettings)(JNIEnv *env, jclass cls)
{
	jint values[7] = { setSize,setFont,setKeyboard,setOrder,setDos,setHints,setInternal };
	jintArray result = (*env)->NewIntArray(env,7);

	(*env)->SetIntArrayRegion(env,result,0,7,values);
	return result;
}

JNI(jstring,getFontFile)(JNIEnv *env, jclass cls)
{
	return (*env)->NewStringUTF(env,setFontFile);
}

JNI(jboolean,isActive)(JNIEnv *env, jclass cls)
{
	return terminalShown ? JNI_TRUE : JNI_FALSE;
}

// the index of the screen size of the menu that is in use, -1 for none of them
JNI(jint,getSizeIndex)(JNIEnv *env, jclass cls)
{
	for (UINT i = 0; i < ARRAYSIZEOF(terminalSizes); ++i)
		if (terminalCols == terminalSizes[i].cols && terminalRows == terminalSizes[i].rows) return (jint) i;
	return -1;
}

JNI(jint,getKeyboard)(JNIEnv *env, jclass cls) { return terminalKeyboard; }
JNI(jint,getFont)(JNIEnv *env, jclass cls) { return sFrame.termStyle.font; }
// the position of the item of the menu: the order of the Windows menu is not the order of the values
JNI(jint,getOrderItem)(JNIEnv *env, jclass cls) { return terminalOrder ? terminalOrder - 1 : 2; }
JNI(jboolean,isDos)(JNIEnv *env, jclass cls) { return terminalDos ? JNI_TRUE : JNI_FALSE; }
JNI(jboolean,isHints)(JNIEnv *env, jclass cls) { return terminalHints ? JNI_TRUE : JNI_FALSE; }
JNI(jboolean,isInternal)(JNIEnv *env, jclass cls) { return setInternal ? JNI_TRUE : JNI_FALSE; }
JNI(jboolean,hintsAvailable)(JNIEnv *env, jclass cls)
{
	return terminalShown && terminalDos && sFrame.termStyle.hintHeight ? JNI_TRUE : JNI_FALSE;
}

JNI(jboolean,keyboardAvailable)(JNIEnv *env, jclass cls, jint keyboard)
{
	return FaceTerminalKeyboardAvailable(keyboard) ? JNI_TRUE : JNI_FALSE;
}

enum { COMMAND_SIZE, COMMAND_KEYBOARD, COMMAND_HINTS, COMMAND_DOS, COMMAND_ORDER, COMMAND_INTERNAL };

// A choice of the menu. 0: nothing changed, 1: the view shows it, 2: the face was made anew
JNI(jint,command)(JNIEnv *env, jclass cls, jint kind, jint value)
{
	int size = setSize, keyboard = terminalKeyboard;
	BOOL dos = terminalDos, showHints = terminalHints;
	int cols = terminalCols, rows = terminalRows;

	if (!terminalShown || AndroidReloadBusy()) return 0;
	switch (kind)
	{
	case COMMAND_SIZE:
		if (value < 0 || value >= (int) ARRAYSIZEOF(terminalSizes)) return 0;
		size = value;
		cols = terminalSizes[value].cols;
		rows = terminalSizes[value].rows;
		break;
	case COMMAND_KEYBOARD:
		if (value < TERMINAL_FULL || value > TERMINAL_COLLAPSED || !FaceTerminalKeyboardAvailable(value)) return 0;
		keyboard = value;
		break;
	case COMMAND_HINTS:
		if (!dos || !sFrame.termStyle.hintHeight) return 0;
		showHints = !showHints;
		break;
	case COMMAND_DOS:
		AndroidTerminalReleaseKeys();
		dos = !dos;
		break;
	case COMMAND_INTERNAL:
		// the loop display gives its last row up or takes it back, as the screen of the PC has it in
		// Emu71/DOS; the view shows the screen at once
		setInternal = !setInternal;
		HpilVideoShowInternalScreen(setInternal);
		AndroidGlassInvalidate();
		return 1;
	case COMMAND_ORDER:
		terminalOrder = (value + 1) % 3;
		setOrder = terminalOrder;
		HpilVideoOrder(terminalOrder);
		return 1;
	default:
		return 0;
	}
	{
		BOOL hints = dos && showHints && sFrame.termStyle.hintHeight;
		BOOL hintsChanged = hints != (sFrame.termStyle.hints != 0);
		BOOL frameChanged = cols != terminalCols || rows != terminalRows || keyboard != terminalKeyboard || hintsChanged;

		setSize = size;
		setKeyboard = keyboard;
		setDos = dos;
		setHints = showHints;
		terminalDos = dos;
		terminalHints = showHints;
		if (!frameChanged) return 1;
	}
	// the face is made anew for the choice, with the calculator as it is
	atomic_store(&reloadBusy,1);
	reloadOk = AndroidReloadKmlBegin(&reloadState);
	return 3;							// the UI thread calls finishReload()
}

// The UI thread, after command() returned 3: the view takes the picture
// Copy Screen on a Large Screen: the glass as the view shows it, into an ARGB_8888 bitmap of
// glassWidth() x glassHeight(). The LCD bitmap is not drawn while the glass replaces it.
JNI(jint,glassWidth)(JNIEnv *env, jclass cls) { return terminalShown ? glassRect.w : 0; }
JNI(jint,glassHeight)(JNIEnv *env, jclass cls) { return terminalShown ? glassRect.h : 0; }
JNI(jboolean,copyGlass)(JNIEnv *env, jclass cls, jobject bitmap)
{
	AndroidBitmapInfo info;
	void *pixels;
	INT x, y;
	jboolean ok = JNI_FALSE;

	if (AndroidBitmap_getInfo(env,bitmap,&info) < 0 || info.format != ANDROID_BITMAP_FORMAT_RGBA_8888) return JNI_FALSE;
	if (AndroidBitmap_lockPixels(env,bitmap,&pixels) < 0) return JNI_FALSE;
	EnterCriticalSection(&csGDILock);
	if (terminalShown && sOut.pix && (INT) info.width == glassRect.w && (INT) info.height == glassRect.h
		&& glassRect.x >= 0 && glassRect.y >= 0 && glassRect.x + glassRect.w <= sOut.w && glassRect.y + glassRect.h <= sOut.h)
	{
		for (y = 0; y < glassRect.h; ++y)
		{
			const ScalePixel *src = sOut.pix + (size_t) (glassRect.y + y) * sOut.pitch + glassRect.x;
			uint32_t *dst = (uint32_t *) ((BYTE *) pixels + (size_t) y * info.stride);
			for (x = 0; x < glassRect.w; ++x)	// 0x00RRGGBB to the bytes R, G, B, A
				dst[x] = 0xFF000000u | ((src[x] & 255) << 16) | (src[x] & 0xFF00) | ((src[x] >> 16) & 255);
		}
		ok = JNI_TRUE;
	}
	LeaveCriticalSection(&csGDILock);
	AndroidBitmap_unlockPixels(env,bitmap);
	return ok;
}

// Copy Screen Text: the rows of the Large Screen up to their last character that is not blank, a
// line each (CR LF), bit 7 dropped, a character that is not printable ASCII a space: as
// ScaleTerminalText() of SCALEWIN.C, which EMU71.C calls. The length; 0 without a Large Screen or
// when the text does not fit
UINT ScaleTerminalText(LPSTR szText, UINT nSize)
{
	const Terminal *t = &sVideo;
	UINT at = 0;
	int x, y;

	if (nSize == 0) return 0;
	szText[0] = 0;
	EnterCriticalSection(&csGDILock);
	if (terminalShown && t->cols >= 1 && t->cols <= TERMINAL_MAX_COLS && t->rows >= 1 && t->rows <= TERMINAL_MAX_ROWS)
	{
		for (y = 0; y < t->rows; ++y)
		{
			const unsigned char *row;
			int last = -1;

			if (t->firstRow < 0 || (t->firstRow + y + 1) * t->cols > (int) sizeof(t->cells)) break;
			row = TerminalRow(t,y);
			for (x = 0; x < t->cols; ++x)
				if ((row[x] & 0x7F) > 32) last = x;
			if (at + (UINT) (last + 1) + 3 > nSize) { at = 0; break; }
			for (x = 0; x <= last; ++x)
			{
				int ch = row[x] & 0x7F;
				szText[at++] = ch >= 32 && ch < 127 ? (CHAR) ch : ' ';
			}
			szText[at++] = '\r';
			szText[at++] = '\n';
		}
	}
	LeaveCriticalSection(&csGDILock);
	szText[at] = 0;
	return at;
}

// Edit, Copy Screen of EMU71.C is not a command of the app: its Copy Screen copies the glass
// with copyGlass()
HBITMAP ScaleTerminalCopyBitmap(void)
{
	return NULL;
}

// Copy Screen Text of the app: ScaleTerminalText() with LF line ends, for the clipboard of Android;
// null without a Large Screen
JNI(jstring,screenText)(JNIEnv *env, jclass cls)
{
	static CHAR text[(TERMINAL_MAX_COLS + 2) * TERMINAL_MAX_ROWS + 1];
	UINT i, n, len;

	if (!terminalShown) return NULL;
	len = ScaleTerminalText(text,sizeof(text));
	for (i = n = 0; i < len; ++i)
		if (text[i] != '\r') text[n++] = text[i];
	text[n] = 0;
	return (*env)->NewStringUTF(env,text);
}

JNI(jint,finishReload)(JNIEnv *env, jclass cls)
{
	if (!atomic_load(&reloadBusy)) return 0;
	AndroidReloadKmlEnd(reloadOk,reloadState);
	atomic_store(&reloadBusy,0);
	return reloadOk ? 2 : 0;
}

// The font of the menu; custom: the file the user chose, in the files of the app
JNI(jboolean,setFont)(JNIEnv *env, jclass cls, jint font, jstring file)
{
	const char *utf = file ? (*env)->GetStringUTFChars(env,file,NULL) : NULL;
	BOOL ok;

	if (!terminalShown || font < TERMINAL_SPLEEN || font >= TERMINAL_FONT_COUNT) ok = FALSE;
	else
	{
		ok = LoadTerminalFont(font,utf);
		if (ok)
		{
			setFont = font;
			if (font == TERMINAL_CUSTOM && utf) snprintf(setFontFile,sizeof(setFontFile),"%s",utf);
			AndroidGlassInvalidate();
		}
	}
	if (utf) (*env)->ReleaseStringUTFChars(env,file,utf);
	return ok ? JNI_TRUE : JNI_FALSE;
}

// every 500 ms: the display the ROM gave up, and the blink of the cursor
JNI(void,tick)(JNIEnv *env, jclass cls)
{
	if (!terminalShown || AndroidReloadBusy()) return;
	HpilVideoTimer();
	if (HpilVideoStale())
	{
		AndroidGlassInvalidate();
		return;
	}
	if (!sVideo.cursorOn) return;
	blinkOff = !blinkOff;
	AndroidGlassInvalidate();
}

// the UI thread, from onDraw(): paint the glass when something changed on it
JNI(void,paintIfDirty)(JNIEnv *env, jclass cls)
{
	if (terminalShown && !AndroidReloadBusy() && atomic_exchange(&glassDirty,0))
	{
		RECT glass;
		BOOL full = atomic_exchange(&fullPaint,0) || glassRect.w <= 0 || glassRect.h <= 0;

		if (!full)
		{
			glass.left = glassRect.x - (INT) nBackgroundX;
			glass.top = glassRect.y - (INT) nBackgroundY;
			glass.right = glass.left + glassRect.w;
			glass.bottom = glass.top + glassRect.h;
		}
		struct timespec t0, t1;
		clock_gettime(CLOCK_MONOTONIC,&t0);
		AndroidPaintLimit(full ? NULL : &glass);
		draw();
		AndroidPaintLimit(NULL);
		clock_gettime(CLOCK_MONOTONIC,&t1);
		atomic_fetch_add(full ? &nFullPaints : &nPaints,1);
		atomic_fetch_add(full ? &nFullPaintMicros : &nPaintMicros,
			(long) ((t1.tv_sec - t0.tv_sec) * 1000000L + (t1.tv_nsec - t0.tv_nsec) / 1000));
	}
}

JNI(jstring,counters)(JNIEnv *env, jclass cls)
{
	char text[1024];
	int n = snprintf(text,sizeof(text),"paints %ld (full %ld), native %ld ms (full %ld ms), GdiFlush ui %ld other %ld, dirty:",
		atomic_load(&nPaints) + atomic_load(&nFullPaints),atomic_load(&nFullPaints),
		(atomic_load(&nPaintMicros) + atomic_load(&nFullPaintMicros)) / 1000,atomic_load(&nFullPaintMicros) / 1000,
		atomic_load(&nGdiUi),atomic_load(&nGdiOther));
	for (int i = 0; i < NSOURCES && n < (int) sizeof(text) - 64; ++i)
	{
		const char *name = atomic_load(&sourceName[i]);
		if (name) n += snprintf(text + n,sizeof(text) - n," %s %ld",name,atomic_load(&sourceCount[i]));
	}
	return (*env)->NewStringUTF(env,text);
}

JNI(jboolean,dosKeyboard)(JNIEnv *env, jclass cls) { return AndroidTerminalDosKeyboard() ? JNI_TRUE : JNI_FALSE; }

JNI(jintArray,keySteps)(JNIEnv *env, jclass cls, jint key, jboolean shift, jboolean ctrl)
{
	jint step[4];
	jintArray steps;
	int n;

	if (nState != SM_RUN || nMacroState == MACRO_PLAY || (n = KeySteps(key,shift,ctrl,step)) < 0) return NULL;
	if ((steps = (*env)->NewIntArray(env,n)) != NULL) (*env)->SetIntArrayRegion(env,steps,0,n,step);
	return steps;
}

// One step of a key; slot: who holds the button, so that AndroidTerminalReleaseKeys() can let it go
JNI(void,button)(JNIEnv *env, jclass cls, jint slot, jint button, jboolean down)
{
	if (AndroidReloadBusy() || slot < 0 || slot >= (int) ARRAYSIZEOF(terminalHeld)) return;
	if (down && (nState != SM_RUN || nMacroState == MACRO_PLAY || terminalHeld[slot])) return;
	if (!down && terminalHeld[slot] != (UINT) button) return;	// it has been let go already
	terminalHeld[slot] = down ? (UINT) button : 0;
	KmlTerminalKey((UINT) button,down);
}

JNI(jint,hintPrefix)(JNIEnv *env, jclass cls, jint x, jint y)
{
	return (jint) AndroidTerminalHintPrefix(ScaleTerminalHintAt(x + nBackgroundX,y + nBackgroundY));
}

JNI(void,releaseKeys)(JNIEnv *env, jclass cls)
{
	AndroidTerminalReleaseKeys();
}

JNI(jint,hintAt)(JNIEnv *env, jclass cls, jint x, jint y)
{
	return ScaleTerminalHintAt(x + nBackgroundX,y + nBackgroundY);
}

JNI(jboolean,hintDown)(JNIEnv *env, jclass cls, jint hint)
{
	return AndroidTerminalHintDown(hint) ? JNI_TRUE : JNI_FALSE;
}

JNI(jboolean,hintUp)(JNIEnv *env, jclass cls)
{
	return AndroidTerminalHintUp() ? JNI_TRUE : JNI_FALSE;
}
