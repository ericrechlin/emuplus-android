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
}
