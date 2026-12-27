// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import android.app.Activity;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.util.Log;

import java.util.ArrayDeque;

/**
 * Paste Stack on the Emu28+, Emu42+ and Emu48+. The engine takes an object only while the calculator rests, and gives up
 * after 1.5 s. On a slow phone a calculator that is starting or still works on the last key needs longer. The paste waits
 * for it here, without holding up the screen and the keys, and the user is told when it could not be done.
 * Main thread only.
 */
public final class StackPaste {
    private static final long LIMIT = 10000;
    private static final int STEP = 20;

    private static final class Paste {
        final String text, calculator = OpenCalculator.token();
        final long until = SystemClock.uptimeMillis() + LIMIT;

        Paste(String text) { this.text = text; }
    }

    private static final ArrayDeque<Paste> waiting = new ArrayDeque<>();
    private static final Handler main = new Handler(Looper.getMainLooper());
    private static Activity activity;
    private static int refused;

    private StackPaste() {}

    /** The text is the one of this moment: the clipboard can change, and Android hides it from an app in the background. */
    public static void paste(Activity from, String text) {
        if (from != activity) cancel();
        activity = from;
        waiting.add(new Paste(text));
        if (waiting.size() == 1) next();
    }

    private static void next() {
        while (!waiting.isEmpty()) {
            Paste paste = waiting.peek();
            if (!paste.calculator.equals(OpenCalculator.token()) || SystemClock.uptimeMillis() > paste.until) {
                refuse();
            } else if (NativeLib.isResting()) {
                waiting.remove();
                NativeLib.pasteStack(paste.text);
            } else {
                main.postDelayed(StackPaste::next, STEP);
                return;
            }
        }
    }

    private static void refuse() {
        waiting.remove();
        refused++;
        Log.i("StackPaste", "Not pasted, the calculator is busy");
        Utils.showAlert(activity, activity.getString(R.string.message_not_pasted), true);
    }

    /** In onPause, before the calculator is saved: a paste that comes later would not be in the file. */
    public static void cancel() {
        main.removeCallbacksAndMessages(null);
        while (!waiting.isEmpty()) refuse();
        activity = null;
    }

    static boolean isWaiting() { return !waiting.isEmpty(); }

    /** How often the user was told that nothing was pasted. */
    static int refused() { return refused; }
}
