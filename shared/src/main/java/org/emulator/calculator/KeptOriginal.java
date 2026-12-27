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

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.system.ErrnoException;
import android.util.Base64;
import android.util.Log;

import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;

/**
 * HP-28C: the state file as it was, when an earlier version left part of the memory in the wrong place. This version
 * cannot put that right, and its next save would write over the file. The
 * copy is made while the file is being opened, before the calculator runs; without it the file is not opened. It stays in
 * the app under a name of its own, and the message offers to save it as a file.
 */
public final class KeptOriginal {
    private static final String TAG = "KeptOriginal";

    private static AlertDialog box;
    private static Activity boxOwner;

    private static boolean keptNow;             // an original, in this run of the app

    private KeptOriginal() {}

    private static SharedPreferences saves(Context context) {
        return context.getSharedPreferences("originals", Context.MODE_PRIVATE);
    }

    /** What the app wrote itself after an original was kept is none, even when it still looks like one. */
    static void savedHere(Context context, String name, byte[] content) {
        if (content != null && (keptNow || saves(context).contains(name)))
            saves(context).edit().putString(name, Base64.encodeToString(content, Base64.NO_WRAP)).apply();
    }

    static File directory(Context context) {
        return new File(context.getFilesDir(), "originals");
    }

    /** Holds the name of the original until the user has answered the message, whatever happens to the app before. */
    private static File mark(Context context) {
        return new File(directory(context), ".untold");
    }

    /**
     * Copies the file that is being opened.
     * @param path what is read: the file itself or a private copy of it
     * @param name the file the user knows, or the private place of a calculator without a file
     * @return whether the original is there now, by this call or an earlier one
     */
    static boolean keep(Context context, String path, String name) {
        try (InputStream in = open(context, path)) {
            if (Base64.encodeToString(StateFile.digest(in), Base64.NO_WRAP).equals(saves(context).getString(name, null))) return true;
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "Could not read the file", e);
        }
        File directory = directory(context), staged = new File(directory, ".new");
        File notice = new File(directory, ".notice");
        try {
            if (!directory.isDirectory() && !directory.mkdirs()) throw new IOException("No directory");
            try (InputStream in = open(context, path); FileOutputStream out = new FileOutputStream(staged)) {
                copy(in, out);
                out.getFD().sync();
            }
            for (int n = 1; ; n++) {
                File kept = new File(directory, keptName(context, name, n));
                if (kept.exists()) {
                    if (isSame(kept, staged)) return true;      // opened before; an unanswered message is told again
                    continue;
                }
                try (FileOutputStream out = new FileOutputStream(notice)) {
                    out.write(kept.getName().getBytes(StandardCharsets.UTF_8));
                    out.getFD().sync();
                }
                // A copy without a notice would never be offered to the user.
                if (!notice.renameTo(mark(context))) throw new IOException("Could not keep the name of the original");
                if (!staged.renameTo(kept)) {
                    answered(context);
                    throw new IOException("Could not name the copy");
                }
                keptNow = true;
                return true;
            }
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "Could not keep the original, opening stopped", e);
            return false;
        } finally {
            if (staged.exists() && !staged.delete()) Log.w(TAG, "Could not remove the unfinished copy");
            if (notice.exists() && !notice.delete()) Log.w(TAG, "Could not remove the unfinished notice");
        }
    }

    /** calculator.e28c is kept as calculator-original.e28c, then calculator-original-2.e28c. */
    static String keptName(Context context, String url, int n) {
        String name = null;
        if (!url.startsWith(context.getNoBackupFilesDir().getPath())) name = Utils.getFileName(context, url);
        if (name == null || name.isEmpty()) name = "calculator.e28c";
        name = name.replace('/', '_');
        int dot = name.lastIndexOf('.');
        if (dot <= 0) dot = name.length();
        return name.substring(0, dot) + "-original" + (n > 1 ? "-" + n : "") + name.substring(dot);
    }

    private static InputStream open(Context context, String path) throws IOException {
        InputStream in = Uri.parse(path).getScheme() == null ? new FileInputStream(path)
                : context.getContentResolver().openInputStream(Uri.parse(path));
        if (in == null) throw new IOException("The provider returned no file");
        return in;
    }

    private static void copy(InputStream in, OutputStream out) throws IOException {
        byte[] buffer = new byte[64 * 1024];
        for (int n; (n = in.read(buffer)) >= 0; ) out.write(buffer, 0, n);
    }

    private static boolean isSame(File one, File other) throws IOException {
        if (one.length() != other.length()) return false;
        try (InputStream a = new BufferedInputStream(new FileInputStream(one));
             InputStream b = new BufferedInputStream(new FileInputStream(other))) {
            int value;
            do {
                value = a.read();
                if (value != b.read()) return false;
            } while (value != -1);
        }
        return true;
    }

    /** The kept original the user has not answered for yet; null if there is none. */
    private static File untold(Context context) {
        try (InputStream in = new FileInputStream(mark(context))) {
            byte[] name = new byte[1024];
            int length = in.read(name);
            File kept = length <= 0 ? null : new File(directory(context), new String(name, 0, length, StandardCharsets.UTF_8));
            return kept != null && kept.isFile() ? kept : null;
        } catch (IOException e) {
            return null;
        }
    }

    private static void answered(Context context) {
        if (!mark(context).delete()) Log.w(TAG, "Could not remove the mark");
    }

    /**
     * After a calculator was opened: tells what was done, until the user has answered, also at a later start. The
     * button saves the original where the user wants it.
     */
    public static void tell(Activity activity, int request) {
        File kept = untold(activity);
        if (kept == null || activity.isFinishing()) return;
        if (box != null && box.isShowing() && boxOwner == activity) return;
        boxOwner = activity;
        box = new AlertDialog.Builder(activity)
                .setMessage(activity.getString(R.string.message_memory_put_right, kept.getName()))
                .setCancelable(false)
                .setPositiveButton(android.R.string.ok, (dialog, which) -> answered(activity))
                .setNeutralButton(R.string.message_memory_save_original, (dialog, which) -> {
                    Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
                    intent.addCategory(Intent.CATEGORY_OPENABLE);
                    intent.setType("application/octet-stream");
                    intent.putExtra(Intent.EXTRA_TITLE, kept.getName());
                    activity.startActivityForResult(intent, request);
                }).show();
    }

    /** The file window is closed: with a place for the original, or with null. Unless it is saved, the message comes again. */
    public static void saveTo(Activity activity, Uri uri, int request) {
        File kept = untold(activity);
        if (kept != null && uri != null && save(activity, kept, uri)) answered(activity);
        else tell(activity, request);
    }

    private static boolean save(Context context, File kept, Uri uri) {
        try (ParcelFileDescriptor pfd = context.getContentResolver().openFileDescriptor(uri, "rw")) {
            if (pfd == null) throw new IOException("The provider returned no file");
            StateFile.replaceContents(pfd.getFileDescriptor(), kept);
            // some providers cannot flush, and some fail later: only what can be read again is saved
            byte[] all, back = StateFile.bytes(pfd.getFileDescriptor());
            if (back == null) back = StateFile.bytes(context, uri.toString());
            try (InputStream in = new FileInputStream(kept)) { all = CardFile.readAll(in); }
            if (!java.util.Arrays.equals(back, all)) throw new IOException("The original is not as it was written");
            pfd.checkError();
            return true;
        } catch (IOException | ErrnoException | RuntimeException e) {
            Log.w(TAG, "Could not save the original", e);
            return false;
        }
    }
}
