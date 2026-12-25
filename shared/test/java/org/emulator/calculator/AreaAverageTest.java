// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

package org.emulator.calculator;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

import java.util.Arrays;

public class AreaAverageTest {
    @Test public void oneColorStaysThatColor() {
        int[] source = new int[1080 * 700], expected = new int[66 * 43];
        Arrays.fill(source, 0xFF35424D);
        Arrays.fill(expected, 0xFF35424D);
        assertArrayEquals(expected, AreaAverage.reduce(source, 1080, 700, 66, 43));
    }

    @Test public void theSameSizeChangesNothing() {
        int[] source = {0xFF102030, 0x80FFFFFF, 0, 0xFF000001, 0xFFFFFFFF, 0xFF7F7F7F};
        assertArrayEquals(source, AreaAverage.reduce(source, 3, 2, 3, 2));
    }

    /** One step that looks at two points only would show this line at some places and skip it at others. */
    @Test public void aThinLineCountsWhereverItLies() {
        for (int at = 0; at < 160; at++) {
            int[] source = new int[160];
            Arrays.fill(source, 0xFF000000);
            source[at] = 0xFFFFFFFF;
            int sum = 0;
            for (int point : AreaAverage.reduce(source, 160, 1, 10, 1)) sum += point & 255;
            assertEquals("line at " + at, 16, sum);         // 255 / 16
        }
    }

    @Test public void theBrightnessOfThePictureStays() {
        int width = 97, height = 61;
        int[] source = new int[width * height];
        double before = 0, after = 0;
        java.util.Random random = new java.util.Random(26);
        for (int i = 0; i < source.length; i++) {
            int gray = random.nextInt(256);
            source[i] = 0xFF000000 | gray * 0x10101;
            before += gray;
        }
        int[] small = AreaAverage.reduce(source, width, height, 13, 9);
        for (int point : small) after += point & 255;
        assertEquals(before / source.length, after / small.length, 0.5);
    }

    /** Against the plain sum over all parts of all points. */
    @Test public void everyPointIsTheAverageOfItsArea() {
        java.util.Random random = new java.util.Random(86);
        for (int[] size : new int[][]{{31, 17, 7, 5}, {50, 20, 49, 19}, {40, 9, 40, 3}, {8, 8, 1, 1}, {101, 3, 25, 3}}) {
            int width = size[0], height = size[1], toWidth = size[2], toHeight = size[3];
            int[] source = new int[width * height];
            for (int i = 0; i < source.length; i++) source[i] = random.nextInt();
            int[] small = AreaAverage.reduce(source, width, height, toWidth, toHeight);
            for (int y = 0; y < toHeight; y++) for (int x = 0; x < toWidth; x++) {
                double left = (double) x * width / toWidth, right = (double) (x + 1) * width / toWidth;
                double top = (double) y * height / toHeight, bottom = (double) (y + 1) * height / toHeight;
                double alpha = 0, red = 0, area = (right - left) * (bottom - top);
                for (int v = 0; v < height; v++) for (int u = 0; u < width; u++) {
                    double share = Math.max(0, Math.min(right, u + 1) - Math.max(left, u)) * Math.max(0, Math.min(bottom, v + 1) - Math.max(top, v));
                    alpha += share * (source[v * width + u] >>> 24);
                    red += share * (source[v * width + u] >>> 24) * (source[v * width + u] >> 16 & 255);
                }
                assertEquals(alpha / area, small[y * toWidth + x] >>> 24, 0.51);
                assertEquals(red / alpha, small[y * toWidth + x] >> 16 & 255, 0.51);
            }
        }
    }

    @Test public void aLargerPictureIsNotMade() {
        for (int[] to : new int[][]{{5, 4}, {4, 5}, {0, 1}})
            try {
                AreaAverage.reduce(new int[16], 4, 4, to[0], to[1]);
                org.junit.Assert.fail("made " + to[0] + "x" + to[1]);
            } catch (IllegalArgumentException expected) {
                // the caller enlarges in its own way
            }
    }

    @Test public void clearPointsGiveNoDarkEdge() {
        int[] small = AreaAverage.reduce(new int[]{0xFFFF0000, 0, 0xFFFF0000, 0}, 2, 2, 1, 1);
        assertEquals(0xFF0000, small[0] & 0xFFFFFF);
        assertTrue((small[0] >>> 24) == 128);
    }
}
