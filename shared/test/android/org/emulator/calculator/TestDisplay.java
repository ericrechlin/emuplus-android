package org.emulator.calculator;

import android.app.Activity;
import android.graphics.Bitmap;
import android.os.SystemClock;

import java.util.concurrent.Callable;

/** What the device tests need to compare pictures of the display. */
final class TestDisplay {
    private TestDisplay() { }

    /** The display after the last key: a busy phone may still be at it, and a cursor may blink. */
    static Bitmap settled(Callable<Bitmap> lcd) throws Exception {
        java.util.List<Bitmap> last = new java.util.ArrayList<>();
        for (int i = 0; i < 40; i++) {
            Bitmap now = lcd.call();
            last.add(now);
            if (last.size() > 12) last.remove(0);
            boolean all = last.size() == 12;             // 3 s: at most two pictures in turn
            Bitmap other = null;
            for (Bitmap b : last) if (!b.sameAs(now)) {
                if (other == null) other = b;
                else if (!b.sameAs(other)) all = false;
            }
            if (all) return now;
            SystemClock.sleep(250);
        }
        return lcd.call();
    }

    static void save(Activity activity, String name, Bitmap picture) throws Exception {
        java.io.File folder = new java.io.File(activity.getExternalFilesDir(null), "shots");
        folder.mkdirs();
        try (java.io.FileOutputStream out = new java.io.FileOutputStream(new java.io.File(folder, name + "-" + System.nanoTime() + ".png"))) {
            picture.compress(Bitmap.CompressFormat.PNG, 90, out);
        }
    }

    /** Takes the free storage for this file, all but a little. It is reserved and not written: written bytes would fill the disk of the computer too on which an emulated phone runs. */
    static void reserve(java.io.File file) throws java.io.IOException {
        try (java.io.FileOutputStream out = new java.io.FileOutputStream(file)) {
            long at = 0;
            for (long size = 1 << 28; size >= 1 << 16; )
                try {
                    android.system.Os.posix_fallocate(out.getFD(), at, size);
                    at += size;
                } catch (android.system.ErrnoException full) {
                    // Android 8 gives an app a quota, which ends first
                    if (full.errno != android.system.OsConstants.ENOSPC && full.errno != android.system.OsConstants.EDQUOT) throw new java.io.IOException(full);
                    size /= 4;
                }
        }
    }
}
