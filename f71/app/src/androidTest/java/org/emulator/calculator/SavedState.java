package org.emulator.calculator;

import static org.junit.Assert.assertEquals;

import android.net.Uri;

import org.emulator.seventy.one.MainActivity;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/** Reads the running calculator's saved state: the internal display text after File, Save. */
final class SavedState {
    private SavedState() {}

    /** A new, empty file of the test for a state, as the address the system's file picker would give. */
    static String newFile(MainActivity a, String name) {
        java.io.File file = LocalFileProvider.file(a, name);
        if (file.exists() && !file.delete()) throw new AssertionError("cannot delete " + file);
        return "content://" + LocalFileProvider.AUTHORITY + "/" + name;
    }

    /** Opens the calculator again that was open before the test; one that was never saved has no file, then none is open. */
    static void openAgain(String file, String folder) {
        if (file == null || file.isEmpty()) NativeLib.onFileClose();
        else assertEquals(1, NativeLib.onFileOpen(file, folder));
    }

    interface Step { void run(MainActivity a) throws Exception; }

    /** A step on the main thread. ActivityScenario.onActivity() first waits, up to ten minutes, for the app to be idle,
     *  which it hardly ever is while a calculator runs. */
    static void onMain(Step step) {
        final Throwable[] error = {null};
        androidx.test.platform.app.InstrumentationRegistry.getInstrumentation().runOnMainSync(() -> {
            try {
                MainActivity found = null;
                for (android.app.Activity a : androidx.test.runner.lifecycle.ActivityLifecycleMonitorRegistry.getInstance()
                        .getActivitiesInStage(androidx.test.runner.lifecycle.Stage.RESUMED))
                    if (a instanceof MainActivity) found = (MainActivity) a;
                if (found == null) throw new AssertionError("no calculator is on the screen");
                step.run(found);
            } catch (Throwable t) { error[0] = t; }
        });
        if (error[0] instanceof Error) throw (Error) error[0];
        if (error[0] != null) throw new AssertionError(error[0]);
    }

    /** Saves the calculator until its display shows this, at most as many ms; returns what it showed last. */
    static String awaitDisplay(String wanted, long ms) throws InterruptedException {
        final String[] shown = {null};
        for (long end = android.os.SystemClock.uptimeMillis() + ms; ; Thread.sleep(300)) {
            onMain(a -> shown[0] = display(save(a)));
            if (wanted.equals(shown[0]) || android.os.SystemClock.uptimeMillis() > end) return shown[0];
        }
    }

    private static byte[] read(MainActivity a, Uri uri) {
        try (InputStream in = a.getContentResolver().openInputStream(uri); ByteArrayOutputStream out = new ByteArrayOutputStream()) {
            byte[] b = new byte[4096]; int n;
            while ((n = in.read(b)) != -1) out.write(b, 0, n);
            return out.toByteArray();
        } catch (IOException e) {
            throw new AssertionError(e);
        }
    }

    private static int le32(byte[] b, int p) { return ByteBuffer.wrap(b, p, 4).order(ByteOrder.LITTLE_ENDIAN).getInt(); }

    /** Offset of the chipset: after the signature, the KML name and the chipset size. */
    private static int chip(byte[] state) {
        int n = le32(state, 16); assertEquals(37024, le32(state, 20 + n)); return 24 + n;
    }

    static byte[] save(MainActivity a) {
        assertEquals(1, NativeLib.onFileSave());
        return read(a, Uri.parse(NativeLib.getCurrentFilename()));
    }

    /** The text of the internal display, from the saved chipset. */
    static String display(byte[] state) {
        int pos = chip(state) + 384; StringBuilder s = new StringBuilder();
        for (int i = 0; i < 96; i++) {
            int c = (state[pos + 2 * i] & 15) | ((state[pos + 2 * i + 1] & 15) << 4);
            if (c == 0) break; s.append((char) c);
        }
        return s.toString().trim();
    }
}
