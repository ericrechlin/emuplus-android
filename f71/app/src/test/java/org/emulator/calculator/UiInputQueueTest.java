package org.emulator.calculator;

import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import org.junit.Test;
import static org.junit.Assert.*;

public class UiInputQueueTest {
    @Test public void pasteYieldsBetweenTapsAndACancelDropsOnlyPendingInput() {
        ArrayDeque<Runnable> ui = new ArrayDeque<>();
        UiInputQueue queue = new UiInputQueue(ui::addLast);
        List<String> events = new ArrayList<>();
        queue.add(() -> events.add("A"));
        queue.add(() -> events.add("B"));
        ui.addLast(() -> events.add("paint"));
        assertTrue(events.isEmpty());
        ui.removeFirst().run();
        assertEquals(Arrays.asList("A"), events);
        while (!ui.isEmpty()) ui.removeFirst().run();
        assertEquals(Arrays.asList("A", "paint", "B"), events);

        events.clear();
        queue.add(() -> events.add("old1"));
        queue.add(() -> events.add("old2"));
        ui.removeFirst().run();
        queue.cancel(); // document switch or pause before next queued key
        queue.add(() -> events.add("new"));
        while (!ui.isEmpty()) ui.removeFirst().run();
        assertEquals(Arrays.asList("old1", "new"), events);

        // Cancelled before its first tap, a whole paste is dropped.
        queue.add(() -> fail("stale input executed"));
        queue.add(() -> fail("stale input executed"));
        queue.cancel();
        while (!ui.isEmpty()) ui.removeFirst().run();
    }
}
