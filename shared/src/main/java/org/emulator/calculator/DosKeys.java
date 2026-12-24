// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import java.util.HashMap;
import java.util.Map;

/**
 * Emu71+: the Emu71/DOS keyboard of the Large Screen. A key of the PC can be several keys of the HP-71B, f or g
 * first. Each change of a key waits in the queue until the calculator has taken the one before it.
 * UI thread only.
 */
final class DosKeys {
    interface Core {
        int[] keySteps(int key, boolean shift, boolean ctrl);
        void button(int slot, int button, boolean down);
    }

    /** Holds the f or g key and the keys of a chord, one after the other; no key of a keyboard has these slots. */
    static final int PREFIX = 508;

    private final Core core;
    private final KeyInputQueue queue;
    private int prefix, owed;    // an f or g key that has gone down, and the key it is for, which has not
    private final Map<Integer, Integer> held = new HashMap<>();   // slot -> the button it holds

    DosKeys(Core core, KeyInputQueue queue) {
        this.core = core;
        this.queue = queue;
    }

    /** False when the key has no meaning here, or is down already. */
    boolean down(int slot, int key, boolean shift, boolean ctrl) {
        if (held.containsKey(slot)) return false;
        int[] steps = core.keySteps(key, shift, ctrl);
        if (steps == null) return false;
        int last = steps.length - 1;
        if (last >= 0 && steps[last] < 0) {
            for (int step : steps) step(step);          // a chord, nothing stays down
        } else if (last >= 0) {
            int button = steps[last];
            prefix(steps);
            held.put(slot, button);
            queue.press(button, () -> { owed = 0; core.button(slot, button, true); });
        }
        return true;
    }

    /** The f or g key of these steps, if they have one. */
    private void prefix(int[] steps) {
        if (steps.length != 3) return;
        queue.press(steps[0], () -> {
            prefix = steps[0];
            owed = steps[2];
            core.button(PREFIX + prefix % 4, prefix, true);
        });
        step(steps[1]);
    }

    private void step(int step) {
        int button = Math.abs(step), slot = PREFIX + button % 4;    // 114 and 401 of a chord are down together
        if (step > 0) queue.press(button, () -> core.button(slot, button, true));
        else queue.release(button, () -> core.button(slot, button, false));
    }

    /** False when the key holds nothing. */
    boolean up(int slot) {
        Integer button = held.remove(slot);
        if (button == null) return false;
        queue.release(button, () -> core.button(slot, button, false));
        return true;
    }

    /** A character of a soft keyboard. */
    void tap(int slot, int key) {
        if (down(slot, key, false, false)) up(slot);
    }

    /** The f or g key before a key hint; hintDown() follows when the hint itself is pressed. */
    void beforeHint(int[] steps) {
        if (steps != null) prefix(steps);
    }

    void hintDown() {
        owed = 0;
    }

    /**
     * The queue was emptied. An f or g key without the key it was for would change the next key, so that one is
     * still tapped. Then the keys are forgotten.
     */
    void finish() {
        if (owed != 0) {
            core.button(PREFIX + prefix % 4, prefix, false);
            core.button(PREFIX, owed, true);
            core.button(PREFIX, owed, false);
        }
        clear();
    }

    /** Forgets the keys. */
    void clear() {
        owed = 0;
        held.clear();
    }
}
