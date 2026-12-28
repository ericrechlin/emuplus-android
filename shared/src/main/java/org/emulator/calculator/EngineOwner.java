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
    private static PreviousCalculator previous;
    private static String script, folder;       // of the engine that was stopped last

    private EngineOwner() {
    }

    /** Before NativeLib.start. The activity that had the engine has saved its calculator in onPause. */
    public static void claim(Activity activity, PreviousCalculator calculator) {
        if (owner != null) release(owner);
        owner = activity;
        previous = calculator;
    }

    public static boolean isOwner(Activity activity) {
        return owner == activity;
    }

    /**
     * The calculator stays in the engine when it stops, but the next start clears the name of its faceplate, without
     * which a copy of it could not be opened.
     */
    static void nameFaceplateAgain() {
        String now = NativeLib.getCurrentKml();
        if (script == null || now != null && !now.isEmpty()) return;
        if (Family.is42()) NativeLib.setKmlLocation(script, folder);
        else NativeLib.setCurrentKml(script);
    }

    /** A new activity shows the calculator that is still in the engine. False: there is none. */
    public static boolean showFaceplateAgain() {
        if (!NativeLib.isDocumentAvailable() || script == null) return false;
        nameFaceplateAgain();
        if (!Family.is42()) NativeLib.setEmuDirectory(folder);
        return NativeLib.showOpenCalculator();
    }

    static Activity owner() {
        return owner;
    }

    /** A new owner can arrive before onDestroy. Cancel the old Open before reusing the engine or its files. */
    public static void release(Activity activity) {
        if (owner != activity) return;
        previous.cancelOpen();
        previous = null;
        owner = null;
        script = NativeLib.getCurrentKml();
        folder = NativeLib.getEmuDirectory();
        NativeLib.stop();
    }
}
