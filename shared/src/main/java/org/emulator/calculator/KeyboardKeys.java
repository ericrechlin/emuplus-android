// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import java.util.HashMap;
import java.util.Map;

/**
 * The calculator key each key of a hardware keyboard holds down. The calculator key comes from the character
 * a key types, and that depends on Shift: Shift+8 presses the multiply key. When Shift is let go first, the 8
 * that comes up is the digit, and releasing the digit key left the multiply key down for good. A key that
 * comes up releases the calculator key it pressed.
 */
final class KeyboardKeys {
    private final Map<Integer, Integer> pressed = new HashMap<>();

    /** A keyboard key went down (or repeats) and presses this calculator key. */
    void down(int keyCode, int calculatorKey) {
        pressed.put(keyCode, calculatorKey);
    }

    /** The calculator key to release for a keyboard key that came up; "now" is what the key would press now. */
    Integer up(int keyCode, Integer now) {
        Integer held = pressed.remove(keyCode);
        return held != null ? held : now;
    }

    void clear() {
        pressed.clear();
    }
}
