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
                assertTrue(i < 1000);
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
            assertEquals(wasOn ? "+f+ON-ON-f+ON-ONfailed" : "failed", cycle.events.toString());
        }
    }

    /** Every press of OFF gets its time, the last one 20 seconds, before Save gives up. */
    @Test public void aSlowCalculatorIsWaitedFor() {
        for (int slow : new int[]{3000, 11000, 27000}) {
            final int[] now = {0};
            Cycle cycle = new Cycle() {
                @Override void later(int ms, Runnable action) {
                    super.later(ms, action);
                    now[0] += ms;
                    if (now[0] >= slow) state = 1;
                    if (now[0] >= slow + 19000) state = PortPowerCycle.ASLEEP;
                }
            };
            cycle.start(true);
            cycle.drain();
            assertTrue(slow + " ms: " + cycle.events, cycle.events.toString().endsWith("change+ON-ONsaved"));
        }
    }

    /** A timer can wake the HP-71B between the look at it and the change: the change waits for the next sleep. */
    @Test public void aRefusedChangeIsTriedAgain() {
        Cycle cycle = new Cycle() {
            int refused = 2;
            @Override boolean changeWhileAsleep() { return --refused < 0 && super.changeWhileAsleep(); }
        };
        cycle.start(true);
        cycle.state = PortPowerCycle.ASLEEP;
        cycle.drain();
        assertEquals("+f+ON-ON-fchange+ON-ONsaved", cycle.events.toString());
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
