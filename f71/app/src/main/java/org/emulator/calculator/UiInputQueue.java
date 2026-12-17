package org.emulator.calculator;

import java.util.ArrayDeque;

/** UI-thread-only IME queue: one native key tap per event-loop turn. */
final class UiInputQueue {
    interface Scheduler { void post(Runnable action); }
    private final Scheduler scheduler;
    private final ArrayDeque<Runnable> pending = new ArrayDeque<>();
    private long generation;
    private boolean scheduled;

    UiInputQueue(Scheduler scheduler) { this.scheduler = scheduler; }

    void add(Runnable action) {
        pending.addLast(action);
        schedule();
    }

    void cancel() {
        generation++;
        pending.clear();
        scheduled = false;
    }

    private void schedule() {
        if (scheduled || pending.isEmpty()) return;
        scheduled = true;
        final long expected = generation;
        scheduler.post(() -> {
            if (expected != generation) return;
            scheduled = false;
            Runnable action = pending.pollFirst();
            try {
                if (action != null) action.run();
            } finally {
                schedule();
            }
        });
    }
}
