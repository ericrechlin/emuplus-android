// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import android.app.Activity;
import android.content.Context;
import android.util.Log;

import androidx.appcompat.app.AlertDialog;

import java.io.File;
import java.io.IOException;

/**
 * A calculator that could not be saved while the app was left, as with a full storage. Nobody sees a
 * message then, so it is told on return, or at the next start when Android has ended the app since.
 *
 * What the next start has to know is the name of a small empty file. It is made while there is room; a save that fails
 * only renames it, because a new file or a setting could not be written either. What the start tells is only used up
 * when the user has closed the message: not by the file it opens, and not by a window or an app that ends before.
 * Main thread only.
 */
public final class FailedSave {
    private static final String TAG = "FailedSave";
    private static final int SAVED = 0, FILE_FAILED = 1, NEW_FAILED = 2;    // NEW: a calculator without a file of its own
    private static final String[] MARKS = {"saved", "failed", "failed-new"};

    private static int failed;              // since the last save that worked
    private static int before;              // what the last run of the app left behind
    private static String lastDocument;
    private static boolean copyWasThere;
    private static String atStart;          // the text for it
    private static boolean opened;
    private static AlertDialog box;
    private static Activity boxOwner;

    private FailedSave() {}

    private static File mark(Context context, int state) {
        return new File(context.getNoBackupFilesDir(), "save-" + Family.id() + "." + MARKS[state]);
    }

    private static void setMark(Context context, int state) {
        File to = mark(context, state);
        if (to.exists()) return;
        for (int other = SAVED; other <= NEW_FAILED; other++)
            if (other != state && mark(context, other).renameTo(to)) return;
        try {
            if (!to.createNewFile()) Log.w(TAG, "No mark for the next start");
        } catch (IOException e) {
            Log.w(TAG, "No mark for the next start", e);
        }
    }

    /** Before the start opens a calculator. */
    public static void beforeOpening(Context context) {
        UnsavedState.dropOlder(context);
        before = mark(context, NEW_FAILED).exists() ? NEW_FAILED : mark(context, FILE_FAILED).exists() ? FILE_FAILED : failed;
        lastDocument = EmuApplication.getSettings().getString("lastDocument", "");
        copyWasThere = UnsavedState.file(context).isFile();
        failed = SAVED;
        atStart = null;
        opened = false;
        // the box of a window before this one: what it says is told again here
        if (isShown()) box.dismiss();
        box = null;
        boxOwner = null;
    }

    /** The start has opened a calculator, or none. */
    public static void afterOpening(Activity activity) {
        opened = true;
        if (before == FILE_FAILED) {
            boolean open = NativeLib.isDocumentAvailable() && lastDocument.equals(NativeLib.getCurrentFilename());
            atStart = activity.getString(open && copyWasThere ? R.string.message_not_saved_at_start_kept : open ? R.string.message_not_saved_at_start : R.string.message_not_saved_at_start_other,
                    fileName(activity, lastDocument));
        } else if (before == NEW_FAILED) {
            atStart = activity.getString(R.string.message_not_saved_at_start_other,
                    copyWasThere && NativeLib.isDocumentAvailable() ? openName(activity) : activity.getString(R.string.message_not_saved_new));
        } else setMark(activity, failed);
        before = SAVED;
        show(activity);
    }

    /** In onResume. */
    public static void onReturn(Activity activity) {
        activity.getWindow().getDecorView().post(() -> show(activity));
    }

    /** UnsavedState.keep, with the result: in onPause, and for a new calculator at once. */
    public static void keepUnsaved(Context context) {
        String name = NativeLib.getCurrentFilename();
        boolean named = name != null && !name.isEmpty();
        if (!NativeLib.isDocumentAvailable() || named && EmuApplication.getSettings().getBoolean("settings_autosave", true)) UnsavedState.keep(context);
        // What is on the card in port 2 is not in the state: without its copy it would be missing at the next start.
        else if (UnsavedState.keep(context) && !CardFile.isNotKept()) saved(context);
        // the next start opens the file as it was last saved, or a copy
        else note(context, named && !UnsavedState.file(context).isFile() ? FILE_FAILED : NEW_FAILED);
    }

    /** The calculator could not be saved to its own file in onPause. */
    public static void whileLeaving(Context context) {
        note(context, FILE_FAILED);
    }

    /** A save has failed that the user did not ask for, with the calculator still open. */
    public static void whileOpen(Activity activity) {
        String name = NativeLib.getCurrentFilename();
        note(activity, name == null || name.isEmpty() ? NEW_FAILED : FILE_FAILED);
        show(activity);
    }

    private static void note(Context context, int state) {
        failed = state;
        setMark(context, state);
    }

    /** The open calculator is saved, or another one from a file has taken its place. */
    public static void saved(Context context) {
        failed = SAVED;
        if (opened && atStart == null) setMark(context, SAVED);
    }

    private static boolean isShown() {
        return box != null && box.isShowing() && !boxOwner.isFinishing() && !boxOwner.isDestroyed();
    }

    private static void show(Activity activity) {
        if (!opened || !EngineOwner.isOwner(activity) || activity.isFinishing() || activity.isDestroyed() || isShown()) return;
        boolean start = atStart != null;
        if (!start && (failed == SAVED || !NativeLib.isDocumentAvailable())) return;
        box = new AlertDialog.Builder(activity)
                .setMessage(start ? atStart : activity.getString(R.string.message_not_saved_on_leaving, openName(activity)))
                .setPositiveButton(android.R.string.ok, (dialog, which) -> told(activity, start))
                .setOnCancelListener(dialog -> told(activity, start)).create();
        boxOwner = activity;
        box.show();
    }

    /** The user has closed the message. */
    private static void told(Activity activity, boolean start) {
        if (start) atStart = null;
        else failed = SAVED;
        setMark(activity, failed);
        box = null;
        show(activity);
    }

    private static String openName(Context context) {
        String name = NativeLib.getCurrentFilename();
        return name == null || name.isEmpty() ? NativeLib.getKMLTitle() : fileName(context, name);
    }

    private static String fileName(Context context, String url) {
        String name = Utils.getFileName(context, url);
        return name == null || name.isEmpty() ? url : name;
    }
}
