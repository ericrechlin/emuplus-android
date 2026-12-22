package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;

import org.junit.Test;

/** A hardware key that comes up releases the calculator key it pressed, whatever Shift does in between. */
public class KeyboardKeysTest {
    private static final int KEYCODE_8 = 15, VK_8 = 0x38, VK_MULTIPLY = 0x6A;

    @Test public void shiftLetGoFirstStillReleasesTheKeyThatWentDown() {
        KeyboardKeys keys = new KeyboardKeys();
        keys.down(KEYCODE_8, VK_MULTIPLY);                              // Shift+8 types '*'
        assertEquals(Integer.valueOf(VK_MULTIPLY), keys.up(KEYCODE_8, VK_8));   // Shift is up already: the key is '8' now
        // and nothing is remembered after that
        assertEquals(Integer.valueOf(VK_8), keys.up(KEYCODE_8, VK_8));
    }

    @Test public void aKeyThatNeverWentDownReleasesWhatItTypes() {
        KeyboardKeys keys = new KeyboardKeys();
        assertEquals(Integer.valueOf(VK_8), keys.up(KEYCODE_8, VK_8));
        assertNull(keys.up(KEYCODE_8, null));
    }

    @Test public void clearedKeysAreForgotten() {
        KeyboardKeys keys = new KeyboardKeys();
        keys.down(KEYCODE_8, VK_MULTIPLY);
        keys.clear();
        assertEquals(Integer.valueOf(VK_8), keys.up(KEYCODE_8, VK_8));
    }
}
