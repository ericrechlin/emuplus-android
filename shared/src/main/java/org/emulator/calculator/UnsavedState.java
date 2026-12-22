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
    private UnsavedState() {}

    public static File file(Context context) {
        return new File(context.getNoBackupFilesDir(), "unsaved-" + Family.id() + ".state");
    }

    public static boolean isFile(Context context, String url) {
        return file(context).getAbsolutePath().equals(url);
    }

    /** In onPause. */
    public static void keep(Context context) {
        // No calculator: it may only have failed to open, so what was kept stays.
        if (!NativeLib.isDocumentAvailable()) return;
        String name = NativeLib.getCurrentFilename();
        if (name != null && !name.isEmpty()) discard(context);
        else if (!NativeLib.keepUnsavedState(file(context).getAbsolutePath()))
            Log.w("UnsavedState", "Could not keep the unsaved calculator");
    }

    /** Another calculator has taken its place, or it now has a file of its own. */
    public static void discard(Context context) {
        File file = file(context);
        if (file.exists() && !file.delete()) Log.w("UnsavedState", "Could not remove the old copy");
    }
}
