// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import java.util.ArrayDeque;
import java.util.Collection;
import java.util.Collections;
import java.util.HashSet;
import java.util.Set;

/**
 * Emu71+: what is typed, in the order it was typed: the changes of a hardware keyboard (a key goes down, a key comes
 * up) and the text of a soft keyboard (one key tap at a time).
 *
 * After a change of a hardware key the queue waits until the ROM has taken it. Without that a key could come up
 * again before the ROM's key scan had seen it, and was lost, when the calculator got little time from a busy device.
 * The UI thread is not held for this: the queue looks again a few milliseconds later. When the ROM does not look at
 * a press (the calculator is off, or busy with something else), nothing waits for the next two seconds, so that the
 * waits of many keys do not add up. A key that is pressed again waits longer for its own release: while the ROM
 * still has it as down, it would not see that it went down once more. A ROM that is slow, but on its way to the
 * key scan, is waited for longer.
 * UI thread only.
 */
final class KeyInputQueue {
    interface Scheduler { void post(Runnable action, long delay); }
    interface Clock { long now(); }
    interface Condition { boolean get(); }

    static final long PRESS_WAIT = 750;    // ms at most
    static final long RELEASE_WAIT = 250;  // the ROM often does not look at a key that comes up
    static final long SCAN_WAIT = 2000;    // for either, while the ROM is on its way to the key scan
    static final long DEAF = 2000;         // no waits so long after a press the ROM did not take
    private static final long POLL = 5;

    private enum Kind { PRESS, RELEASE, TEXT }

    private static final class Input {
        final Kind kind;
        final Collection<?> keys;
        final Runnable action;
        Input(Kind kind, Collection<?> keys, Runnable action) { this.kind = kind; this.keys = keys; this.action = action; }
    }

    private final Scheduler scheduler;
    private final Clock clock;
    private final Condition taken, scanning, starting;
    private final ArrayDeque<Input> pending = new ArrayDeque<>();
    private Kind last = Kind.TEXT; // what was done last; a tap of a soft keyboard does its own waiting
    private long since;            // the time of that
    private final Set<Object> unseen = new HashSet<>(); // keys let go since the ROM last had the keyboard as it is
    private long deafUntil;
    private boolean scheduled;
    private long generation;

    /** @param starting a new calculator is not ready yet: its ROM takes no key, so nothing is done until it is */
    KeyInputQueue(Scheduler scheduler, Clock clock, Condition taken, Condition scanning, Condition starting) {
        this.scheduler = scheduler;
        this.clock = clock;
        this.taken = taken;
        this.scanning = scanning;
        this.starting = starting;
    }

    /** A key of a connected keyboard or of the faceplate goes down: at once if nothing is before it. */
    void press(Object key, Runnable action) { add(Kind.PRESS, Collections.singleton(key), action); }

    /** It comes up: at once if nothing is before it. */
    void release(Object key, Runnable action) { release(Collections.singleton(key), action); }

    /** Several keys come up at once. */
    void release(Collection<?> keys, Runnable action) { add(Kind.RELEASE, keys, action); }

    private void add(Kind kind, Collection<?> keys, Runnable action) {
        pending.addLast(new Input(kind, keys, action));
        if (!scheduled) next();
    }

    /** One key tap of a soft keyboard: never at once, a long text must let the UI thread go between its keys. */
    void text(Runnable action) {
        pending.addLast(new Input(Kind.TEXT, Collections.emptySet(), action));
        if (!scheduled) schedule(0);
    }

    /** Drops the text that waits; the hardware keys stay, or one that is down would not come up. */
    void cancelText() {
        for (java.util.Iterator<Input> i = pending.iterator(); i.hasNext(); )
            if (i.next().kind == Kind.TEXT) i.remove();
    }

    void cancel() {
        generation++;
        pending.clear();
        unseen.clear();
        last = Kind.TEXT;
        scheduled = false;
    }

    /** The ROM may still have to take what was done last. */
    private boolean mustWait(Input next) {
        if (starting.get()) return true;
        if (last == Kind.TEXT || taken.get()) {
            unseen.clear();
            return false;
        }
        long now = clock.now();
        if (scanning.get()) return now - since < SCAN_WAIT;
        if (now < deafUntil) return false;
        boolean again = next.kind == Kind.PRESS && !Collections.disjoint(next.keys, unseen);
        if (now - since < (last == Kind.PRESS || again ? PRESS_WAIT : RELEASE_WAIT)) return true;
        if (last == Kind.PRESS) deafUntil = now + DEAF;
        return false;
    }

    private void next() {
        if (pending.isEmpty()) return;
        if (mustWait(pending.peekFirst())) {
            schedule(POLL);
            return;
        }
        Input input = pending.pollFirst();
        long before = generation;
        try {
            input.action.run();
        } finally {
            if (before == generation) {             // else cancelled meanwhile
                last = input.kind;
                if (last == Kind.RELEASE) unseen.addAll(input.keys);
                since = clock.now();
                if (!pending.isEmpty()) schedule(0);
            }
        }
    }

    private void schedule(long delay) {
        scheduled = true;
        final long expected = generation;
        scheduler.post(() -> {
            if (expected != generation) return;
            scheduled = false;
            next();
        }, delay);
    }
}
