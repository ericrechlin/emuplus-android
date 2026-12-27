// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.calculator;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.net.Uri;
import android.util.Log;

import org.emulator.seventy.one.R;

import java.io.DataInputStream;
import java.io.DataOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.concurrent.CountDownLatch;
import java.util.zip.CRC32;

/**
 * HP-71B: Load Program and Paste of several lines type line by line and go on while the app is left. A calculator
 * saved in the middle of it would have half a program, and a program that is replaced would be gone. So the calculator
 * is saved once before, nothing is saved over it while the lines go in, and it is saved as usual at the end. When
 * Android ends the app in between, the next start has the calculator of before, and a message that stays until its OK.
 * On the main thread, except running(), isWorker() and await().
 */
public final class LoadGuard {
    private static final String TAG = "LoadGuard";
    private static final int SAVED = 0, FAILED = 1, KEPT = 2, ASIDE = 3;    // KEPT: in a private copy, for its file cannot be written; ASIDE: in a private copy, for Auto Save is off
    private static final int BROKEN_OFF = 1, REPORT = 2;                // what the note is

    private static volatile boolean running;
    private static volatile CountDownLatch open;    // the thread of the load waits for an answer
    private static volatile Thread worker;
    private static boolean noted;
    private static boolean pasting;
    private static boolean unsaved;                 // the lines are in, but that could not be saved: the note stays
    private static Runnable afterwards;

    private LoadGuard() {}

    /** Lines go in: the calculator is not saved, and no other one takes its place. */
    public static boolean running() {
        return running;
    }

    /** Paste has a message only when something did not go in. */
    public static boolean isPaste() {
        return pasting;
    }

    /** The thread the lines come from. The only message it has for the user is its report, at the end. */
    public static boolean isWorker() {
        return Thread.currentThread() == worker;
    }

    /** Saves the calculator, then runs the work on a thread of its own. When it cannot be saved the user decides. */
    public static void start(Activity activity, boolean paste, boolean several, String name, Runnable work) {
        if (running || !NativeLib.isDocumentAvailable()) return;
        pasting = paste;
        if (!several) {
            // One line is whole or not there, so there is nothing to tell. But Paste may wait for the calculator, and
            // the app is not saved meanwhile when it is left: so it is saved now, as leaving it would do.
            store(activity);
            noted = false;
            go(work);
            return;
        }
        unsaved = false;
        int stored = store(activity);
        String title = activity.getString(paste ? R.string.paste_broken_title : R.string.load_broken_title);
        String text = (paste ? activity.getString(R.string.paste_broken_text) : activity.getString(R.string.load_broken_text, name))
                + " " + activity.getString(paste ? R.string.paste_broken_before : R.string.load_broken_before);
        noted = stored != FAILED && write(activity, BROKEN_OFF, title, text);
        if (noted) {
            go(work);
            return;
        }
        forget(activity);
        new AlertDialog.Builder(activity)
                .setTitle(paste ? R.string.paste_title : R.string.load_program_title)
                .setMessage(paste ? R.string.paste_not_saved : R.string.load_not_saved)
                .setPositiveButton(paste ? R.string.paste_anyway : R.string.load_anyway, OpenCalculator.only(activity, (d, w) -> {
                    if (!running && NativeLib.isDocumentAvailable()) go(work);
                }))
                .setNegativeButton(android.R.string.cancel, null).show();
    }

    private static void go(Runnable work) {
        LargeScreen.abandonLoad(false);
        running = true;
        worker = new Thread(null, work, "LoadProgram", 8 << 20);    // writing a disk image takes 1 MB of the stack
        worker.start();
    }

    /**
     * The lines are in, or the work has stopped: the calculator is saved, in front or not. A report of what did not
     * go in is told until its OK; null when all is well.
     */
    public static void finished(Activity context, String report) {
        if (!running) return;
        running = false;
        int stored = store(context);
        unsaved = noted && stored == FAILED;
        if (stored == SAVED) FailedSave.saved(context);
        else if (stored != ASIDE) FailedSave.whileOpen(context);
        if (!noted) return;
        if (report == null) {
            if (stored != FAILED) forget(context);
        } else if (stored == SAVED || stored == KEPT || stored == ASIDE) write(context, REPORT,
                context.getString(pasting ? R.string.paste_title : R.string.load_program_title), report);
    }

    /** The user has read the report. */
    public static void told(Context context) {
        if (!running && !unsaved) forget(context);
    }

    /** The calculator is saved now, or another one has taken its place. */
    public static void saved(Context context) {
        if (unsaved && !running) forget(context);
        unsaved = false;
    }

    /** For a start of another calculator that was asked for meanwhile: it comes when the lines are in. */
    public static void afterwards(Runnable next) {
        afterwards = next;
    }

