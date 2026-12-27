// SPDX-License-Identifier: GPL-2.0-or-later
// Paint a view-only Android bitmap. The input is the centre of each dot in
// the finished picture, including any intermediate shades on a graphing LCD.
#include <jni.h>
#include <android/bitmap.h>
#include <stdlib.h>
#include <string.h>
#include "core/pch.h"
#include "core/scalewin.h"
#include "lcd-grid.h"

enum { MAX_COLS = 137, MAX_ROWS = 80 };

static int brightness(unsigned pixel) {
    return 2 * ((pixel >> 16) & 255) + 5 * ((pixel >> 8) & 255) + (pixel & 255);
}

// A transparent LCD shows the face through its unlit dots. Take that color
// from the picture, falling back to the face if the entire strip is lit.
static unsigned glass(const jint *src, int n, int step, unsigned on, unsigned fallback) {
    unsigned best = fallback;
    int light = -1;
    for (int i = 0; i < n; ++i) {
        unsigned p = src[i * step] & 0xffffff;
        if (p != on && brightness(p) > light) {
            best = p;
            light = brightness(p);
        }
    }
    return best;
}

static void horizontal(unsigned *out, const jint *dots, const LcdSpan *spans,
                       int width, const unsigned *paper, int cols) {
    for (int x = 0; x < width; ++x) {
        LcdSpan s = spans[x];
        unsigned bg = cols == 1 ? paper[0] : paper[(2*x + 1)*cols / (2*width)];
        unsigned a = dots[s.dot], b = s.second ? dots[s.dot + 1] : 0;
        if (cols > 1) {
            // A transparent dot belongs to the glass at the destination,
            // even when a pixel straddles two shades of a gradient.
            if ((a & 0xffffff) == paper[s.dot]) a = bg;
            if (s.second && (b & 0xffffff) == paper[s.dot + 1]) b = bg;
        }
        out[x] = lcdMix(a, b, bg, s.first, s.second);
    }
}

JNIEXPORT jboolean JNICALL Java_org_emulator_calculator_NativeLib_renderLcdGrid(
        JNIEnv *env, jclass type, jobject bitmap, jint width, jint height,
        jintArray input, jint cols, jint rows, jint fallback, jboolean gaps) {
    AndroidBitmapInfo info;
    ScaleLcd lcd;
    jint dots[MAX_COLS * MAX_ROWS];
    unsigned paper[MAX_COLS];
    if (cols < 1 || cols > MAX_COLS || rows < 1 || rows > MAX_ROWS ||
        width < cols || height < rows || width > 8192 || height > 8192 ||
        (*env)->GetArrayLength(env, input) != rows * cols ||
        AndroidBitmap_getInfo(env, bitmap, &info) || info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 ||
        width > (int)info.width || height > (int)info.height) return JNI_FALSE;
    GetScaledLcd(&lcd);
    if (lcd.kind != SCALE_LCD_DOTS || lcd.cells > 1 || cols != lcd.cols || rows != lcd.rows)
        return JNI_FALSE;
    (*env)->GetIntArrayRegion(env, input, 0, cols * rows, dots);
    if ((*env)->ExceptionCheck(env)) return JNI_FALSE;

    // A 71B can have a gradient. A 28C can drive only some of its rows.
    int columns = EMUXX == 71 && !lcd.hasOff ? cols : 1;
    int bands = EMUXX == 28 && lcd.rowOn ? rows : 1;
    if (columns > 1) {
        for (int i = 0; i < cols; ++i)
            paper[i] = glass(dots + i, rows, cols, lcd.on, fallback);
    } else if (bands > 1) {
        for (int i = 0; i < rows; ++i)
            paper[i] = lcd.hasOff && lcd.rowOn[i] ? lcd.off :
                    glass(dots + i*cols, cols, 1, lcd.on, fallback);
    } else {
        paper[0] = lcd.hasOff ? lcd.off : glass(dots, rows*cols, 1, lcd.on, fallback);
    }

    // Leave an empty LCD, including the gradient and edges, exactly as drawn.
    int i = 0;
    while (i < rows * cols && (dots[i] & 0xffffff) ==
            paper[columns > 1 ? i % cols : bands > 1 ? i / cols : 0]) ++i;
    if (i == rows * cols) return JNI_FALSE;

    // Only two source rows are needed. A repeated scan line reuses them.
    LcdSpan *spans = malloc(width * (sizeof(LcdSpan) + 2 * sizeof(unsigned)));
    unsigned *pixels;
    if (!spans || AndroidBitmap_lockPixels(env, bitmap, (void **)&pixels)) {
        free(spans);
        return JNI_FALSE;
    }
    unsigned *line = (unsigned *)(spans + width);
    int last = -1;
    int full = -1;
    for (int x = 0; x < width; ++x) spans[x] = lcdSpan(x*cols, cols, width, cols, 1, gaps);
    for (int y = 0; y < height; ++y) {
        LcdSpan s = lcdSpan(y*rows, rows, height, rows, 0, gaps);
        unsigned *out = pixels + y*(info.stride/4);
        if (s.first == 256 && full == s.dot) {
            memcpy(out, out - info.stride/4, width * sizeof(*out));
            continue;
        }
        full = s.first == 256 ? s.dot : -1;
        while (last < s.dot + (s.second != 0)) {
            ++last;
            horizontal(line + (last & 1)*width, dots + last*cols, spans, width,
                       paper + (bands > 1 ? last : 0), columns);
        }
        unsigned *a = line + (s.dot & 1)*width;
        unsigned *b = s.second ? line + ((s.dot + 1) & 1)*width : a;
        unsigned bg = paper[(2*y + 1)*bands / (2*height)];
        for (int x = 0; x < width; ++x) {
            if (columns > 1) bg = paper[(2*x + 1)*columns / (2*width)];
            unsigned rgb = s.first == 256 ? a[x] : lcdMix(a[x], b[x], bg, s.first, s.second);
            out[x] = 0xff000000 | (rgb & 255) << 16 | (rgb & 0xff00) | rgb >> 16;
        }
    }
    AndroidBitmap_unlockPixels(env, bitmap);
    free(spans);
    return JNI_TRUE;
}
