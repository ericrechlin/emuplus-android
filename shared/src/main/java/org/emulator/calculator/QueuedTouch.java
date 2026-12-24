// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import java.util.HashSet;
import java.util.Set;

/**
 * Emu71+: the fingers on the faceplate use the queue of the connected keyboard. A tap can be shorter than the
 * calculator needs on a busy phone, so the next change of a key waits until the calculator has taken the last one.
 * What was pressed is known at once; a finger that stays down keeps its key down, and so do two fingers.
 * UI thread only.
 */
final class QueuedTouch implements TouchKeys.Calculator {
    interface Core extends TouchKeys.Calculator {
        boolean queued();
        /** What touchDown would press at (x, y), without pressing it. */
        int target(int x, int y);
        /** Queues the f or g key that the key hint at (x, y) needs first. */
        void beforeHint(int x, int y);
    }

    private final Core core;
    private final KeyInputQueue queue;
    private final Set<Integer> down = new HashSet<>();    // since the last buttonUp, which lets them all go

    QueuedTouch(Core core, KeyInputQueue queue) {
        this.core = core;
        this.queue = queue;
    }

    @Override public int touchDown(int x, int y) {
        if (!core.queued()) return core.touchDown(x, y);
        int target = core.target(x, y);
        if (target == TouchKeys.OTHER) core.beforeHint(x, y);
        if (target != TouchKeys.NOTHING) {
            down.add(target);
            queue.press(target, () -> core.touchDown(x, y));
        }
        return target;
    }

    @Override public void releaseButton(int button) {
        if (core.queued()) queue.release(button, () -> core.releaseButton(button));
        else core.releaseButton(button);
    }

    @Override public void buttonUp(int x, int y) {
        if (core.queued()) {
            queue.release(new HashSet<>(down), () -> core.buttonUp(x, y));    // after the presses that still wait
            down.clear();
        }
        else core.buttonUp(x, y);
    }
}
