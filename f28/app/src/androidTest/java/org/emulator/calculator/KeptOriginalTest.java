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
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Arrays;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/**
 * HP-28C: a file that 1.0 left with the data of both memory modules in one place. This version cannot put its memory right:
 * it opens as in 1.0, and opening it does not change it. The file is made here: a calculator is filled and saved, and the
 * data of its first module is laid into the place of the second one, as 1.0 did it.
 */
@RunWith(AndroidJUnit4.class)
public class KeptOriginalTest {
    private static final int MODULE = 65536;
    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();
    private final Context context = instrumentation.getTargetContext();
    private Activity activity;
    private byte[] damaged;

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
        context.getSharedPreferences("originals", Context.MODE_PRIVATE).edit().clear().commit();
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
        for (int i = 0; i < MODULE; i++) damaged[memory + i] |= damaged[memory + MODULE + i];
        assertFalse("VOID: the matrix does not reach into the module", empty(damaged, memory + MODULE));
        Arrays.fill(damaged, memory + MODULE, memory + 2 * MODULE, (byte) 0);
    }

    @After public void finish() throws Exception {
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

    /** "Save the original" into a file of this provider: was it told as saved? */
    private boolean saved(String url, String provider, long bytes) throws Exception {
        File kept = new File(context.getCacheDir(), "original.e28c");
        java.nio.file.Files.write(kept.toPath(), damaged);
        android.os.Bundle extras = new android.os.Bundle();
        extras.putLong("bytes", bytes);
        context.getContentResolver().call(Uri.parse(url), provider, Uri.parse(url).getLastPathSegment(), extras);
        java.lang.reflect.Method save = KeptOriginal.class.getDeclaredMethod("save", Context.class, File.class, Uri.class);
        save.setAccessible(true);
        return (Boolean) save.invoke(null, context, kept, Uri.parse(url));
    }

    /** Cloud storage takes the original, though it can neither flush a file nor cut it. */
    @Test public void aProviderWithoutARealFileTakesTheOriginal() throws Exception {
        String url = file("cloud", new byte[0]);
        assertTrue("saved", saved(url, "proxy", 0));
        assertArrayEquals("all of it", damaged, content(url));
    }

    /** The message stays when only a part of the original arrived, also when the provider does not say so. */
    @Test public void anOriginalThatDidNotArriveIsNotSaved() throws Exception {
        assertFalse("nothing taken", saved(file("none", new byte[0]), "cut", 0));
        assertFalse("cut short", saved(file("short", new byte[0]), "cut", 100000));
        String url = file("lost", new byte[0]);
        assertFalse("lost without a word", saved(url, "lose", 100000));
        assertFalse("VOID: all of it arrived", Arrays.equals(damaged, content(url)));
    }

    @Test public void aPickedFileOpensAndStaysAsItIs() throws Exception {
        String url = file("picked", damaged);
        choose(url);
        assertEquals(url, NativeLib.getCurrentFilename());
        assertArrayEquals("not changed by Open", damaged, content(url));
        staysBehindTheSaves(url);
    }

    @Test public void theStateOfTheStartOpens() throws Exception {
        String url = file("start", damaged);
        close();
        UnsavedState.discard(context);
        EmuApplication.getSettings().putString("lastDocument", url);
        start();
        assertEquals("another calculator is open", url, NativeLib.getCurrentFilename());
        assertArrayEquals("not changed by the start", damaged, content(url));
        staysBehindTheSaves(url);
    }

    /** The calculator is used, Home saves over the file, and Android ends the app: the file as it was is still in the app. */
    private void staysBehindTheSaves(String url) throws Exception {
        works();
        EmuApplication.getSettings().putBoolean("settings_autosave", true);
        EmuApplication.getSettings().putString("lastDocument", url);
        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });
        assertFalse("VOID: leaving did not save", Arrays.equals(damaged, content(url)));
        isKept();
        assertTrue("the user is told", told(10000));
        AccessibilityNodeInfo ok = find(context.getString(android.R.string.ok));
        assertTrue("OK", ok != null && ok.performAction(AccessibilityNodeInfo.ACTION_CLICK));
        SystemClock.sleep(1000);
        for (int i = 0; i < 2; i++) {
            close();
            start();
            assertFalse("told once", told(4000));
            isKept();
            works();
        }
    }

    private void isKept() throws Exception {
        assertEquals("originals kept", 1, originals().length);
        try (InputStream in = new java.io.FileInputStream(originals()[0])) {
            assertArrayEquals("the file as it was", damaged, all(in));
        }
    }

    private void works() throws Exception {
        Bitmap before = currentDisplay();
        TypedKeys.press(activity, 150, 300, '9', '7', 13);
        assertFalse("the calculator runs", before.sameAs(currentDisplay()));
    }

    private Bitmap currentDisplay() throws Exception {
        return TestDisplay.settled(() -> ui(() -> TypedKeys.view(activity).getBitmap().copy(Bitmap.Config.ARGB_8888, false)));
    }
}
