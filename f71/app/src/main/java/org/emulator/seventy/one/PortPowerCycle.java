package org.emulator.seventy.one;

/** Firmware power sequence for a running HP-71B. All callbacks run on the UI thread. */
abstract class PortPowerCycle {
    static final int ON = 0, ASLEEP = 2;
    private static final int SHIFT = 16, ATTN = 27;
    private boolean shiftDown, attnDown;

    abstract int offState();
    abstract void key(int code, boolean down);
    abstract void later(int ms, Runnable action);
    abstract boolean changeWhileAsleep();
    abstract void finish(boolean changed);

    // The old modules must already be mounted and the CPU running.
    void start(boolean wasOn) {
        if (wasOn) turnOff(1);
        else waitForSleep(2000, false);
    }

    private void shift(boolean down) {
        shiftDown = down;
        key(SHIFT, down);
    }

    private void attn(boolean down) {
        attnDown = down;
        key(ATTN, down);
    }

    private void turnOff(int attempt) {
        shift(true);
        later(80, () -> pressAttn(() -> waitForDisplay(attempt, 4000)));
    }

    private void pressAttn(Runnable next) {
        attn(true);
        later(80, () -> {
            attn(false);
            later(40, () -> {
                if (shiftDown) {
                    shift(false);
                    later(40, next);
                } else next.run();
            });
        });
    }

    private void waitForDisplay(int attempt, int remaining) {
        if (offState() != ON) waitForSleep(2000, true);
        else if (remaining > 0) later(50, () -> waitForDisplay(attempt, remaining - 50));
        // ATTN ends a busy HP-IL wait so the firmware can accept [f]OFF.
        else if (attempt < 3) pressAttn(() -> turnOff(attempt + 1));
        else finish(false);
    }

    private void waitForSleep(int remaining, boolean wake) {
        if (offState() == ASLEEP) {
            boolean changed = changeWhileAsleep();
            if (changed && wake) pressAttn(() -> finish(true)); // ON with the new modules
            else finish(changed);
        } else if (remaining > 0) later(50, () -> waitForSleep(remaining - 50, wake));
        else finish(false);
    }

    void releaseKeys() {
        if (attnDown) attn(false);
        if (shiftDown) shift(false);
    }
}
