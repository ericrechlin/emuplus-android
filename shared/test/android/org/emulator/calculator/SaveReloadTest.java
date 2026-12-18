// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.

package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNotEquals;
import static org.junit.Assert.assertTrue;

import android.app.Instrumentation;
import android.content.Intent;
import android.os.SystemClock;
import android.util.Log;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.File;

/**
 * File, Save As and File, Open of the calculator of this test build: the state is saved to a
 * file, the calculator is changed, a second state is saved, the first one is opened again and
 * saved a third time. The third file must be the first one, not the second.
 */
@RunWith(AndroidJUnit4.class)
public class SaveReloadTest {
    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();

    private byte[] read(String uri) throws Exception {
        try (java.io.InputStream in = instrumentation.getTargetContext().getContentResolver().openInputStream(android.net.Uri.parse(uri))) {
            java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
            byte[] buffer = new byte[8192];
            for (int n; (n = in.read(buffer)) > 0; ) out.write(buffer, 0, n);
            return out.toByteArray();
        }
    }

    private static int differences(byte[] a, byte[] b) {
        int n = Math.abs(a.length - b.length);
        for (int i = 0; i < Math.min(a.length, b.length); i++) if (a[i] != b[i]) n++;
        return n;
    }

    /** The menu runs these on the main thread; some of them show a message. */
    private <T> T onMain(java.util.concurrent.Callable<T> call) throws Exception {
        java.util.concurrent.FutureTask<T> task = new java.util.concurrent.FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    private static void type(String keys) {
        for (char c : keys.toCharArray()) {
            NativeLib.keyDown(c);
            SystemClock.sleep(120);
            NativeLib.keyUp(c);
            SystemClock.sleep(250);
        }
        SystemClock.sleep(500);
    }

    @Test public void saveAsAndReload() throws Exception {
        String pkg = instrumentation.getTargetContext().getPackageName();
        String name = Family.is28() ? "twenty.eight" : Family.is42() ? "forty.two" : Family.is48() ? "forty.eight" : "seventy.one";
        String ext = Family.is28() ? "e28" : Family.is42() ? "e42" : Family.is48() ? "e48" : "e71";
        Intent launch = new Intent().setClassName(pkg, "org.emulator." + name + ".MainActivity");
        launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        instrumentation.startActivitySync(launch);
        long deadline = SystemClock.uptimeMillis() + 30000;
        while (!NativeLib.isDocumentAvailable() && SystemClock.uptimeMillis() < deadline) SystemClock.sleep(100);
        assertTrue("the calculator did not start", NativeLib.isDocumentAvailable());
        SystemClock.sleep(2500);

        File a = LocalFileProvider.file(instrumentation.getTargetContext(), "a-" + System.nanoTime() + "." + ext);
        File b = LocalFileProvider.file(instrumentation.getTargetContext(), "b-" + System.nanoTime() + "." + ext);
        File c = LocalFileProvider.file(instrumentation.getTargetContext(), "c-" + System.nanoTime() + "." + ext);
        String ua = "content://" + LocalFileProvider.AUTHORITY + "/" + a.getName();
        String ub = "content://" + LocalFileProvider.AUTHORITY + "/" + b.getName();
        String uc = "content://" + LocalFileProvider.AUTHORITY + "/" + c.getName();

        String folder = NativeLib.getEmuDirectory();
        type("123");
        assertEquals("Save As a", 1, (int) onMain(() -> NativeLib.onFileSaveAs(ua)));
        type("45");
        assertEquals("Save As b", 1, (int) onMain(() -> NativeLib.onFileSaveAs(ub)));
        byte[] stateA = read(ua), stateB = read(ub);
        assertTrue("state a is " + stateA.length + " bytes", stateA.length > 1000);
        assertNotEquals("typing changed nothing in the saved state", 0, differences(stateA, stateB));

        assertEquals("File, Open a", 1, (int) onMain(() -> NativeLib.onFileOpen(ua, folder)));
        SystemClock.sleep(1500);
        assertTrue("no document after File, Open", NativeLib.isDocumentAvailable());
        assertEquals("Save As c", 1, (int) onMain(() -> NativeLib.onFileSaveAs(uc)));
        byte[] stateC = read(uc);
        int toA = differences(stateC, stateA), toB = differences(stateC, stateB);
        Log.i("SaveReload", name + ": a=" + stateA.length + " b=" + stateB.length + " c=" + stateC.length
                + " differences c-a " + toA + ", c-b " + toB + ", a-b " + differences(stateA, stateB));
        assertTrue("the reloaded state is closer to b than to a (" + toA + " against " + toB + ")", toA <= toB);
        Log.i("SaveReload", name + ": RESULT PASS");
    }
}
