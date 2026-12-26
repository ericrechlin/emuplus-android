// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.

package org.emulator.calculator;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;
import static org.junit.Assert.fail;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Context;
import android.content.Intent;
import android.graphics.Bitmap;
import android.net.Uri;
import android.os.SystemClock;
import android.view.accessibility.AccessibilityNodeInfo;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Arrays;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/**
 * HP-28C: a file that 1.0 left with the data of both memory modules in one place opens whole, its original is kept, and
 * the user is told until the message is answered. The file is made here: a calculator is filled and saved, and the data
 * of its first module is laid into the place of the second one, as 1.0 did it.
 */
@RunWith(AndroidJUnit4.class)
public class KeptOriginalTest {
    private static final int MODULE = 65536;
    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();
    private final Context context = instrumentation.getTargetContext();
    private Activity activity;
    private Bitmap counted;     // the display after DEPTH with everything there
    private byte[] damaged;
    private Uri chosen;         // the answer of the file window; null: cancelled
    private int asked;
    private final Instrumentation.ActivityMonitor windows = new Instrumentation.ActivityMonitor() {
        @Override public Instrumentation.ActivityResult onStartActivity(Intent intent) {
            if (!Intent.ACTION_CREATE_DOCUMENT.equals(intent.getAction())) return null;
            asked++;
            return new Instrumentation.ActivityResult(chosen == null ? Activity.RESULT_CANCELED : Activity.RESULT_OK,
                    chosen == null ? null : new Intent().setData(chosen));
        }
    };

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    private static void remove(File file) {
        File[] inside = file.listFiles();
        if (inside != null) for (File one : inside) remove(one);
        file.delete();
    }

    private void forget() {
        UnsavedState.discard(context);
        remove(KeptOriginal.directory(context));
        EmuApplication.getSettings().putString("lastDocument", "");
    }

    @Before public void makeTheFile() throws Exception {
        forget();
        launch();
        ui(() -> { NativeLib.onViewReset(); return null; });
        SystemClock.sleep(4000);
        for (int i = 0; i < 10; i++) TypedKeys.press(activity, 150, 300, '1', '0' + i, 13);
        TypedKeys.press(activity, 150, 300, '2', '0', 13, 'I', 'D', 'N', 13);
        SystemClock.sleep(4000);
        String healthy = file("healthy", new byte[0]);
        assertEquals("saved", 1, (int) ui(() -> NativeLib.onFileSaveAs(healthy)));
        ui(() -> { NativeLib.setStateFilename(""); return null; });
        damaged = content(healthy);
        int memory = memory(damaged);
        for (int i = 0; i < MODULE; i++) {
            assertTrue("VOID: the two modules use the same place", damaged[memory + i] == 0 || damaged[memory + MODULE + i] == 0);
            damaged[memory + i] |= damaged[memory + MODULE + i];
        }
        assertFalse("VOID: the matrix does not reach into the module", empty(damaged, memory + MODULE));
        Arrays.fill(damaged, memory + MODULE, memory + 2 * MODULE, (byte) 0);
        counted = depth();
        instrumentation.addMonitor(windows);
    }

    @After public void finish() throws Exception {
        instrumentation.removeMonitor(windows);
        close();
        forget();
    }