    /** At the end of the thread, which may be one that was abandoned. */
    public static void ended(Activity activity, Thread thread) {
        if (thread != worker) return;
        if (running) finished(activity, null);
        worker = null;
        Runnable next = afterwards;
        afterwards = null;
        if (next != null && !activity.isDestroyed()) next.run();
    }

    /** The thread of the work waits for the user. False: the window is gone, nobody answers. */
    public static boolean await(CountDownLatch latch) {
        open = latch;
        try {
            if (Thread.currentThread() == worker) latch.await();
            return worker != null;
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            return false;
        } finally {
            open = null;
        }
    }

    /**
     * The window and the engine go away while lines go in. The thread ends at once, also when the calculator works
     * on a line, and nothing is saved: the next window opens the calculator of before, with the message.
     */
    public static void abandon() {
        unsaved = false;
        Thread thread = worker;
        if (thread == null) return;
        LargeScreen.abandonLoad(true);
        running = false;
        worker = null;
        afterwards = null;
        CountDownLatch latch = open;
        if (latch != null) latch.countDown();
        try {
            thread.join(4000);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        }
        if (thread.isAlive()) Log.w(TAG, "The thread has not ended");
    }

    /** After the start has opened a calculator: what was broken off, or the report nobody has read. */
    public static void atStart(Activity activity) {
        File file = file(activity);
        if (running || !file.isFile()) return;
        int kind;
        String title, text, stored;
        long sum;
        try (DataInputStream in = new DataInputStream(new FileInputStream(file))) {
            kind = in.readInt();
            title = in.readUTF();
            text = in.readUTF();
            stored = in.readUTF();
            sum = in.readLong();
        } catch (IOException e) {
            Log.w(TAG, "The note cannot be read", e);
            forget(activity);
            return;
        }
        if (kind == BROKEN_OFF) {
            // the app ended between the save at the end and this note: the lines are all in
            long now = sum(activity, stored);
            if (now >= 0 && now != sum) {
                forget(activity);
                return;
            }
            // from now on the calculator is used and saved again: the sum says nothing any more
            write(activity, REPORT, title, text);
        }
        new AlertDialog.Builder(activity).setTitle(title).setMessage(text)
                .setPositiveButton(android.R.string.ok, (d, w) -> told(activity))
                .setOnCancelListener(d -> told(activity)).show();
    }

    // As the app does it when it is left
    private static int store(Context context) {
        String name = NativeLib.getCurrentFilename();
        boolean stored;
        if (name == null || name.isEmpty()) stored = NativeLib.keepState(UnsavedState.file(context).getAbsolutePath());
        else if (!EmuApplication.getSettings().getBoolean("settings_autosave", true))
            return NativeLib.keepState(UnsavedState.file(context).getAbsolutePath()) ? ASIDE : FAILED;
        else {
            stored = NativeLib.onFileSave() != 0;       // or without a file, when that was changed by another app
            if (!stored && UnsavedState.keptInstead) return EmuApplication.getSettings().saveApplicationSettingsNow() ? KEPT : FAILED;
        }
        return stored && EmuApplication.getSettings().saveApplicationSettingsNow() ? SAVED : FAILED;
    }

    private static String stored(Context context) {
        String name = NativeLib.getCurrentFilename();
        return name == null || name.isEmpty() || UnsavedState.isAhead() ? UnsavedState.file(context).getAbsolutePath() : name;
    }

    // -1: it cannot be read
    private static long sum(Context context, String url) {
        try (InputStream in = url.startsWith("/") ? new FileInputStream(url)
                : context.getContentResolver().openInputStream(Uri.parse(url))) {
            if (in == null) return -1;
            CRC32 sum = new CRC32();
            byte[] buffer = new byte[65536];
            for (int n; (n = in.read(buffer)) > 0; ) sum.update(buffer, 0, n);
            return sum.getValue();
        } catch (IOException | RuntimeException e) {
            return -1;
        }
    }

    private static File file(Context context) {
        return new File(context.getNoBackupFilesDir(), "load-" + Family.id() + ".note");
    }

    // The older note is there until the new one is whole
    private static boolean write(Context context, int kind, String title, String text) {
        File file = file(context), whole = new File(file.getPath() + ".new");
        String stored = stored(context);
        try (FileOutputStream out = new FileOutputStream(whole); DataOutputStream data = new DataOutputStream(out)) {
            data.writeInt(kind);
            data.writeUTF(title);
            data.writeUTF(text);
            data.writeUTF(stored);
            data.writeLong(sum(context, stored));
            data.flush();
            out.getFD().sync();
        } catch (IOException e) {
            Log.w(TAG, "No note for the next start", e);
            if (!whole.delete()) Log.w(TAG, "The part of a note stays");
            return false;
        }
        return whole.renameTo(file);
    }

    private static void forget(Context context) {
        File file = file(context);
        if (file.exists() && !file.delete()) Log.w(TAG, "The note stays");
    }
}
