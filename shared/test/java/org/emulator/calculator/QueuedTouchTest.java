// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.List;
import org.junit.Test;

/** Fingers on the faceplate of a calculator that takes its keys late. */
public class QueuedTouchTest {
    private final ArrayDeque<Runnable> ui = new ArrayDeque<>();
    private final List<String> calls = new ArrayList<>();
    private long now = 100000;
    private boolean taken, queued = true;
    private final KeyInputQueue queue = new KeyInputQueue(
            (action, delay) -> ui.addLast(() -> { now += delay; action.run(); }), () -> now, () -> taken, () -> false, () -> false);
    // buttons 10 wide in a row, x 90 to 99 a key hint, from 100 on nothing
    private final TouchKeys keys = new TouchKeys(new QueuedTouch(new QueuedTouch.Core() {
        @Override public boolean queued() { return queued; }
        @Override public int target(int x, int y) { return x >= 100 ? TouchKeys.NOTHING : x >= 90 ? TouchKeys.OTHER : x / 10; }
        @Override public void beforeHint(int x, int y) { queue.press("f", () -> calls.add("f")); }
        @Override public int touchDown(int x, int y) {
            int button = x >= 100 ? TouchKeys.NOTHING : x >= 90 ? TouchKeys.OTHER : x / 10;
            calls.add("down " + button);
            taken = false;
            return button;
        }
        @Override public void releaseButton(int button) { calls.add("release " + button); taken = false; }
        @Override public void buttonUp(int x, int y) { calls.add("up all"); taken = false; }
    }, queue));

    private void turns(int count) { while (count-- > 0 && !ui.isEmpty()) ui.removeFirst().run(); }
    private void takeAll() { for (int i = 0; i < 20; i++) { taken = true; turns(1); } }

    @Test public void aShortTapStaysDownUntilTheCalculatorHasTakenIt() {
        assertTrue(keys.down(0, 15, 0));
        keys.up(0, 15, 0);
        turns(20);
        assertEquals(Collections.singletonList("down 1"), calls);
        taken = true;
        turns(1);
        assertEquals(Arrays.asList("down 1", "up all"), calls);
    }

    @Test public void aTapTheCalculatorTookAtOnceIsNotHeldUp() {
        keys.down(0, 15, 0);
        taken = true;
        keys.up(0, 15, 0);
        assertEquals(Arrays.asList("down 1", "up all"), calls);
        assertTrue(ui.isEmpty());
    }

    @Test public void aLongHoldStaysDownUntilTheFingerLifts() {
        keys.down(0, 15, 0);
        taken = true;
        now += 5000;
        turns(100);
        assertEquals(Collections.singletonList("down 1"), calls);
        keys.up(0, 15, 0);
        assertEquals(Arrays.asList("down 1", "up all"), calls);
    }

    @Test public void twoKeysAtOnceAreDownTogether() {              // ON and another key
        keys.down(0, 5, 0);
        keys.down(1, 25, 0);
        takeAll();
        assertEquals(Arrays.asList("down 0", "down 2"), calls);
        keys.up(1, 25, 0);
        keys.up(0, 5, 0);
        takeAll();
        assertEquals(Arrays.asList("down 0", "down 2", "release 2", "up all"), calls);
    }

    @Test public void fastTypingWithTwoFingersKeepsItsOrder() {
        keys.down(0, 15, 0);
        keys.down(1, 25, 0);
        keys.up(0, 15, 0);
        keys.down(0, 35, 0);
        keys.up(1, 25, 0);
        keys.up(0, 35, 0);
        takeAll();
        assertEquals(Arrays.asList("down 1", "down 2", "release 1", "down 3", "release 2", "up all"), calls);
    }

    @Test public void aHeldShiftStaysDownForTheKeysOfAnotherFinger() {
        keys.down(0, 5, 0);
        for (int x : new int[] {15, 25}) { keys.down(1, x, 0); keys.up(1, x, 0); }
        takeAll();
        assertEquals(Arrays.asList("down 0", "down 1", "release 1", "down 2", "release 2"), calls);
        keys.up(0, 5, 0);
        assertEquals("up all", calls.get(5));
    }

    @Test public void aKeyHintOfTheLargeScreenKeepsItsPlaceAmongTheKeys() {
        keys.down(0, 15, 0);
        keys.up(0, 15, 0);
        keys.down(0, 95, 0);
        keys.up(0, 95, 0);
        keys.down(0, 25, 0);
        keys.up(0, 25, 0);
        takeAll();
        assertEquals(Arrays.asList("down 1", "up all", "f", "down -2", "up all", "down 2", "up all"), calls);
    }

    @Test public void whileAKeyHintIsHeldOtherFingersPressNothing() {
        keys.down(0, 95, 0);
        org.junit.Assert.assertFalse(keys.down(1, 96, 0));      // no second f, which would change the next key
        org.junit.Assert.assertFalse(keys.down(1, 15, 0));
        keys.up(1, 15, 0);
        takeAll();
        assertEquals(Arrays.asList("f", "down -2"), calls);
        keys.up(0, 95, 0);
        assertEquals("up all", calls.get(2));
        keys.down(0, 15, 0);                                    // it is on its way up: the next key is not lost
        keys.up(0, 15, 0);
        takeAll();
        assertEquals(Arrays.asList("f", "down -2", "up all", "down 1", "up all"), calls);
    }

    @Test public void besideTheKeysNothingIsPressed() {
        org.junit.Assert.assertFalse(keys.down(0, 105, 0));
        assertTrue(calls.isEmpty());
    }

    @Test public void theOtherCalculatorsAreAsBefore() {
        queued = false;
        keys.down(0, 15, 0);
        keys.down(1, 25, 0);
        keys.up(0, 15, 0);
        keys.up(1, 25, 0);
        assertEquals(Arrays.asList("down 1", "down 2", "release 1", "up all"), calls);
        assertTrue(ui.isEmpty());
    }
}