    private void launch() throws Exception {
        activity = instrumentation.startActivitySync(new Intent("org.emuplus.action.NEW_FACE").putExtra("script", "real28c-adaptive.kml")
                .setClassName(context.getPackageName(), "org.emulator.twenty.eight.MainActivity")
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
        opened();
    }

    /** As from the icon: the last calculator opens. */
    private void start() throws Exception {
        activity = instrumentation.startActivitySync(new Intent().setClassName(context.getPackageName(), "org.emulator.twenty.eight.MainActivity")
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
        opened();
    }

    private void opened() throws Exception {
        long deadline = SystemClock.uptimeMillis() + 30000;
        while (!ui(NativeLib::isDocumentAvailable)) {
            assertTrue("a calculator is open", SystemClock.uptimeMillis() < deadline);
            SystemClock.sleep(100);
        }
        SystemClock.sleep(4000);
    }

    private void close() throws Exception {
        if (activity == null) return;
        Activity closing = activity;
        activity = null;
        ui(() -> { closing.finish(); return null; });
        long deadline = SystemClock.uptimeMillis() + 30000;
        while (!ui(closing::isDestroyed)) {
            assertTrue("the app is closed", SystemClock.uptimeMillis() < deadline);
            SystemClock.sleep(100);
        }
    }

    private Bitmap depth() throws Exception {
        TypedKeys.press(activity, 150, 300, 'D', 'E', 'P', 'T', 'H', 13);
        SystemClock.sleep(2000);
        return TestDisplay.settled(() -> ui(() -> TypedKeys.view(activity).getBitmap().copy(Bitmap.Config.ARGB_8888, false)));
    }

    private void assertWhole(String when) throws Exception {
        Bitmap now = depth();
        TestDisplay.save(activity, "kept-" + when.replace(' ', '-'), now);
        assertTrue(when + ": numbers, matrix and count are there", now.sameAs(counted));
    }

    // ---- files

    private String file(String name, byte[] content) throws Exception {
        String url = "content://" + LocalFileProvider.AUTHORITY + "/" + name + "-" + System.nanoTime() + ".e28c";
        try (OutputStream out = context.getContentResolver().openOutputStream(Uri.parse(url), "rwt")) { out.write(content); }
        return url;
    }

    private static byte[] all(InputStream in) throws IOException {
        ByteArrayOutputStream all = new ByteArrayOutputStream();
        byte[] buffer = new byte[8192];
        for (int n; (n = in.read(buffer)) > 0; ) all.write(buffer, 0, n);
        return all.toByteArray();
    }

    private byte[] content(String url) throws Exception {
        try (InputStream in = context.getContentResolver().openInputStream(Uri.parse(url))) { return all(in); }
    }

    private static int number(byte[] b, int at) {
        return at + 4 > b.length ? -1 : (b[at] & 255) | (b[at + 1] & 255) << 8 | (b[at + 2] & 255) << 16 | (b[at + 3] & 255) << 24;
    }

    /** Where the two modules begin: behind the signature, the name of the faceplate and the chipset with their lengths. */
    private static int memory(byte[] state) {
        for (int at = 16; at < 40; at++) {
            int name = number(state, at);
            if (name <= 0 || name > 300) continue;
            for (int width = 1; width <= 2; width++) {
                int chipset = at + 4 + name * width, size = number(state, chipset);
                if (size > 6000 && size < 20000 && chipset + 4 + size + 2 * MODULE <= state.length) return chipset + 4 + size;
            }
        }
        throw new AssertionError("VOID: the memory was not found in the state");
    }

    private static boolean empty(byte[] state, int at) {
        for (int i = 0; i < MODULE; i++) if (state[at + i] != 0) return false;
        return true;
    }

    private void choose(String url) throws Exception {
        java.lang.reflect.Method answer = Activity.class.getDeclaredMethod("onActivityResult", int.class, int.class, Intent.class);
        answer.setAccessible(true);
        Intent data = new Intent().setData(Uri.parse(url)).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        ui(() -> answer.invoke(activity, 1 /* INTENT_GETOPENFILENAME */, Activity.RESULT_OK, data));
        SystemClock.sleep(3000);
    }

    private File[] originals() {
        File[] files = KeptOriginal.directory(context).listFiles((directory, name) -> !name.startsWith("."));
        return files == null ? new File[0] : files;
    }

    private void assertKept(int count) throws Exception {
        assertEquals("originals kept", count, originals().length);
        for (File kept : originals())
            try (InputStream in = new FileInputStream(kept)) { assertArrayEquals(kept.getName(), damaged, all(in)); }
    }

    // ---- the message

    private AccessibilityNodeInfo find(String text) {
        AccessibilityNodeInfo window = instrumentation.getUiAutomation().getRootInActiveWindow();
        if (window != null)
            for (AccessibilityNodeInfo node : window.findAccessibilityNodeInfosByText(text)) return node;
        return null;
    }

    private boolean told(long wait) {
        return told(context.getString(R.string.message_memory_put_right, "%").split("%")[0], wait);
    }

    private boolean told(String text, long wait) {
        long deadline = SystemClock.uptimeMillis() + wait;
        do {
            if (find(text) != null) return true;
            SystemClock.sleep(200);
        } while (SystemClock.uptimeMillis() < deadline);
        return false;
    }

    private void answer(int button) throws Exception {
        String label = context.getString(button);
        AccessibilityNodeInfo window = instrumentation.getUiAutomation().getRootInActiveWindow();
        for (AccessibilityNodeInfo node : window.findAccessibilityNodeInfosByText(label))
            if (node.isClickable() && label.equalsIgnoreCase(String.valueOf(node.getText()))) {
                node.performAction(AccessibilityNodeInfo.ACTION_CLICK);
                SystemClock.sleep(2000);
                return;
            }
        throw new AssertionError("no button " + label);
    }

    @Test public void aPickedFileOpensWholeAndItsOriginalCanBeSaved() throws Exception {
        String url = file("picked", damaged);
        choose(url);
        assertTrue("the user is told", told(10000));
        TestDisplay.save(activity, "kept-message", instrumentation.getUiAutomation().takeScreenshot());
        assertKept(1);
        chosen = null;
        answer(R.string.message_memory_save_original);
        assertEquals("the file window was asked for", 1, asked);
        assertTrue("told again after the file window was cancelled", told(10000));
        String saved = file("saved", new byte[] {1, 2, 3});
        chosen = Uri.parse(saved);
        answer(R.string.message_memory_save_original);
        assertEquals("the file window was asked for again", 2, asked);
        assertFalse("answered: not told once more", told(3000));
        assertArrayEquals("the original as the user saved it", damaged, content(saved));
        assertWhole("picked");
        // the same file once more, as it was: kept already, and answered
        choose(file("picked", damaged));
        assertTrue("another name is another file: told", told(10000));
        answer(android.R.string.ok);
        assertKept(2);
        assertWhole("picked again");
    }

    @Test public void theStateOfTheStartOpensWholeAndIsToldUntilAnswered() throws Exception {
        String url = file("start", damaged);
        close();
        UnsavedState.discard(context);
        EmuApplication.getSettings().putString("lastDocument", url);
        start();
        assertEquals("VOID: another calculator is open", url, NativeLib.getCurrentFilename());
        assertTrue("the user is told at the start", told(10000));
        assertKept(1);
        close();        // without an answer
        start();
        assertTrue("told again at the next start", told(10000));
        answer(android.R.string.ok);
        assertKept(1);
        assertWhole("start");
        close();
        start();
        assertFalse("answered: not told at a later start", told(5000));
        assertKept(1);
    }

    /** Whether module 1 of the open calculator was given the data that lies in the place of the second one. */
    private boolean putRight() throws Exception {
        File copy = new File(context.getCacheDir(), "looked-at.state");
        assertTrue("a copy to look at", ui(() -> NativeLib.keepState(copy.getPath())));
        byte[] now;
        try (InputStream in = new FileInputStream(copy)) { now = all(in); }
        copy.delete();
        int memory = memory(now), same = 0, used = 0;
        for (int i = 0; i < MODULE; i++)
            if (damaged[memory(damaged) + i] != 0) {
                used++;
                if (now[memory + MODULE + i] == damaged[memory(damaged) + i]) same++;
            }
        return same * 2 > used;
    }

    // Running with missing RAM would let the next automatic save overwrite the only original.
    private void assertRefused(String url, String name) throws Exception {
        assertEquals("Refuse to run with missing RAM", name == null ? "" : name, NativeLib.getCurrentFilename());
        assertArrayEquals("original unchanged", damaged, content(url));
        assertEquals("no part of a copy is left", 0, originals().length);
        assertFalse(new File(KeptOriginal.directory(context), ".new").exists());
        assertFalse(new File(KeptOriginal.directory(context), ".notice").exists());
        assertFalse(new File(KeptOriginal.directory(context), ".untold").exists());
        TestDisplay.save(activity, "refused", instrumentation.getUiAutomation().takeScreenshot());
        assertTrue("the user is told why Open stopped", told(context.getString(R.string.message_original_not_kept), 10000));
        answer(android.R.string.ok);
        assertFalse(told(500));
        if (name == null) {
            assertFalse(ui(NativeLib::isDocumentAvailable));
            return;
        }
        assertTrue(ui(NativeLib::isDocumentAvailable));
        assertTrue("previous display", counted.sameAs(currentDisplay()));
        TypedKeys.press(activity, 150, 300, '9', '7', 13);
        assertFalse("previous calculator still runs", counted.sameAs(currentDisplay()));
        assertArrayEquals(damaged, content(url));
    }

    private Bitmap currentDisplay() throws Exception {
        return TestDisplay.settled(() -> ui(() -> TypedKeys.view(activity).getBitmap().copy(Bitmap.Config.ARGB_8888, false)));
    }

    @Test public void withoutACopyNothingIsChanged() throws Exception {
        remove(KeptOriginal.directory(context));
        try (OutputStream out = new FileOutputStream(KeptOriginal.directory(context))) { out.write(1); }
        String url = file("no-copy", damaged);
        choose(url);
        assertRefused(url, "");
        // The same file once there is room for its original.
        remove(KeptOriginal.directory(context));
        choose(url);
        assertTrue("the user is told", told(10000));
        answer(android.R.string.ok);
        assertTrue("the memory was put right", putRight());
        assertKept(1);
        assertWhole("after refusal");
    }

    @Test public void aRefusedNativeOpenRestoresTheOldCalculatorAndItsDirectory() throws Exception {
        remove(KeptOriginal.directory(context));
        try (OutputStream out = new FileOutputStream(KeptOriginal.directory(context))) { out.write(1); }
        String url = file("no-copy", damaged);
        String directory = ui(NativeLib::getEmuDirectory);
        assertEquals(-4, (int) ui(() -> NativeLib.onFileOpen(url, directory + "/./")));
        assertEquals(directory, ui(NativeLib::getEmuDirectory));
        assertEquals("", NativeLib.getCurrentFilename());
        assertTrue("previous display", counted.sameAs(currentDisplay()));
        TypedKeys.press(activity, 150, 300, '9', '7', 13);
        assertFalse("previous calculator still runs", counted.sameAs(currentDisplay()));
        assertArrayEquals(damaged, content(url));
        assertKept(0);
    }

    /** Whether a file as long as the state cannot be written now. */
    private boolean refused() {
        File probe = new File(context.getNoBackupFilesDir(), "probe");
        try (FileOutputStream out = new FileOutputStream(probe)) {
            out.write(new byte[damaged.length]);
            out.getFD().sync();
            return false;
        } catch (IOException full) {
            return true;
        } finally {
            probe.delete();
        }
    }

    @Test public void withAFullStorageNothingIsChanged() throws Exception {
        String url = file("full", damaged);
        // With another calculator open, its own backup could stop Open before the RAM check.
        ui(NativeLib::onFileClose);
        File filler = new File(context.getNoBackupFilesDir(), "filler");      // Android empties the cache when the storage is full
        try {
            TestDisplay.reserve(filler);
            long before = filler.length();
            // Android frees storage when there is none left: whatever becomes free is taken at once, until the end
            java.util.concurrent.atomic.AtomicBoolean done = new java.util.concurrent.atomic.AtomicBoolean();
            FileOutputStream more = new FileOutputStream(filler, true);
            Thread taking = new Thread(() -> {
                long at = before;
                while (!done.get()) {
                    for (long size = 1 << 20; size >= 1 << 12; )
                        try {
                            android.system.Os.posix_fallocate(more.getFD(), at, size);
                            at += size;
                        } catch (android.system.ErrnoException | IOException full) {
                            size /= 4;
                        }
                    SystemClock.sleep(5);
                }
            });
            taking.start();
            SystemClock.sleep(3000);
            boolean fullBefore = false, after = false;
            try {
                fullBefore = refused();
                SystemClock.sleep(200);      // what the probe gave back is taken again
                choose(url);
                after = refused();
            } finally {
                done.set(true);
                taking.join();
                more.close();
            }
            android.util.Log.i("TestResult", "28C full storage: filler " + filler.length() + " bytes, " + (filler.length() - before) + " of them taken later; " + damaged.length + " more: before " + (fullBefore ? "refused" : "WRITTEN") + ", after " + (after ? "refused" : "WRITTEN")
                    + "; originals kept by the app: " + originals().length);
            // Android frees storage in between, so a look before or after does not say what the app met: the app does. With
            // room it keeps the original, as the other tests show; then this one has shown nothing.
            if (originals().length > 0) {
                assertKept(1);
                fail("VOID: there was room for the copy, the filler has " + filler.length() + " bytes");
            }
        } finally {
            filler.delete();
        }
        assertRefused(url, null);
    }
}
