/* Connect the portable Windows face frame to the Android bitmap and touch surface. */
#include "core/pch.h"
#include "core/Emu42.h"
#include "core/scale.h"
#include "core/scalewin.h"
#include "core/face.h"
#include "core/kml.h"
#include <sys/stat.h>
#include <math.h>
#include "lcd-hold.h"

BOOL bAllowScaling, bLockOrientation, bLockProportions, bScaleScreenSmoothly;
BOOL bSnapToInteger, bAllowScreenPixelStretching, bAllowDigitSpacingStretching;
INT nFaceLeft, nFaceTop;

static ScaleFrame frame;
static ScaleSurface surface;
static ScaleButton buttons[256];
static ScaleAnnunciator annunciators[ARRAYSIZEOF(pAnnunciator)];
typedef struct {
    ScaleLcd lcd;
    BYTE dots[137 * 32], indicators[ARRAYSIZEOF(pAnnunciator)];
    WORD segments[ARRAYSIZEOF(pAnnunciator)];
} AndroidDisplay;

static AndroidDisplay display;
static struct { BOOL set, lit; DWORD color; } annState[ARRAYSIZEOF(pAnnunciator)];
static int viewWidth, viewHeight;
static BOOL dirty;
static BOOL cellGaps;   /* pixel borders on: the lines between the dots of a digit-cell LCD show the face */
static LcdHold lcdHold;
static DWORD lcdCycles;                    // Chipset.cycles at the last tick
static DWORD lcdArmCycles;                 // Chipset.cycles when the timer of a stopped display task was set
static int lcdRearms;
static BOOL lcdStopped;                    // the call that follows comes from the stopped display task
static BOOL lcdForce;                      // the hold ran out: take the display as it is

// The calculator stopped its display task and composes the display one last time. The 10B stops and
// starts the task around keys, so a blank display is not shown at once: ScaleLcdChanged() holds it, and
// the timer below shows it if the task has not started again.
VOID ScaleLcdHoldRelease(void) { lcdStopped = TRUE; }

static BOOL DisplayBlank(const AndroidDisplay *d) {
    // The dot matrix calculators (Sacajawea, Lewis) show dots; the Bert (10B) a composed image of segments.
    if (d->lcd.kind == SCALE_LCD_ART) {
        for (size_t i = 0; i < ARRAYSIZEOF(d->segments); ++i) if (d->segments[i]) return FALSE;
    } else {
        if (d->lcd.kind != SCALE_LCD_DOTS) return FALSE;
        for (size_t i = 0; i < sizeof(d->dots); ++i) if (d->dots[i]) return FALSE;
    }
    for (size_t i = 0; i < sizeof(d->indicators); ++i) if (d->indicators[i]) return FALSE;
    return TRUE;
}

BOOL ScaleIsActive(void) { return frame.face != NULL; }

BOOL ScaleKmlStart(LPCTSTR name, INT mul, INT div) {
    if (!FaceSkinActive()) return FALSE;
    frame.face = FaceSkinStart();
    if (!frame.face) return FALSE;
    frame.out = &surface;
    frame.ann = annunciators;
    frame.btn = buttons;
    dirty = TRUE;
    return TRUE;
}

VOID ScaleKmlStop(void) {
    FaceSkinStop();
    memset(&frame, 0, sizeof(frame));
    memset(&surface, 0, sizeof(surface));
    memset(annState, 0, sizeof(annState));
    memset(&display, 0, sizeof(display));
}

void AndroidFaceSize(int *width, int *height) {
    if (!ScaleIsActive() || viewWidth < 64 || viewHeight < 64) return;
    double fit = fmin((double)viewWidth / *width, (double)viewHeight / *height);
    /* A raster smaller than the device LCD grid cannot serve every model. */
    fit = fmax(fit, fmin(1.0, fmax(320.0 / *width, 320.0 / *height)));
    *width = max(64,(int)lround(*width * fit));
    *height = max(64,(int)lround(*height * fit));
}

