// SPDX-License-Identifier: GPL-2.0-or-later

package org.emulator.calculator;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.widget.Toast;

import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * What the user has to know about a calculator that the app keeps in a private file of its own accord:
 * - The state file was changed by another app while the calculator was open, or that cannot be told. Nothing is written over it; the open
 *   calculator goes on without a file ({@link NativeLib#onFileSave}).
 * - The calculator without a file could not be opened, and another one now needs its place ({@link UnsavedState}).
 * Told until the user has answered, also at a later start. Main thread only.
 */
public final class KeptCalculator {
    /** The screen of a calculator. */
    public interface Screen {
        void saveCalculatorAs();
        /** Offers to save the open one first. */
        void openCalculator(String url);
        void calculatorHasNoFile();
    }

    private static final String TAG = "KeptCalculator", CHANGED = "changed", UNKNOWN = "unknown";
    private static final int SAVE_ASIDE = 0x4b43;       // the activities number theirs from 1
    private static AlertDialog box;
    private static Activity boxOwner;
    private static boolean later;                       // asked in this session
    private static File opening;

    private KeptCalculator() {}

    private static SharedPreferences notes(Context context) {
        return context.getSharedPreferences("kept-" + Family.id(), Context.MODE_PRIVATE);
    }

    static void fileChanged(Context context, String url, boolean unknown) {
        notes(context).edit().putString(CHANGED, url).putBoolean(UNKNOWN, unknown).commit();
        tellSoon();
    }

    // ---- a private file that could not be opened

    private static File[] asides(Context context) {
        File[] files = context.getNoBackupFilesDir().listFiles((directory, name) -> name.startsWith(asideName()) && name.endsWith(".state"));
        if (files == null) return new File[0];
        java.util.Arrays.sort(files);
        return files;
    }

    private static String asideName() {
        return "aside-" + Family.id() + "-";
    }

    /** False: it is still where it was. */
    static boolean setAside(Context context, File file) {
        File aside;
        long number = System.currentTimeMillis();
        do aside = new File(file.getParentFile(), asideName() + number++ + ".state"); while (aside.exists());
        if (!file.renameTo(aside)) return false;
        later = false;
        tellSoon();
        return true;
    }

    /** Is it one of these? It is then opened as a calculator without a file. */
    static boolean isAside(Context context, String url) {
        for (File file : asides(context)) if (file.getAbsolutePath().equals(url)) {
            opening = file;
            return true;
        }
        return false;
    }

    /** It is open again, without a name. */
    static void opened(Context context) {
        File file = opening;
        opening = null;
        if (file == null || !file.isFile()) return;
        if (NativeLib.keepState(UnsavedState.file(context).getAbsolutePath()) && !file.delete()) Log.w(TAG, "Could not remove the old copy");
    }

    // ---- the messages

    private static void tellSoon() {
        new Handler(Looper.getMainLooper()).post(() -> {
            Activity activity = EngineOwner.owner();
            if (activity != null) tell(activity);
        });
    }

    /** In onResume. */
    public static void tell(Activity activity) {
        if (!(activity instanceof Screen) || !EngineOwner.isOwner(activity) || activity.isFinishing() || activity.isDestroyed()) return;
        if (box != null && box.isShowing() && boxOwner == activity) return;
        String changed = notes(activity).getString(CHANGED, null);
        File[] asides = later ? new File[0] : asides(activity);
        if (changed == null && asides.length == 0) return;
        Screen screen = (Screen) activity;
        AlertDialog.Builder message = new AlertDialog.Builder(activity);
        if (changed != null) {
            String name = Utils.getFileName(activity, changed);
            screen.calculatorHasNoFile();
            boolean unknown = notes(activity).getBoolean(UNKNOWN, false);
            message.setMessage(activity.getString(unknown ? R.string.message_file_unknown : R.string.message_file_changed, name == null || name.isEmpty() ? changed : name))
                    .setPositiveButton(R.string.message_file_changed_save_as, (dialog, which) -> screen.saveCalculatorAs())
                    .setNegativeButton(android.R.string.cancel, null)
                    .setOnDismissListener(dialog -> {
                        if (activity.isDestroyed()) return;             // Android has closed it, not the user
                        notes(activity).edit().remove(CHANGED).apply();
                    });
            message.setNeutralButton(R.string.message_file_changed_open, (dialog, which) -> screen.openCalculator(changed));
        } else {
            message.setMessage(R.string.message_aside)
                    .setPositiveButton(R.string.message_aside_save, (dialog, which) -> {
                        Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
                        intent.addCategory(Intent.CATEGORY_OPENABLE);
                        intent.setType("*/*");
                        intent.putExtra(Intent.EXTRA_TITLE, "calculator-state" + (Family.is28() ? ".e28c" : Family.is42() ? ".e42" : Family.is48() ? ".e48" : ".e71"));
                        activity.startActivityForResult(intent, SAVE_ASIDE);
                    })
                    .setNeutralButton(R.string.message_aside_open, (dialog, which) -> {
                        later = true;
                        screen.openCalculator(asides[0].getAbsolutePath());
                    })
                    .setNegativeButton(R.string.message_aside_later, (dialog, which) -> later = true)
                    .setOnCancelListener(dialog -> later = true);
        }
        boxOwner = activity;
        box = message.show();
    }

    /** First in onActivityResult: true when the answer was for this class. */
    public static boolean onActivityResult(Activity activity, int request, int result, Intent data) {
        if (request != SAVE_ASIDE) return false;
        File[] asides = asides(activity);
        Uri uri = result == Activity.RESULT_OK && data != null ? data.getData() : null;
        if (uri == null || asides.length == 0) return true;             // onResume asks again
        if (write(activity, asides[0], uri)) {
            if (!asides[0].delete()) Log.w(TAG, "Could not remove the saved copy");
            Toast.makeText(activity, R.string.message_aside_saved, Toast.LENGTH_LONG).show();
        } else Utils.showAlert(activity, activity.getString(R.string.message_save_as_failed), true);
        return true;
    }

    private static boolean write(Context context, File from, Uri to) {
        try {
            try (InputStream in = new FileInputStream(from); OutputStream out = context.getContentResolver().openOutputStream(to, "wt")) {
                if (out == null) return false;
                byte[] buffer = new byte[65536];
                for (int n; (n = in.read(buffer)) > 0; ) out.write(buffer, 0, n);
            }
            // the private file goes after this: is everything there?
            try (InputStream one = new BufferedInputStream(new FileInputStream(from)); InputStream file = context.getContentResolver().openInputStream(to)) {
                if (file == null) return false;
                InputStream two = new BufferedInputStream(file);
                for (int value; (value = one.read()) != -1; ) if (value != two.read()) return false;
                return two.read() == -1;
            }
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "Could not write the file", e);
            return false;
        }
    }
}
