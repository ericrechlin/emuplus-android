// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.

package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import android.app.Instrumentation;
import android.content.Intent;
import android.os.SystemClock;
import android.util.Log;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.InputStream;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.List;

/**
 * HP 38G to 50g: File, Open of a calculator whose faceplate is gone, such as one of the photo package that is not
 * installed. It opens with another faceplate of the same calculator, and the number on its stack is still there.
 */
@RunWith(AndroidJUnit4.class)
public class MissingFaceTest {
    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();
    private android.app.Activity activity;

    private <T> T onMain(java.util.concurrent.Callable<T> call) throws Exception {
        java.util.concurrent.FutureTask<T> task = new java.util.concurrent.FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    private Method method(String name, Class<?>... types) throws Exception {
        Method m = activity.getClass().getDeclaredMethod(name, types);
        m.setAccessible(true);
        return m;
    }

    /** A new calculator with this bundled faceplate, as the list of the app opens it. */
    private void make(String kml) throws Exception {
        onMain(() -> {
            method("extractKMLScripts").invoke(activity);
            Field scripts = activity.getClass().getDeclaredField("kmlScripts");
            scripts.setAccessible(true);
            for (Object item : (List<?>) scripts.get(activity)) {
                Field name = item.getClass().getDeclaredField("filename"), folder = item.getClass().getDeclaredField("folder");
                name.setAccessible(true);
                folder.setAccessible(true);
                if (!kml.equals(name.get(item))) continue;
                assertTrue(kml + " is prepared", (Boolean) method("prepareSkin", item.getClass()).invoke(activity, item));
                method("newFileFromKML", String.class, String.class, boolean.class).invoke(activity, kml, folder.get(item), false);
                return null;
            }
            throw new AssertionError("no faceplate " + kml);
        });
        SystemClock.sleep(8000);   // the calculator starts
        // Try To Recover Memory? NO (not on the 40gs), and then OK for Memory Clear, before which the calculator takes no digits
        TypedKeys.press(activity, 150, 4000, kml.startsWith("real40gs") ? new int[]{117} : new int[]{117, 117});
        assertTrue(kml + " is open", NativeLib.isDocumentAvailable());
    }

    private String stack() throws Exception {
        // the clipboard keeps its text: emptied first, a copy that fails gives nothing and not the number from before
        onMain(() -> {
            ((android.content.ClipboardManager) activity.getSystemService(android.content.Context.CLIPBOARD_SERVICE))
                    .setPrimaryClip(android.content.ClipData.newPlainText("", ""));
            NativeLib.onStackCopy();
            return null;
        });
        SystemClock.sleep(500);
        return onMain(() -> (String) method("clipboardPasteText").invoke(activity));
    }

    private void shell(String command) throws Exception {
        try (InputStream in = new android.os.ParcelFileDescriptor.AutoCloseInputStream(instrumentation.getUiAutomation().executeShellCommand(command))) {
            while (in.read() != -1) ;
        }
    }

    private byte[] read(String uri) throws Exception {
        try (InputStream in = instrumentation.getTargetContext().getContentResolver().openInputStream(android.net.Uri.parse(uri))) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buffer = new byte[8192];
            for (int n; (n = in.read(buffer)) > 0; ) out.write(buffer, 0, n);
            return out.toByteArray();
        }
    }

