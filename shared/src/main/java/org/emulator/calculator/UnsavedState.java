// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.


package org.emulator.calculator;

import android.content.Context;
import android.util.Log;

import java.io.File;

/**
 * A calculator that was never saved to a file has nothing to be autosaved to. Each time the app
 * goes to the background its state is written to a private file, and the next start opens that
 * file again, still without a name, so Android killing the app loses nothing.
 */
public final class UnsavedState {
    /** Whether the calculator in the file was opened, or put there, by this run of the app. If not, it is the only copy of one that nobody has seen again. */
    private static boolean known;

    private UnsavedState() {}

    static void known(boolean isKnown) {
        known = isKnown;
    }

    /** Before another calculator takes the place. False: it must not. */
    static boolean makeRoom(Context context) {
        File file = file(context);
        return known || !file.exists() || KeptCalculator.setAside(context, file);
    }

    public static File file(Context context) {
        return new File(context.getNoBackupFilesDir(), "unsaved-" + Family.id() + ".state");
    }

    public static boolean isFile(Context context, String url) {
        return file(context).getAbsolutePath().equals(url);
    }

    /** In onPause, and for a new calculator at once. The older copy is there until the new one is complete. */
    public static void keep(Context context) {
        // No calculator: it may only have failed to open, so what was kept stays.
        if (!NativeLib.isDocumentAvailable()) return;
        String name = NativeLib.getCurrentFilename();
        if (name != null && !name.isEmpty()) {
            // The next start must know the file, else the copy is all it can open.
            if (file(context).exists() && name.equals(EmuApplication.getSettings().getString("lastDocument", "")))
                discardWhenNoted(context);
        }
        else if (!NativeLib.keepState(file(context).getAbsolutePath()))
            Log.w("UnsavedState", "Could not keep the unsaved calculator");
    }

    /**
     * Another calculator has taken its place, or it now has a file of its own, and the settings say which.
     * They go to the disk first: an app that is killed in front never gets to onPause, and with the copy
     * gone and the file not noted the next start would show a new calculator.
     */
    public static void discardWhenNoted(Context context) {
        if (!EmuApplication.getSettings().saveApplicationSettingsNow()) {
            Log.w("UnsavedState", "Could not write the settings, the copy stays");
            return;
        }
        if (known) discard(context);
        else if (!makeRoom(context)) Log.w("UnsavedState", "The old copy stays");
    }

    /** Removes the copy, whatever else there is. */
    static void discard(Context context) {
        File file = file(context);
        if (file.exists() && !file.delete()) Log.w("UnsavedState", "Could not remove the old copy");
    }
}
