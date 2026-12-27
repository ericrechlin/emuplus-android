// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.calculator;

import org.junit.Test;

import static org.junit.Assert.assertEquals;

public class LcdGridTest {
    @Test public void theBitmapAndItsDestinationHaveTheSameDevicePixels() {
        // HP 48GX at 566 px across. A fractional copy lost one column of the first T.
        float scale = 566f / 1045;
        assertEquals(71, LcdGrid.snap(132, scale, 0) * scale, .0001f);
        assertEquals(497, LcdGrid.snap(918, scale, 0) * scale, .0001f);
        for (int width = 436; width <= 609; ++width) {
            scale = width / 1045f;
            for (float pan : new float[]{-103.25f, 0, .5f, 54.75f}) {
                float left = LcdGrid.snap(132, scale, pan) * scale + pan;
                float right = LcdGrid.snap(918, scale, pan) * scale + pan;
                assertEquals(Math.round(132 * scale + pan), left, .0001f);
                assertEquals(Math.round(918 * scale + pan), right, .0001f);
                assertEquals(Math.round(right - left), right - left, .0001f);
            }
        }
    }
}