    /** The saved calculator with another faceplate in it: its name, and its folder in the settings at the end. */
    private static byte[] withFace(byte[] state, String kml, String folder, String gone) throws Exception {
        int length = nameLength(state);
        assertTrue("the name of the faceplate has " + length + " characters", length > 4 && length < 256);
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        out.write(state, 0, 16);
        byte[] name = kml.getBytes(StandardCharsets.ISO_8859_1);
        out.write(ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN).putInt(name.length).array());
        out.write(name);
        String rest = new String(state, 20 + length, state.length - 20 - length, StandardCharsets.ISO_8859_1);
        String id = new File(folder).getName();
        assertTrue("the folder of the faceplate is in the settings of the file", rest.contains(id));
        out.write(rest.replace(id, gone).getBytes(StandardCharsets.ISO_8859_1));
        return out.toByteArray();
    }

    private void openWithout(String made, String missing, String wanted) throws Exception {
        make(made);
        byte[] fresh = memory(), freshLater = memory();
        TypedKeys.press(activity, 120, 250, '1', '2', '3', '4', '5', 13);
        SystemClock.sleep(1500);
        boolean rpn = !made.startsWith("real40gs");   // the 38G to 40gs have no stack to copy: there the memory alone is the proof
        String before = rpn ? stack() : "";
        if (rpn) assertEquals("the number is on the stack", "12345", before.trim());   // empty when a message of the phone lies over the app
        shell("screencap -p /data/local/tmp/typed-" + made + ".png");
        byte[] typed = memory(), typedLater = memory();
        int none = numbers(fresh), one = numbers(typed);
        Log.i("MissingFace", made + ": 12345 is " + none + " times in the new calculator, " + one + " times after typing it, stack '" + before.trim() + "'");
        assertTrue(made + ": the number is in the calculator", one > none);
        File file = LocalFileProvider.file(instrumentation.getTargetContext(), "face-" + System.nanoTime() + ".e48");
        String uri = "content://" + LocalFileProvider.AUTHORITY + "/" + file.getName();
        String folder = NativeLib.getEmuDirectory();
        Method save = method("saveDocument", Intent.class, Runnable.class);
        onMain(() -> save.invoke(activity, new Intent().setData(android.net.Uri.parse(uri))
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION), null));
        SystemClock.sleep(1500);
        byte[] state = withFace(read(uri), missing, folder, "95c166ffaa5e923687dc");
        onMain(() -> NativeLib.onFileClose());
        // The provider belongs to the test app, and so do its files: they are reached through it only.
        try (java.io.OutputStream out = instrumentation.getTargetContext().getContentResolver().openOutputStream(android.net.Uri.parse(uri), "rwt")) { out.write(state); }
        byte[] written = read(uri);
        assertTrue("the file is the changed one", java.util.Arrays.equals(state, written));
        assertEquals("the faceplate in the file", missing, new String(written, 20, nameLength(written), StandardCharsets.ISO_8859_1));

        onMain(() -> method("onFileOpen", String.class, Intent.class, String.class).invoke(activity, uri, null, null));
        SystemClock.sleep(2500);
        assertTrue(missing + ": the calculator opens", NativeLib.isDocumentAvailable());
        assertEquals("instead of " + missing, wanted, NativeLib.getCurrentKml());
        String after = rpn ? stack() : "";
        byte[] opened = memory();
        Log.i("MissingFace", missing + " -> " + NativeLib.getCurrentKml() + ", stack " + before.trim() + " -> " + after.trim());
        assertEquals("the stack", before, after);
        assertTrue("the number is in the calculator: " + numbers(opened) + " times, " + one + " before", numbers(opened) > none);
        assertTrue("the memory has the typed number", kept(fresh, freshLater, typed, typedLater, opened));
        assertTrue("the calculator from before the typing would pass", !kept(fresh, freshLater, typed, typedLater, freshLater));
    }

    /**
     * Whether a calculator has what was typed: of the bytes that the typing changed, without those that change by
     * themselves, such as the clock, most are as after the typing and few as before it.
     */
    private static boolean kept(byte[] fresh, byte[] freshLater, byte[] typed, byte[] typedLater, byte[] now) {
        int changed = 0, asTyped = 0, asFresh = 0, length = now.length;
        for (byte[] b : new byte[][]{fresh, freshLater, typed, typedLater}) length = Math.min(length, b.length);
        for (int i = 0; i < length; i++) {
            if (fresh[i] == typed[i] || fresh[i] != freshLater[i] || typed[i] != typedLater[i]) continue;
            changed++;
            if (now[i] == typed[i]) asTyped++;
            if (now[i] == fresh[i]) asFresh++;
        }
        Log.i("MissingFace", "the typing changed " + changed + " of " + length + " bytes: " + asTyped + " are as typed, " + asFresh + " as before it");
        return changed >= 5 && asTyped > 3 * asFresh && asTyped > changed / 2;
    }

    /** How often 12345 is in the memory: a number has its digits from the last to the first, one in each byte of the file. */
    private static int numbers(byte[] memory) {
        int count = 0;
        for (int i = 0; i + 5 < memory.length; i++)
            if (memory[i] == 5 && memory[i + 1] == 4 && memory[i + 2] == 3 && memory[i + 3] == 2 && memory[i + 4] == 1) count++;
        return count;
    }

    /** The calculator as it is saved, without the name of the faceplate. */
    private byte[] memory() throws Exception {
        File file = LocalFileProvider.file(instrumentation.getTargetContext(), "memory-" + System.nanoTime() + ".e48");
        String uri = "content://" + LocalFileProvider.AUTHORITY + "/" + file.getName();
        assertEquals("saved", 1, (int) onMain(() -> NativeLib.onFileSaveAs(uri)));
        byte[] state = read(uri);
        SystemClock.sleep(1200);
        return java.util.Arrays.copyOfRange(state, 20 + nameLength(state), state.length);
    }

    private static int nameLength(byte[] state) {
        return ByteBuffer.wrap(state, 16, 4).order(ByteOrder.LITTLE_ENDIAN).getInt();
    }

    @Test public void itOpensWithAnotherFaceplateOfTheSameCalculator() throws Exception {
        Intent launch = new Intent().setClassName(instrumentation.getTargetContext().getPackageName(), "org.emulator.forty.eight.MainActivity");
        launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        activity = instrumentation.startActivitySync(launch);
        SystemClock.sleep(3000);
        boolean photos = true;
        try {
            instrumentation.getTargetContext().getPackageManager().getPackageInfo("org.emuplus.photos", 0);
        } catch (android.content.pm.PackageManager.NameNotFoundException none) { photos = false; }
        assertTrue("this test needs a device without the photo package", !photos);
        StringBuilder bad = new StringBuilder();
        String[][] cases = {{"real48gii-adaptive.kml", "real48gii-lc.kml"}, {"real50g-adaptive.kml", "real50g-xxxl.kml"},
                {"real49gp-adaptive.kml", "real49gp-xxxl.kml"}, {"real40gs-adaptive.kml", "real40gs-l.kml"}};
        // every case runs, also after one that failed
        for (String[] c : cases) try { openWithout(c[0], c[1], c[0]); } catch (Throwable t) {
            Log.i("MissingFace", c[1] + ": FAIL " + t);
            bad.append(c[1]).append(": ").append(t.getMessage()).append('\n');
        }
        onMain(() -> NativeLib.onFileClose());
        assertEquals("", bad.toString());
    }
}
