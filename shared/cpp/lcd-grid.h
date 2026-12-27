// SPDX-License-Identifier: GPL-2.0-or-later
// The LCD gaps of the HP 17bII+: a 3.76 by 5.86 dot on a 4.06 by 6.20 pitch.
#ifndef ANDROID_LCD_GRID_H
#define ANDROID_LCD_GRID_H
#include <stdint.h>

typedef struct {
    int dot, first, second;
} LcdSpan;

// At a pitch of at least one pixel at most two dots touch a pixel.
// The weights are in 256ths of a pixel. The rest is the unlit glass.
// A matrix uses units of 1/cols and 1/rows, a digit uses 1/256.
static inline LcdSpan lcdSpan(int pos, int unit, int pitch, int count, int across, int gaps) {
    int scale = across ? 406 : 620;
    int ink = !gaps || pitch <= unit ? scale : (across ? 376 : 586);
    int dot = pos <= 0 ? 0 : pos / pitch;
    if (dot >= count || pos <= -unit) return (LcdSpan){0, 0, 0};
    int offset = (pos - dot * pitch) * scale;
    int end = offset + unit * scale;
    int a = (end < pitch * ink ? end : pitch * ink) - (offset > 0 ? offset : 0);
    int b = dot + 1 < count ? end - pitch * scale : 0;
    if (b > pitch * ink) b = pitch * ink;
    int whole = unit * scale;
    int first = a > 0 ? (int)(((int64_t)a * 256 + whole/2) / whole) : 0;
    int second = b > 0 ? (int)(((int64_t)b * 256 + whole/2) / whole) : 0;
    if (first + second > 256) second = 256 - first;
    return (LcdSpan){dot, first, second};
}

// Three 8-bit channels. The two outer channels can be accumulated together.
static inline uint32_t lcdMix(uint32_t a, uint32_t b, uint32_t paper, int wa, int wb) {
    const uint32_t rb = 0xff00ff, g = 0xff00;
    int wp = 256 - wa - wb;
    return ((((a & rb)*wa + (b & rb)*wb + (paper & rb)*wp + 0x800080) >> 8) & rb)
         | ((((a & g)*wa + (b & g)*wb + (paper & g)*wp + 0x8000) >> 8) & g);
}

#endif
