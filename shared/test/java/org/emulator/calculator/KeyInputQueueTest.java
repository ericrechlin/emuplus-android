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

public class KeyInputQueueTest {
    private final ArrayDeque<Runnable> ui = new ArrayDeque<>();
    private final List<String> events = new ArrayList<>();
    private long now = 100000;
    private boolean taken, scanning, starting;
    private final KeyInputQueue queue = new KeyInputQueue(
            (action, delay) -> ui.addLast(() -> { now += delay; action.run(); }), () -> now, () -> taken, () -> scanning, () -> starting);

    private void press(String name) { queue.press(name.split(" ")[0], () -> { events.add(name); taken = false; }); }
    private void release(String name) { queue.release(name.split(" ")[0], () -> { events.add(name); taken = false; }); }
    private void text(String name) { queue.text(() -> events.add(name)); }
    private void turns(int count) { while (count-- > 0 && !ui.isEmpty()) ui.removeFirst().run(); }

    @Test public void aKeyComesUpOnlyWhenTheRomHasTakenThePress() {
        press("down");
        assertEquals(Collections.singletonList("down"), events);     // at once
        release("up");
        turns(20);
        assertEquals(Collections.singletonList("down"), events);
        taken = true;
        turns(1);
        assertEquals(Arrays.asList("down", "up"), events);
        assertTrue(ui.isEmpty());
    }

    @Test public void aNewCalculatorGetsItsFirstKeysWhenItIsReady() {
        starting = true;
        press("down");
        release("up");
        text("a");
        turns(500);
        assertEquals(Collections.emptyList(), events);
        starting = false;
        turns(1);
        assertEquals(Collections.singletonList("down"), events);
        taken = true;
        turns(1);
        taken = true;
        turns(2);
        assertEquals(Arrays.asList("down", "up", "a"), events);
    }

    @Test public void theWaitsDoNotAddUpWhenTheRomDoesNotLook() {
        List<String> expected = new ArrayList<>();
        for (int key = 0; key < 10; key++) {
            press(key + " down");
            release(key + " up");
            expected.addAll(Arrays.asList(key + " down", key + " up"));
        }
        press("ON");
        expected.add("ON");
        long start = now;
        turns(1000);
        assertEquals(expected, events);
        assertTrue("" + (now - start), now - start <= KeyInputQueue.PRESS_WAIT + 10);
    }

    @Test public void aSlowRomOnItsWayToTheScanIsWaitedForAndNoKeyAfterItIsLost() {
        press("1 down");
        release("1 up");
        press("2 down");
        release("2 up");
        scanning = true;
        for (long start = now; now - start < KeyInputQueue.PRESS_WAIT * 2; ) turns(1);
        assertEquals(Collections.singletonList("1 down"), events);
        taken = true;
        turns(1);
        assertEquals(Arrays.asList("1 down", "1 up"), events);
        turns(20);
        assertEquals(2, events.size());                              // the release is waited for as well
        taken = true;
        turns(1);
        turns(20);
        assertEquals(Arrays.asList("1 down", "1 up", "2 down"), events);
    }

    @Test public void aScanThatNeverEndsDoesNotHoldTheKeysForGood() {
        scanning = true;
        press("down");
        release("up");
        turns((int) KeyInputQueue.SCAN_WAIT);
        assertEquals(Arrays.asList("down", "up"), events);
    }

    @Test public void afterThatItWaitsAgain() {
        press("1 down");
        release("1 up");
        turns(1000);
        now += KeyInputQueue.DEAF;
        taken = true;
        press("2 down");
        release("2 up");
        turns(20);
        assertEquals(Arrays.asList("1 down", "1 up", "2 down"), events);
    }

    @Test public void aReleaseNobodyLookedAtDoesNotEndTheWaiting() {
        press("1 down");
        taken = true;
        release("1 up");
        press("2 down");
        turns(1000);                                                 // the release times out
        assertEquals(Arrays.asList("1 down", "1 up", "2 down"), events);
        release("2 up");
        turns(20);
        assertEquals(3, events.size());                              // the press is waited for
    }

    @Test public void aKeyPressedAgainWaitsLongerForItsOwnRelease() {
        press("L down");
        taken = true;
        release("L up");                                             // the ROM is slow to look at it
        press("L down");
        long start = now;
        while (now - start < KeyInputQueue.RELEASE_WAIT + 100) turns(1);
        assertEquals(Arrays.asList("L down", "L up"), events);
        taken = true;
        turns(1);
        assertEquals(Arrays.asList("L down", "L up", "L down"), events);
    }

    @Test public void anotherKeyDoesNotWaitThatLong() {
        press("L down");
        taken = true;
        release("L up");
        press("E down");
        long start = now;
        while (events.size() < 3) turns(1);
        assertTrue("" + (now - start), now - start <= KeyInputQueue.RELEASE_WAIT + 10);
    }

    @Test public void theWaitForTheOwnReleaseEnds() {
        press("ENTER down");
        taken = true;
        release("ENTER up");
        press("ENTER down");
        long start = now;
        while (events.size() < 3) turns(1);                          // a long command: nobody looks
        assertTrue("" + (now - start), now - start <= KeyInputQueue.PRESS_WAIT + 10);
    }

    @Test public void textAndHardwareKeysKeepTheirOrder() {
        press("Enter down");
        release("Enter up");
        text("A");
        press("Backspace down");
        turns(20);
        assertEquals(Collections.singletonList("Enter down"), events);
        turns(1000);
        assertEquals(Arrays.asList("Enter down", "Enter up", "A", "Backspace down"), events);
    }

    @Test public void textYieldsBetweenTapsAndACancelDropsOnlyWhatWaits() {
        text("A");
        text("B");
        ui.addLast(() -> events.add("paint"));
        assertTrue(events.isEmpty());
        turns(1);
        assertEquals(Collections.singletonList("A"), events);
        turns(100);
        assertEquals(Arrays.asList("A", "paint", "B"), events);

        events.clear();
        text("old1");
        text("old2");
        turns(1);
        queue.cancel();                                              // another document, or a pause
        text("new");
        turns(100);
        assertEquals(Arrays.asList("old1", "new"), events);
    }

    @Test public void aTapTheCalculatorDidNotTakeDropsTheTextOnly() {
        queue.text(() -> { events.add("failed"); queue.cancelText(); });
        text("B");
        release("up");
        turns(100);
        assertEquals(Arrays.asList("failed", "up"), events);
    }
}
