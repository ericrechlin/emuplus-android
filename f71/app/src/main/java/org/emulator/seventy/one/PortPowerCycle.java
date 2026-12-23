package org.emulator.seventy.one;

/** Firmware power sequence for a running HP-71B. All callbacks run on the UI thread. */
abstract class PortPowerCycle {
    static final int ON = 0, ASLEEP = 2;
    // Keys of the HP-71B itself, [f] and [ON], as KML scripts name them (OutIn 0 2, OutIn 0 32769). Keys of a PC
    // keyboard would not do: each KML script gives them a meaning of its own.
    static final int F = 2, ATTN = 32769;
    // How long the HP-71B may take, in ms: until its display goes off, for each press of OFF, and then until it sleeps.
    static final int[] DISPLAY_OFF = {4000, 4000, 20000};
    static final int SLEEP = 20000;
    private boolean fDown, attnDown;

    abstract int offState();
    abstract void key(int code, boolean down);
    abstract void later(int ms, Runnable action);
    abstract boolean changeWhileAsleep();
    abstract void finish(boolean changed);

    // The old modules must already be mounted and the CPU running.
    void start(boolean wasOn) {
        if (wasOn) turnOff(1);
        else waitForSleep(SLEEP, false);
    }

    private void shiftF(boolean down) {
        fDown = down;
        key(F, down);
    }

    private void attn(boolean down) {
        attnDown = down;
        key(ATTN, down);
    }

    private void turnOff(int attempt) {
        shiftF(true);
        later(80, () -> pressAttn(() -> waitForDisplay(attempt, DISPLAY_OFF[attempt - 1])));
    }

    private void pressAttn(Runnable next) {
        attn(true);
        later(80, () -> {
            attn(false);
            later(40, () -> {
                if (fDown) {
                    shiftF(false);
                    later(40, next);
                } else next.run();
            });
        });
    }

    private void waitForDisplay(int attempt, int remaining) {
        if (offState() != ON) waitForSleep(SLEEP, true);
        else if (remaining > 0) later(50, () -> waitForDisplay(attempt, remaining - 50));
        // ATTN ends a busy HP-IL wait so the firmware can accept [f]OFF.
        else if (attempt < DISPLAY_OFF.length) pressAttn(() -> turnOff(attempt + 1));
        else finish(false);
    }

    private void waitForSleep(int remaining, boolean wake) {
        // changeWhileAsleep() refuses when a timer woke the HP-71B just then: wait until it sleeps again.
        boolean changed = offState() == ASLEEP && changeWhileAsleep();
        if (!changed && remaining > 0) later(50, () -> waitForSleep(remaining - 50, wake));
        else if (wake) pressAttn(() -> finish(changed)); // ON again, with the new modules or as it was
        else finish(changed);
    }

    void releaseKeys() {
        if (attnDown) attn(false);
        if (fDown) shiftF(false);
    }
}
