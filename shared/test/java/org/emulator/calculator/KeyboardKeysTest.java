package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

/** A hardware key that comes up releases the calculator key it pressed, whatever Shift does in between. */
public class KeyboardKeysTest {
    private static final int KEYCODE_8 = 15, VK_8 = 0x38, VK_MULTIPLY = 0x6A;

    @Test public void shiftLetGoFirstStillReleasesTheKeyThatWentDown() {
        KeyboardKeys keys = new KeyboardKeys();
        keys.down(KEYCODE_8, VK_MULTIPLY, false);                              // Shift+8 types '*'
        assertEquals(Integer.valueOf(VK_MULTIPLY), keys.up(KEYCODE_8, VK_8));   // Shift is up already: the key is '8' now
        // and nothing is remembered after that
        assertEquals(Integer.valueOf(VK_8), keys.up(KEYCODE_8, VK_8));
    }

    @Test public void aRepeatAfterShiftWasLetGoKeepsTheKeyThatWentDown() {
        KeyboardKeys keys = new KeyboardKeys();
        assertEquals(Integer.valueOf(VK_MULTIPLY), keys.down(KEYCODE_8, VK_MULTIPLY, false));
        // 8 is still held and repeats, as a digit now: no second calculator key goes down
        assertEquals(Integer.valueOf(VK_MULTIPLY), keys.down(KEYCODE_8, VK_8, true));
        assertEquals(Integer.valueOf(VK_MULTIPLY), keys.up(KEYCODE_8, VK_8));
    }

    @Test public void aNewPressReplacesOneWhoseReleaseWasLost() {
        KeyboardKeys keys = new KeyboardKeys();
        keys.down(KEYCODE_8, VK_MULTIPLY, false);
        assertEquals(Integer.valueOf(VK_8), keys.down(KEYCODE_8, VK_8, false));
        assertEquals(Integer.valueOf(VK_8), keys.up(KEYCODE_8, VK_8));
    }

    @Test public void aKeyThatNeverWentDownReleasesWhatItTypes() {
        KeyboardKeys keys = new KeyboardKeys();
        assertEquals(Integer.valueOf(VK_8), keys.up(KEYCODE_8, VK_8));
        assertNull(keys.up(KEYCODE_8, null));
    }

    @Test public void clearedKeysAreForgotten() {
        KeyboardKeys keys = new KeyboardKeys();
        keys.down(KEYCODE_8, VK_MULTIPLY, false);
        keys.clear();
        assertEquals(Integer.valueOf(VK_8), keys.up(KEYCODE_8, VK_8));
    }

    @Test public void aReleaseThatOvertookItsPressIsMadeUpFor() {
        KeyboardKeys keys = new KeyboardKeys();
        assertFalse(keys.isDown(KEYCODE_8));
        keys.cameUpFirst(KEYCODE_8, 1000);                   // the release of the press made at 1000 comes first
        assertEquals(KeyboardKeys.Press.RELEASE_AT_ONCE, keys.wentDown(KEYCODE_8, 1000));
        assertEquals(KeyboardKeys.Press.IGNORE, keys.wentDown(KEYCODE_8, 1000));     // its repeats, late as well
        assertEquals(KeyboardKeys.Press.IGNORE, keys.wentDown(KEYCODE_8, 1000));
        assertEquals(KeyboardKeys.Press.HOLD, keys.wentDown(KEYCODE_8, 2000));       // the next press, as usual
        assertEquals(KeyboardKeys.Press.HOLD, keys.wentDown(KEYCODE_8, 2000));       // and its repeats
    }

    @Test public void aReleaseWithoutAPressDoesNotEndALaterPress() {
        KeyboardKeys keys = new KeyboardKeys();
        keys.cameUpFirst(KEYCODE_8, 1000);
        assertEquals(KeyboardKeys.Press.HOLD, keys.wentDown(KEYCODE_8, 1500));
        keys.cameUpFirst(KEYCODE_8, 0);                      // events without a time do not tell
        assertEquals(KeyboardKeys.Press.HOLD, keys.wentDown(KEYCODE_8, 0));
    }

    @Test public void aKeyIsDownUntilItComesUp() {
        KeyboardKeys keys = new KeyboardKeys();
        keys.down(KEYCODE_8, VK_8, false);
        assertTrue(keys.isDown(KEYCODE_8));
        keys.up(KEYCODE_8, VK_8);
        assertFalse(keys.isDown(KEYCODE_8));
    }
}
