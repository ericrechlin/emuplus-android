// SPDX-License-Identifier: GPL-2.0-or-later
#include "lcd-grid.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static void coverage(int count, int size, int horizontal, int gaps) {
    double sum[137] = {0};
    for (int i = 0; i < size; ++i) {
        LcdSpan s = lcdSpan(i*count, count, size, count, horizontal, gaps);
        assert(s.dot >= 0 && s.dot < count);
        assert(s.first >= 0 && s.second >= 0 && s.first + s.second <= 256);
        if (!gaps) assert(s.first + s.second == 256);
        sum[s.dot] += s.first / 256.0;
        if (s.second) {
            assert(s.dot + 1 < count);
            sum[s.dot + 1] += s.second / 256.0;
        }
        // An unlit pixel in any channel must stay identical to the glass.
        for (int n = 0; n < 256; ++n) {
            unsigned rgb = n * 0x010101u;
            assert(lcdMix(rgb, rgb, rgb, s.first, s.second) == rgb);
        }
    }
    double pitch = (double)size/count;
    double want = !gaps || pitch == 1 ? pitch : pitch * (horizontal ? 3.76/4.06 : 5.86/6.20);
    for (int i = 0; i < count; ++i) assert(fabs(sum[i] - want) < .005);
}

static void check(int count, int size, int horizontal) {
    coverage(count, size, horizontal, 0);
    coverage(count, size, horizontal, 1);
}

int main(void) {
    check(131, 131, 1);
    check(64, 64, 0);
    for (int w = 328; w <= 458; ++w) {
        check(131, w, 1);
        check(64, (64*w + 65)/131, 0);
        check(80, (80*w + 65)/131, 0);
    }
    check(137, 574, 1);
    check(132, 539, 1);
    assert(lcdMix(0xff0000, 0x0000ff, 0x00ff00, 64, 128) == 0x404080);
    // Fractional origin and pitch of a separate five-column digit.
    for (int phase = 0; phase < 256; ++phase) {
        int sum[5] = {0};
        for (int i = 0; i < 20; ++i) {
            LcdSpan s = lcdSpan(i*256 - phase, 256, 850, 5, 1, 1);
            sum[s.dot] += s.first;
            if (s.second) sum[s.dot + 1] += s.second;
        }
        for (int i = 0; i < 5; ++i) assert(abs(sum[i] - 787) <= 1);
    }
    puts("LCD grid: equal coverage at 1x, fractional pitches and digit origins");
    return 0;
}