static void Layout(void) {
    frame.map.rx = frame.map.ry = ScaleRatioMake(1, 1);
    frame.bgRect = (ScaleRect){0, 0, surface.w, surface.h};
    frame.nAnn = GetKmlAnnunciators(annunciators, ARRAYSIZEOF(annunciators));
    BOOL anyOpaque = FALSE;
    for (int i = 0; i < frame.nAnn; ++i)
        if (annunciators[i].mode != SCALE_MODE_TRANSPARENT) anyOpaque = TRUE;
    frame.segmentCell = (ScaleRect){0};
    for (int i = 0; i < frame.nAnn; ++i) {
        ScaleRect *pos = &annunciators[i].pos;
        if (frame.lcd.annInLcd) {
            pos->x += nLcdX;
            pos->y += nLcdY;
            if (anyOpaque && annunciators[i].mode == SCALE_MODE_TRANSPARENT)
                annunciators[i].mode = SCALE_MODE_OPAQUE;
        }
        annunciators[i].color = annState[i].color;
        annunciators[i].on = ScaleAnnunciatorOn(annunciators[i].mode, annState[i].set,
                                                annState[i].lit, annState[i].color);
        if (frame.lcd.kind == SCALE_LCD_ART && i < 9 && !ScaleIsEmpty(*pos))
            frame.segmentCell = ScaleIsEmpty(frame.segmentCell) ? *pos : ScaleUnion(frame.segmentCell, *pos);
    }
    FaceFrameLayout(&frame, 1);
    if (frame.lcd.cells > 1) {
        ScaleFrame digits = frame;
        digits.map.rx = ScaleRatioMake(surface.w,nBackgroundW);
        digits.map.ry = ScaleRatioMake(surface.h,nBackgroundH);
        ScaleLayoutFrame(&digits, 1);
        frame.layout = digits.layout;
        frame.lcdMap = digits.lcdMap;
    }
    FaceImportAnnunciators(annunciators,frame.nAnn,&frame);
    frame.nBtn = GetKmlButtons(buttons, ARRAYSIZEOF(buttons));
    for (int i = 0; i < frame.nBtn; ++i)
        buttons[i].onLcd = ScaleMostlyOnLcd(buttons[i].pos,frame.lcd.src);
    FaceImportButtons(buttons,frame.nBtn,&frame);
}

extern BOOL AndroidTransparentPixel(DWORD rgba);

/* One pixel of the Android bitmap (red in the low byte, premultiplied) from the painted 0x00RRGGBB one and the
   alpha the face renderer gave that place: 255 inside the case, less at its antialiased edge, 0 outside it. */
