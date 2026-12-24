// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.List;
import org.junit.Test;

/** The keyboard of a PC on the Large Screen, with a calculator that takes its keys late. */
public class DosKeysTest {
    private static final int F = 402, PLUS = 314, THREE = 312, ON = 401, SLASH = 114;
    private final ArrayDeque<Runnable> ui = new ArrayDeque<>();
    private final List<Integer> calls = new ArrayList<>();
    private long now = 100000;
    private boolean taken;
    private final KeyInputQueue queue = new KeyInputQueue(
            (action, delay) -> ui.addLast(() -> { now += delay; action.run(); }), () -> now, () -> taken, () -> false, () -> false);
    private final DosKeys keys = new DosKeys(new DosKeys.Core() {
        @Override public int[] keySteps(int key, boolean shift, boolean ctrl) {
            switch (key) {
                case '3': return new int[] {THREE};
                case '+': return new int[] {F, -F, PLUS};
                case '/': return new int[] {SLASH, ON, -ON, -SLASH};
                case 'z': return new int[0];
                default: return null;
            }
        }
        @Override public void button(int slot, int button, boolean down) { calls.add(down ? button : -button); taken = false; }
    }, queue);

    private void turns(int count) { while (count-- > 0 && !ui.isEmpty()) ui.removeFirst().run(); }
    private void takeAll() { for (int i = 0; i < 20; i++) { taken = true; turns(1); } }

    @Test public void eachStepOfAShiftedCharacterWaitsForTheOneBefore() {
        assertTrue(keys.down(1, '+', false, false));
        keys.up(1);
        turns(20);
        List<Integer> all = Arrays.asList(F, -F, PLUS, -PLUS);
        assertEquals(all.subList(0, 1), calls);
        for (int done = 2; done <= 4; done++) {
            taken = true;
            turns(2);
            turns(10);
            assertEquals(all.subList(0, done), calls);
        }
    }

    @Test public void aHeldKeyStaysDown() {
        keys.down(1, '3', false, false);
        taken = true;
        now += 5000;
        turns(100);
        assertEquals(Collections.singletonList(THREE), calls);
        keys.up(1);
        assertEquals(Arrays.asList(THREE, -THREE), calls);
    }

    @Test public void textOfASoftKeyboardComesKeyByKey() {
        for (char c : "3+3".toCharArray()) keys.tap(c, c);
        takeAll();
        assertEquals(Arrays.asList(THREE, -THREE, F, -F, PLUS, -PLUS, THREE, -THREE), calls);
    }

    @Test public void theChordOfOnAndSlashIsDownTogether() {
        assertTrue(keys.down(1, '/', false, true));
        assertFalse(keys.up(1));
        takeAll();
        assertEquals(Arrays.asList(SLASH, ON, -ON, -SLASH), calls);
    }

    @Test public void anFWithoutItsKeyIsNotLeftStanding() {
        keys.down(1, '+', false, false);
        keys.up(1);
        turns(3);
        assertEquals(Collections.singletonList(F), calls);
        queue.cancel();                                         // a pause, or another window
        keys.finish();
        assertEquals(Arrays.asList(F, -F, PLUS, -PLUS), calls);
        turns(20);
        keys.finish();
        assertEquals(4, calls.size());
    }

    @Test public void aKeyThatHasNotBegunIsDropped() {
        keys.down(1, '3', false, false);
        keys.down(2, '+', false, false);
        queue.cancel();
        keys.finish();
        assertEquals(Collections.singletonList(THREE), calls);
    }

    @Test public void aKeyHintThatWentDownOwesNothing() {
        keys.beforeHint(new int[] {F, -F, PLUS});
        queue.press("hint", keys::hintDown);
        takeAll();
        queue.cancel();
        keys.finish();
        assertEquals(Arrays.asList(F, -F), calls);
    }

    @Test public void theKeysOfAChordHaveDifferentSlots() {
        assertTrue(SLASH % 4 != ON % 4);
    }

    @Test public void aKeyThatIsDownOrUnknownIsNotPressed() {
        assertTrue(keys.down(1, '3', false, false));
        assertFalse(keys.down(1, '3', false, false));
        assertFalse(keys.down(2, 'x', false, false));
        assertTrue(keys.down(3, 'z', false, false));
        assertFalse(keys.up(3));
    }
}
