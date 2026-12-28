// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.util.Log;

import java.io.File;
import java.io.FileNotFoundException;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * Emu28+, 42+, 48+: may this file be opened? The engines open a file only for reading and writing. One that another app
 * hands out for reading alone, as mail and chat do, is copied to a private file and opened from there, as a calculator
 * that has no file of its own yet. Asked before the open calculator is closed; what cannot be opened gets one message.
 */
public final class OpenableFile {
    private OpenableFile() {}

    private static File copy(Context context) {
        return new File(context.getNoBackupFilesDir(), "read-only-" + Family.id() + ".state");
    }

    /** The address to open: this one, or that of the copy; null: it cannot be opened, and the user has been told. */
    public static String of(Activity activity, String url) {
        // The app's own files have a path. A file whose last save was interrupted opens from the copy made before it.
        if (!url.startsWith("content://") || NativeLib.hasStateFileRecovery(url)) return url;
        Uri uri = Uri.parse(url);
        // For reading first: a provider may make a file that is not there when it is asked to write.
        if (!canBeRead(activity, url)) return null;
        try (ParcelFileDescriptor file = activity.getContentResolver().openFileDescriptor(uri, "rw")) {
            if (file != null) return url;
        } catch (IOException | RuntimeException e) {
            Log.w("OpenableFile", "Only for reading", e);
        }
        File copy = copy(activity);
        try (InputStream in = activity.getContentResolver().openInputStream(uri); OutputStream out = new FileOutputStream(copy)) {
            if (in == null) throw new FileNotFoundException(url);
            byte[] buffer = new byte[65536];
            for (int n; (n = in.read(buffer)) > 0; ) out.write(buffer, 0, n);
        } catch (IOException | RuntimeException e) {
            Log.w("OpenableFile", "Could not copy the file", e);
            message(activity, R.string.message_open_copy_failed);
            return null;
        }
        return copy.getAbsolutePath();
    }

    /** False: it cannot even be read, and the user has been told. Emu71+ opens one that may only be read under its name. */
    public static boolean canBeRead(Activity activity, String url) {
        if (!url.startsWith("content://") || NativeLib.hasStateFileRecovery(url)) return true;
        try (ParcelFileDescriptor file = activity.getContentResolver().openFileDescriptor(Uri.parse(url), "r")) {
            if (file == null) throw new FileNotFoundException(url);
            return true;
        } catch (IOException | RuntimeException e) {
            tell(activity, e);
            return false;
        }
    }

    public static boolean isCopy(Context context, String url) {
        return copy(context).getAbsolutePath().equals(url);
    }

    static void cancelCopy(Context context, String url) {
        if (isCopy(context, url) && !copy(context).delete()) Log.w("OpenableFile", "Could not remove the unused copy");
    }

    /** A file is open. If it was the copy: it is kept as a calculator that was never saved is, and the user is told. */
    public static void opened(Activity activity, String url) {
        if (!isCopy(activity, url)) return;
        UnsavedState.keep(activity);
        if (!copy(activity).delete()) Log.w("OpenableFile", "Could not remove the copy");
        message(activity, R.string.message_open_read_only);
    }

    /** Why a file could not even be read. */
    static void tell(Activity activity, Exception why) {
        Log.w("OpenableFile", "Could not read the file", why);
        message(activity, why instanceof SecurityException ? R.string.message_open_not_allowed : R.string.message_open_unreadable);
    }

    private static void message(Activity activity, int text) {
        new AlertDialog.Builder(activity).setMessage(text).setPositiveButton(android.R.string.ok, null).show();
    }
}
