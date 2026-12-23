package org.emulator.seventy.one;

import org.junit.Test;

import static org.junit.Assert.*;

public class PortPowerCycleTest {
    private static class Cycle extends PortPowerCycle {
        final StringBuilder events = new StringBuilder();
        Runnable pending;
        int state;
        @Override int offState() { return state; }
        @Override void key(int code, boolean down) { events.append(down ? "+" : "-").append(code == F ? "f" : code == ATTN ? "ON" : "?"); }
        @Override void later(int ms, Runnable action) { assertNull(pending); pending = action; }
        @Override boolean changeWhileAsleep() { events.append("change"); return true; }
        @Override void finish(boolean changed) { events.append(changed ? "saved" : "failed"); }

        void drain() {
            for (int i = 0; pending != null; i++) {
                assertTrue(i < 400);
                Runnable action = pending;
                pending = null;
                action.run();
            }
        }
    }

    @Test public void darkDisplayDoesNotAuthorizeAModuleChange() {
        for (boolean wasOn : new boolean[]{false, true}) {
            Cycle cycle = new Cycle();
            cycle.state = wasOn ? PortPowerCycle.ON : 1;
            cycle.start(wasOn);
            cycle.state = 1; // firmware never reaches SHUTDN
            cycle.drain();
            assertEquals(wasOn ? "+f+ON-ON-ffailed" : "failed", cycle.events.toString());
        }
    }

    @Test public void closingDuringOffReleasesEachKeyOnce() {
        Cycle cycle = new Cycle();
        cycle.start(true);
        Runnable next = cycle.pending;
        cycle.pending = null;
        next.run();
        cycle.pending = null; // dialog cancels the handler
        cycle.releaseKeys();
        cycle.releaseKeys();
        assertEquals("+f+ON-ON-f", cycle.events.toString());
    }

    @Test public void onlyWakeACalculatorWeSwitchedOff() {
        for (boolean wasOn : new boolean[]{false, true}) {
            Cycle cycle = new Cycle();
            cycle.state = wasOn ? PortPowerCycle.ON : 1;
            cycle.start(wasOn);
            cycle.state = PortPowerCycle.ASLEEP;
            cycle.drain();
            assertEquals(wasOn ? "+f+ON-ON-fchange+ON-ONsaved" : "changesaved", cycle.events.toString());
        }
    }
}
