package org.emulator.calculator;

import org.junit.Test;

import static org.emulator.calculator.MainScreenView.lcdFits;
import static org.junit.Assert.*;

public class LcdCaptureTest {
    @Test public void cropOnlyTheRenderedLcdInsideTheFrame() {
        // HP-42S Adaptive at half size. The unscaled 1048 x 192 LCD would overrun the frame.
        assertTrue(lcdFits(676, 1255, 76, 275, 524, 96));
        assertFalse(lcdFits(676, 1255, 76, 275, 1048, 192));
        assertTrue(lcdFits(1352, 2510, 151, 550, 1048, 192));

        // An exact fit is legal. Check both axes when the face is being resized.
        assertTrue(lcdFits(100, 100, 10, 10, 90, 90));
        for (int[] span : new int[][]{{10, 91}, {-1, 90}, {10, 0}, {Integer.MAX_VALUE, 10}}) {
            int start = span[0], length = span[1];
            assertFalse(lcdFits(100, 100, start, 10, length, 90));
            assertFalse(lcdFits(100, 100, 10, start, 90, length));
        }
    }
}
