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
 *
 * One that has a file is kept there too while its file may not have everything: before a window of Android opens, when
 * it could not be saved, and without Auto Save each time the app is left or its window is made anew. Its file is left alone. The copy goes only when the file has it all, or another calculator is opened.
 */
public final class UnsavedState {
    /** Whether the calculator in the file was opened, or put there, by this run of the app. If not, it is the only copy of one that nobody has seen again. */
    private static boolean known;

    /** The open calculator has a file, and this copy may have more than that. */
    private static boolean ahead;

    /** The last save to the file failed, but there is a private copy of just that state. */
    static boolean keptInstead;

    private UnsavedState() {}

    static boolean isAhead() {
        return ahead;
    }

    static void isAhead(boolean copyIsAhead) {
        ahead = copyIsAhead;
    }

    private static android.content.SharedPreferences notes(Context context) {
        return context.getSharedPreferences("unsaved-" + Family.id(), Context.MODE_PRIVATE);
    }

    private static String text(byte[] content) {
        return content == null ? "" : android.util.Base64.encodeToString(content, android.util.Base64.NO_WRAP);
    }

    /** The copy was written: what it is, and whose. */
    static void noted(Context context, byte[] content, String name) {
        known = ahead = true;
        notes(context).edit().putString("content", text(content)).putString("name", name).putString("token", OpenCalculator.token())
                .remove("newer").remove("newerName").commit();
    }

    /** The open calculator is about to be written to its file. From then on the copy, if it is one of this calculator, must never come back. */
    static void isOlderThan(Context context, String name, byte[] content) {
        String token = OpenCalculator.token();
        if (token == null || !file(context).exists() || !token.equals(notes(context).getString("token", null))) return;
        notes(context).edit().putString("newer", text(content)).putString("newerName", name).commit();
    }

    /** The newest one counts: when the file, or the copy that a save cut short has left for it, is newer than this copy, this one goes. */
    static boolean dropOlder(Context context) {
        android.content.SharedPreferences notes = notes(context);
        String newer = notes.getString("newer", ""), name = notes.getString("newerName", "");
        if (newer.isEmpty() || name.isEmpty() || !file(context).exists()
                || !text(StateFile.digestOf(file(context))).equals(notes.getString("content", null))
                || !StateFile.useNewer(context, name, android.util.Base64.decode(newer, android.util.Base64.NO_WRAP))) return false;
        Settings settings = EmuApplication.getSettings();
        if (!name.equals(settings.getString("lastDocument", ""))) {
            settings.putString("lastDocument", name);
            if (!settings.saveApplicationSettingsNow()) return false;
        }
        ahead = false;
        return file(context).delete();
    }

    /** During Save As the calculator has no file: the old one is not to be written any more. */
    static void withoutName(Context context) {
        notes(context).edit().putString("name", "").commit();
    }

    private static String note(Context context, String key) {
        android.content.SharedPreferences notes = notes(context);
        return text(StateFile.digestOf(file(context))).equals(notes.getString("content", null)) ? notes.getString(key, "") : "";
    }

    /** "" for a calculator without a file of its own. */
    static String nameOf(Context context) {
        return note(context, "name");
    }

    static String tokenOf(Context context) {
        return note(context, "token");
    }

    /** After a save that was read back. */
    static void fileHasIt(Context context) {
        ahead = false;
        if (file(context).exists() && NativeLib.getCurrentFilename().equals(EmuApplication.getSettings().getString("lastDocument", "")))
            discardWhenNoted(context);
    }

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

    /** In onPause, and for a new calculator at once. The older copy is there until the new one is complete. False: there is no new one. */
    public static boolean keep(Context context) {
        // No calculator: it may only have failed to open, so what was kept stays.
        if (!NativeLib.isDocumentAvailable()) return true;
        String name = NativeLib.getCurrentFilename();
        if (name != null && !name.isEmpty() && EmuApplication.getSettings().getBoolean("settings_autosave", true)) {
            // The next start must know the file, else the copy is all it can open.
            if (!ahead && file(context).exists() && name.equals(EmuApplication.getSettings().getString("lastDocument", "")))
                discardWhenNoted(context);
            return true;
        }
        // Without Auto Save only the user writes the file: the next start opens the copy, with the name of the file.
        if (NativeLib.keepState(file(context).getAbsolutePath())) return true;
        Log.w("UnsavedState", "Could not keep the unsaved calculator");
        return false;
    }

    /**
     * Another calculator has taken its place, or it now has a file of its own, and the settings say which.
     * They go to the disk first: an app that is killed in front never gets to onPause, and with the copy
     * gone and the file not noted the next start would show a new calculator.
     */
    public static void discardWhenNoted(Context context) {
        if (ahead && NativeLib.isDocumentAvailable()) return;
        if (!EmuApplication.getSettings().saveApplicationSettingsNow()) {
            Log.w("UnsavedState", "Could not write the settings, the copy stays");
            return;
        }
        if (known) discard(context);
        else if (!makeRoom(context)) Log.w("UnsavedState", "The old copy stays");
        if (Family.is48()) CardFile.discardOthers();
    }

    /** Removes the copy, whatever else there is. */
    static void discard(Context context) {
        File file = file(context);
        if (file.exists() && !file.delete()) Log.w("UnsavedState", "Could not remove the old copy");
    }
}
