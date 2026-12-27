// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.DialogInterface;
import android.os.Bundle;

import java.util.UUID;

/**
 * Each calculator that is opened has a token of its own. A question or a window of Android is answered later, perhaps in
 * a new run of the app, and another calculator may be open by then. The answer only counts for the calculator it was
 * asked for. The token is noted with the private copy and with the state file, so that a calculator that comes back from
 * one of them has it again. Main thread only.
 */
public final class OpenCalculator {
    private static final String KEY = "asked-for-calculator-";
    private static String token = "";

    private OpenCalculator() {}

    /** Null when no calculator is open. */
    static String token() {
        return NativeLib.isDocumentAvailable() ? token : null;
    }

    /** Another calculator is open now, or null: a new one. */
    static void is(String known) {
        token = known == null || known.isEmpty() ? UUID.randomUUID().toString() : known;
    }

    private static boolean isStill(String asked) {
        String now = token();
        return now == null ? asked == null : now.equals(asked);
    }

    private static void tell(Activity activity) {
        if (!activity.isFinishing() && !activity.isDestroyed())
            new AlertDialog.Builder(activity).setMessage(R.string.message_another_calculator).setPositiveButton(android.R.string.ok, null).show();
    }

    /** The answer to a question about the calculator that is open now. */
    public static DialogInterface.OnClickListener only(Activity activity, DialogInterface.OnClickListener answer) {
        String asked = token();
        return (dialog, which) -> {
            if (isStill(asked)) answer.onClick(dialog, which);
            else tell(activity);
        };
    }

    /** A running calculator can change even without a key press. Restoring replaces it without saving. */
    public static void confirmRestore(Activity activity, Runnable restore) {
        if (!NativeLib.isDocumentAvailable() || !NativeLib.isBackup()) return;
        new AlertDialog.Builder(activity)
                .setMessage(R.string.message_restore_backup)
                .setNegativeButton(android.R.string.cancel, null)
                .setPositiveButton(R.string.nav_restore_backup, only(activity, (dialog, which) -> restore.run()))
                .show();
    }

    /** @param about false: the answer is not about the open calculator, as in the list for a new one */
    public static DialogInterface.OnClickListener only(Activity activity, boolean about, DialogInterface.OnClickListener answer) {
        return about ? only(activity, answer) : answer;
    }

    /** What the windows of Android were opened for that this activity waits for. */
    public static final class Requests {
        private final Bundle tokens = new Bundle();

        /** In startActivityForResult(). Android may end the app while its window is open, so the calculator is kept first. */
        public void begin(Activity activity, int request, boolean keep) {
            if (request < 0) return;
            tokens.putString(KEY + request, token());
            if (keep && NativeLib.isDocumentAvailable() && !NativeLib.keepState(UnsavedState.file(activity).getAbsolutePath()))
                android.util.Log.w("OpenCalculator", "No copy of the calculator");
        }

        public void save(Bundle state) {
            state.putBundle(KEY, tokens);
        }

        public void restore(Bundle state) {
            Bundle saved = state == null ? null : state.getBundle(KEY);
            if (saved != null) tokens.putAll(saved);
        }

        /**
         * Is this the answer for a calculator that is not open any more? Then it counts as Cancel, and the user is told.
         * @param opens the answer brings a calculator, so none has to be open
         */
        public boolean isTooLate(Activity activity, int request, int result, boolean opens) {
            String key = KEY + request;
            if (!tokens.containsKey(key)) return false;
            String asked = tokens.getString(key);
            tokens.remove(key);
            if (isStill(asked) || opens && token() == null) return false;
            if (result == Activity.RESULT_OK) tell(activity);
            return true;
        }
    }
}
