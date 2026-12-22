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

    /**
     * The calculator key to press for a keyboard key that went down; "now" is what the key types now, null for
     * nothing. A repeat of a key that is held presses what the key pressed first, also when Shift changed since.
     */
    Integer down(int keyCode, Integer now, boolean repeat) {
        Integer held = pressed.get(keyCode);
        if (repeat && held != null) return held;
        if (now != null) pressed.put(keyCode, now); else pressed.remove(keyCode);
        return now;
    }

    /** The calculator key to release for a keyboard key that came up; "now" is what the key would press now. */
    Integer up(int keyCode, Integer now) {
        Integer held = pressed.remove(keyCode);
        return held != null ? held : now;
    }

    /**
     * What to do with a press. A soft keyboard that is just starting can hand a key's press back late, after its
     * release went straight to the calculator: the key stayed down for good, and repeated.
     */
    enum Press { HOLD, RELEASE_AT_ONCE, IGNORE }

    /** A release that came before its press: the time of that press, and whether the press has come since. */
    private static final class EarlyRelease {
        final long downTime;
        boolean pressCame;
        EarlyRelease(long downTime) { this.downTime = downTime; }
    }
    private final Map<Integer, EarlyRelease> early = new HashMap<>();

    boolean isDown(int keyCode) {
        return pressed.containsKey(keyCode);
    }

    /**
     * A key that is not down came up; downTime is the time of its press (KeyEvent.getDownTime()). Its release must
     * not reach the calculator now: there a release can be a key of its own (the letters of the HP-42S).
     */
    void cameUpFirst(int keyCode, long downTime) {
        if (downTime != 0) early.put(keyCode, new EarlyRelease(downTime));
    }

    /** A key goes down, or repeats. */
    Press wentDown(int keyCode, long downTime) {
        EarlyRelease release = early.get(keyCode);
        if (release == null) return Press.HOLD;
        if (release.downTime != downTime) {
            early.remove(keyCode);
            return Press.HOLD;
        }
        if (release.pressCame) return Press.IGNORE;    // a repeat of a key that is up again
        release.pressCame = true;
        return Press.RELEASE_AT_ONCE;
    }

    void clear() {
        pressed.clear();
    }
}
