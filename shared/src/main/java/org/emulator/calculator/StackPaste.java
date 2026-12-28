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
            if (!paste.calculator.equals(OpenCalculator.token())) {
                waiting.remove();
                refuse(R.string.message_paste_other_calculator);
            } else if (SystemClock.uptimeMillis() > paste.until) {
                waiting.remove();
                refuse(R.string.message_not_pasted);
            } else if (NativeLib.isResting()) {
                waiting.remove();
                int made = NativeLib.pasteStack(paste.text);
                // as while a new HP 48 asks "Try To Recover Memory?", when it has no stack yet, or without free memory
                if (made == 0) refuse(R.string.message_paste_failed);
                else if (made == NativeLib.NO_ROOM) refuse(R.string.message_no_room);
                else if (made < 0) refused++;
            } else {
                main.postDelayed(StackPaste::next, STEP);
                return;
            }
        }
    }

    private static void refuse(int why) {
        refused++;
        Log.i("StackPaste", activity.getString(why));
        Utils.showAlert(activity, activity.getString(why), true);
    }

    /**
     * Another calculator takes the place of this one: opened, new or from the backup. The token does not tell in every case:
     * a restored backup and a file that is opened once more keep theirs.
     */
    static void calculatorIsReplaced() {
        if (waiting.isEmpty()) return;
        main.removeCallbacksAndMessages(null);
        while (waiting.poll() != null) refuse(R.string.message_paste_other_calculator);
    }

    /** In onPause, before the calculator is saved: a paste that comes later would not be in the file. */
    public static void cancel() {
        main.removeCallbacksAndMessages(null);
        while (waiting.poll() != null) refuse(R.string.message_not_pasted);
        activity = null;
    }

    static boolean isWaiting() { return !waiting.isEmpty(); }

    /** How often the user was told that nothing was pasted. */
    static int refused() { return refused; }
}
