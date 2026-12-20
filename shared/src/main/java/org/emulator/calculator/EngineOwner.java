// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import android.app.Activity;

/**
 * The emulator engine is one per process, and belongs to the activity that started it last. A calculator that
 * is closed and opened again at once gets its new activity before the old one is destroyed: the old engine
 * has to stop before the new one starts, and the old activity must not stop the new one. Main thread only.
 */
public final class EngineOwner {
    private static Activity owner;

    private EngineOwner() {
    }

    /** Before NativeLib.start. The activity that had the engine has saved its calculator in onPause. */
    public static void claim(Activity activity) {
        if (owner != null) NativeLib.stop();
        owner = activity;
    }

    public static boolean isOwner(Activity activity) {
        return owner == activity;
    }

    /** In onDestroy: stops the engine, if it still belongs to this activity. */
    public static void release(Activity activity) {
        if (owner != activity) return;
        owner = null;
        NativeLib.stop();
    }
}