static ScalePixel rgba(ScalePixel rgb, unsigned alpha) {
    unsigned r = (rgb >> 16) & 255, g = (rgb >> 8) & 255, b = rgb & 255;
    if (alpha == 0) return 0;
    if (alpha < 255) {
        r = (r * alpha + 127) / 255;
        g = (g * alpha + 127) / 255;
        b = (b * alpha + 127) / 255;
    }
    return (alpha << 24) | (b << 16) | (g << 8) | r;
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_renderFace(JNIEnv *env,jclass type,jobject bitmap) {
    if (!ScaleIsActive() || !bitmap) return;
    AndroidBitmapInfo info;
    if (AndroidBitmap_getInfo(env,bitmap,&info) || !FaceFrameSizeValid(info.width,info.height)) return;
    EnterCriticalSection(&csGDILock);
    BOOL resize = surface.w != (int)info.width || surface.h != (int)info.height;
    if ((dirty || resize) && !AndroidBitmap_lockPixels(env,bitmap,(void **)&surface.pix)) {
        surface.w = info.width;
        surface.h = info.height;
        surface.pitch = info.stride/4;
        GetScaledLcd(&frame.lcd);
        if (resize) Layout();
        if (frame.lcd.kind == SCALE_LCD_DOTS) {
            frame.lcd.dots = display.dots;
            if (frame.lcd.cells > 1)
                for (int i = 0; i < frame.nAnn; ++i) {
                    annunciators[i].on = display.indicators[i];
                    annunciators[i].color = frame.lcd.on;
                }
        }
        if (frame.lcd.segmentDigits) frame.lcd.segmentDigits = display.segments;
        FaceFramePaint(&frame,&frame.bgRect);
        const ScaleLcd *lcd = &frame.lcd;
        const ScaleLcdLayout *l = &frame.layout;
        /* pixel borders: remember the face under the grid, put it back on the lines between the dots afterwards */
        ScalePixel *under = NULL;
        ScaleRect box = {0,0,0,0};
        if (cellGaps && lcd->cells > 1 && l->stepX >= 3*256 && l->stepY >= 3*256) {
            box.x = l->x/256;
            box.y = l->y/256;
            box.w = (l->x + (lcd->cells-1)*l->pitch + lcd->cellCols*l->stepX + 255)/256 - box.x + 1;
            box.h = (l->y + lcd->cellRows*l->stepY + 255)/256 - box.y + 1;
            box = ScaleIntersect(box, (ScaleRect){0,0,surface.w,surface.h});
            if (!ScaleIsEmpty(box) && (under = malloc((size_t)box.w*box.h*sizeof *under)))
                for (int y = 0; y < box.h; ++y)
                    memcpy(under + y*box.w, surface.pix + (box.y+y)*surface.pitch + box.x, box.w*sizeof *under);
        }
        for (int c = 0; lcd->cells > 1 && c < lcd->cells; ++c)
            ScaleDrawGrid(&surface,&frame.bgRect,l->x+c*l->pitch,l->y,l->stepX,l->stepY,
                          lcd->cellCols,lcd->cellRows,display.dots+c*lcd->cellCols,lcd->stride,lcd->maxLevel,
                          lcd->on,lcd->off,lcd->opaqueCells);
        if (under) {
            for (int c = 0; c < lcd->cells; ++c) {
                int cx = l->x + c*l->pitch;
                for (int k = 0; k <= lcd->cellCols; ++k) {      /* vertical lines */
                    int px = (cx + k*l->stepX)/256;
                    if (px >= box.x && px < box.x+box.w)
                        for (int y = 0; y < box.h; ++y)
                            surface.pix[(box.y+y)*surface.pitch + px] = under[y*box.w + px - box.x];
                }
                for (int k = 0; k <= lcd->cellRows; ++k) {      /* horizontal lines */
                    int py = (l->y + k*l->stepY)/256;
                    if (py >= box.y && py < box.y+box.h)
                        for (int x = (cx/256 > box.x ? cx/256 : box.x); x <= (cx + lcd->cellCols*l->stepX)/256 && x < box.x+box.w; ++x)
                            surface.pix[py*surface.pitch + x] = under[(py-box.y)*box.w + x - box.x];
                }
            }
            free(under);
        }
        const ScalePixel *base = FaceFrameBase(&frame);
        for (int y = 0; y < surface.h; ++y) {
            ScalePixel *row = surface.pix + y*surface.pitch;
            const ScalePixel *face = base ? base + (size_t)y*surface.w : NULL;
            for (int x = 0; x < surface.w; ++x) {
                ScalePixel pixel = rgba(row[x], face ? 255 - (face[x] >> 24) : 255);
                row[x] = AndroidTransparentPixel(pixel) ? 0 : pixel;
            }
        }
        AndroidBitmap_unlockPixels(env,bitmap);
        surface.pix = NULL;
        dirty = FALSE;
    }
    LeaveCriticalSection(&csGDILock);
}

/* Pixel borders on or off: on a digit-cell LCD the lines between the dots are cut out of the dots, so the face shows
   through, as on the dot-matrix screens. */
JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_setLcdGaps(JNIEnv *env,jclass type,jboolean on) {
    EnterCriticalSection(&csGDILock);
    if (cellGaps != (on != 0)) { cellGaps = on != 0; dirty = TRUE; }
    LeaveCriticalSection(&csGDILock);
}

JNIEXPORT void JNICALL Java_org_emulator_calculator_NativeLib_setViewport(JNIEnv *env,jclass type,jint w,jint h) {
    if (!FaceFrameSizeValid(w,h)) return;
    viewWidth = w;
    viewHeight = h;
    if (ScaleIsActive()) mainViewResizeCallback(nBackgroundW,nBackgroundH);
}

BOOL AndroidRotateFace(void) {
    if (!FaceSwitchOrientation(&frame.face)) return FALSE;
    surface.w = surface.h = 0;
    dirty = TRUE;
    return TRUE;
}

int AndroidLcdMetric(int index) {
    const ScaleRect *rect = &frame.layout.rect;
    int values[] = {rect->x, rect->y, rect->w, rect->h};
    return values[index];
}

VOID ScaleUpdateWindowStyle(void) {}
VOID ScaleResizeWindow(void) {}
VOID ScaleOnSize(int width, int height) {}
VOID ScaleLcdChanged(void);
static void LcdHoldExpired(UINT id, UINT msg, DWORD user, DWORD a, DWORD b) {
    // 100 ms of the clock: wait again until the calculator has had its time (lcd-hold.h)
    BOOL due, again = FALSE;
    EnterCriticalSection(&csGDILock);
    due = LcdHoldDue(&lcdHold, user);
    if (due) {
        DWORD ran = (DWORD) (Chipset.cycles & 0xFFFFFFFF) - lcdArmCycles;
        unsigned ranT2 = (ran > 0x10000000 || !dwCyclesRate) ? LCD_HOLD_T2 : ran / dwCyclesRate;
        again = LcdHoldRearm(ranT2, lcdRearms++);
        if (!again) lcdForce = TRUE;
    }
    LeaveCriticalSection(&csGDILock);
    if (again) timeSetEvent(LCD_HOLD_MS, 0, (LPTIMECALLBACK) &LcdHoldExpired, user, TIME_ONESHOT);
    else if (due) ScaleLcdChanged();
}
VOID ScaleLcdChanged(void) {
    // The LCD timer has finished composing this frame. The next tick clears
    // the dot mask before filling it, so the UI must paint a completed copy.
    AndroidDisplay next = {0};
    EnterCriticalSection(&csGDILock);
    GetScaledLcd(&next.lcd);
    if (next.lcd.kind == SCALE_LCD_DOTS) GetScaledDots(next.dots, next.indicators);
    if (next.lcd.segmentDigits)
        memcpy(next.segments, next.lcd.segmentDigits, sizeof(next.segments));
    BOOL changed = memcmp(&next, &display, sizeof(next)) != 0;
    // the calculator's own time since the last tick, in frames of its 16384 Hz timer (lcd-hold.h)
    DWORD cycles = (DWORD) (Chipset.cycles & 0xFFFFFFFF), cyclesRan = cycles - lcdCycles;
    lcdCycles = cycles;
    unsigned ranT2 = (cyclesRan > 0x10000000 || !dwCyclesRate) ? LCD_HOLD_T2_PER_TICK : cyclesRan / dwCyclesRate;
    BOOL stopped = lcdStopped, force = lcdForce;
    lcdStopped = lcdForce = FALSE;
    BOOL armTimer = FALSE;
    unsigned serial = 0;
    if (changed && !LcdHoldTake(&lcdHold, DisplayBlank(&next), DisplayBlank(&display), force, ranT2)) {
        changed = FALSE;
        armTimer = stopped;                // no tick follows when the display task stays stopped
        if (armTimer) {
            serial = LcdHoldArm(&lcdHold);
            lcdArmCycles = cycles;
            lcdRearms = 0;
        }
    } else if (!changed) LcdHoldDrop(&lcdHold);
    if (changed) {
        display = next;
        dirty = TRUE;
    }
    LeaveCriticalSection(&csGDILock);
    if (armTimer) timeSetEvent(LCD_HOLD_MS, 0, (LPTIMECALLBACK) &LcdHoldExpired, serial, TIME_ONESHOT);
    if (changed) mainViewUpdateCallback();
}
VOID ScaleDrawButton(UINT id, BOOL down) {
    if (id >= ARRAYSIZEOF(buttons)) return;
    EnterCriticalSection(&csGDILock);
    buttons[id].pressed = down;
    dirty = TRUE;
    LeaveCriticalSection(&csGDILock);
    mainViewUpdateCallback();
}
VOID ScaleDrawAnnunciator(UINT id, BOOL set, BOOL lit, DWORD color) {
    if (id >= ARRAYSIZEOF(annunciators)) return;
    EnterCriticalSection(&csGDILock);
    annState[id].set = set;
    annState[id].lit = lit;
    annState[id].color = color;
    annunciators[id].on = ScaleAnnunciatorOn(annunciators[id].mode,set,lit,color);
    annunciators[id].color = color;
    dirty = TRUE;
    LeaveCriticalSection(&csGDILock);
    mainViewUpdateCallback();
}
unsigned AndroidTouchKeys(ScaleButton *out, unsigned capacity) {
    if (!ScaleIsActive()) return GetKmlButtons(out,capacity);
    unsigned count = min(capacity,(unsigned)frame.nBtn);
    memcpy(out,buttons,count * sizeof(*out));
    return count;
}

BOOL ScaleHitKmlButton(UINT id, UINT x, UINT y) {
    return id < frame.nBtn && ScaleHitButton(&frame,id,x,y);
}
HCURSOR ScaleZoneCursor(INT x, INT y, HCURSOR cursor) { return cursor; }
VOID AdjustScaleWindowRect(LPRECT rect, DWORD style, BOOL menu) {}
VOID ScaleSkinSettingsKey(LPCTSTR filename, LPTSTR key) { *key = 0; }

BOOL IntersectRect(LPRECT dst, const RECT *a, const RECT *b) {
    int left = max(a->left, b->left), right = min(a->right, b->right);
    int top = max(a->top, b->top), bottom = min(a->bottom, b->bottom);
    if (right <= left || bottom <= top) return FALSE;
    SetRect(dst, left, top, right, bottom);
    return TRUE;
}

char adaptiveRoot[MAX_PATH], photoRoot[MAX_PATH];

DWORD GetModuleFileName(HINSTANCE module, LPTSTR buf, DWORD size) {
    return snprintf(buf, size, "%s/Emu42", adaptiveRoot);
}

DWORD GetFileAttributes(LPCTSTR path) {
    struct stat st;
    if (!strncmp(path, "/__emu42_saf__/", 15)) {
        HANDLE file = CreateFile(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
        if (file == INVALID_HANDLE_VALUE) return (DWORD)-1;
        CloseHandle(file);
        return FILE_ATTRIBUTE_NORMAL;
    }
    if (stat(path, &st)) return (DWORD)-1;
    return S_ISDIR(st.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;
}

DWORD GetEnvironmentVariable(LPCTSTR name, LPTSTR buf, DWORD size) {
    const char *value = getenv(name);
    if (!value) return 0;
    return snprintf(buf, size, "%s", value);
}

/* FaceApplyKML supplies bottom-up 0x00RRGGBB DIBs. The Android blitter
 * keeps RGBA bytes in its 32-bit surfaces, including the pressed-key strip. */
void AndroidFacePixels(HDC dc) {
    HBITMAP bitmap = GetCurrentObject(dc, OBJ_BITMAP);
    if (!bitmap || bitmap->androidFacePixels) return;
    DWORD *pixels = (DWORD *)bitmap->bitmapBits;
    size_t count = (size_t)bitmap->bitmapInfoHeader->biWidth * abs(bitmap->bitmapInfoHeader->biHeight);
    for (size_t i = 0; i < count; ++i) {
        DWORD rgb = pixels[i];
        pixels[i] = 0xff000000 | ((rgb & 255) << 16) | (rgb & 0xff00) | ((rgb >> 16) & 255);
    }
    bitmap->androidFacePixels = TRUE;
}
void __real_SetMainBitmap(HDC dc, HBITMAP old);
void __wrap_SetMainBitmap(HDC dc, HBITMAP old) {
    AndroidFacePixels(dc);
    __real_SetMainBitmap(dc, old);
}
