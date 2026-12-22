// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import android.content.Intent;

/**
 * The request a calculator's activity acts on when it is created: open this file, a new calculator of this
 * model, this home-screen shortcut. Android hands an activity the intent of its first start again every time
 * it creates the activity anew (the theme changed to dark, a keyboard was connected, the process was stopped
 * in the background and the user came back) and when it is started again from the recent apps. That request
 * was carried out the first time; then the activity opens the calculator that was open last.
 */
public final class LaunchIntent {
    private LaunchIntent() {
    }

    /** The intent to act on, or null when it was carried out before. */
    public static Intent toCarryOut(Intent intent, boolean restored) {
        return intent == null || carriedOut(restored, intent.getFlags()) ? null : intent;
    }

    static boolean carriedOut(boolean restored, int flags) {
        return restored || (flags & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) != 0;
    }
}
