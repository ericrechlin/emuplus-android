// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import android.app.Activity;
import android.app.AlertDialog;

/**
 * A save went through, but the file does not show it: its provider takes a while, or another app has put the old file there
 * again. Until it does, the open calculator is the only one with everything, so Close, New and Open ask first.
 */
public final class NotSeen {
    private NotSeen() {}

    /**
     * @param next lets the calculator go
     * @param again saves once more and comes back here; null: only looks again
     */
    public static void before(Activity activity, KeptCalculator.Screen screen, Runnable next, Runnable again) {
        if (!NativeLib.isDocumentAvailable() || !NativeLib.isSaveNotSeen()) {
            next.run();
            return;
        }
        String url = NativeLib.getCurrentFilename(), name = Utils.getFileName(activity, url);
        new AlertDialog.Builder(activity)
                .setMessage(activity.getString(R.string.message_not_seen, name == null || name.isEmpty() ? url : name))
                .setPositiveButton(R.string.message_not_seen_again, OpenCalculator.only(activity, (dialog, which) -> {
                    if (again != null) again.run();
                    else before(activity, screen, next, null);
                }))
                .setNeutralButton(R.string.message_file_changed_save_as, OpenCalculator.only(activity, (dialog, which) -> screen.saveCalculatorAs()))
                .setNegativeButton(R.string.message_not_seen_go_on, OpenCalculator.only(activity, (dialog, which) -> next.run()))
                .show();
    }
}
