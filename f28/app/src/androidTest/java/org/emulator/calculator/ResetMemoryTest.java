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

import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.os.SystemClock;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.After;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/** The HP-28C keeps its memory when it is paused for the first time after a reset, as when the app is left. */
@RunWith(AndroidJUnit4.class)
public class ResetMemoryTest {
    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();
    private Activity activity;

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    @After public void finish() throws Exception {
        if (activity != null) ui(() -> { activity.finish(); return null; });
        SystemClock.sleep(1000);
        UnsavedState.discard(instrumentation.getTargetContext());
        EmuApplication.getSettings().putString("lastDocument", "");
    }

    /** A reset calculator with ten numbers, a 20 by 20 matrix (3 KB, more than its own 2 KB hold) and their count. */
    private Bitmap filled(boolean paused) throws Exception {
        ui(() -> { NativeLib.onViewReset(); return null; });
        SystemClock.sleep(4000);
        // a slow computer: the calculator may not take keys yet. It does when CLEAR leaves the same empty display twice.
        Bitmap before = null, now = null;
        for (int i = 0; i < 8 && (now == null || !now.sameAs(before)); i++) {
            before = now;
            TypedKeys.press(activity, 100, 250, 'C', 'L', 'E', 'A', 'R', 13);
            SystemClock.sleep(1000);
            now = TestDisplay.settled(this::lcd);
        }
        assertTrue("VOID: the calculator does not take keys", now.sameAs(before));
        for (int i = 0; i < 10; i++) {
            before = now;
            TypedKeys.press(activity, 100, 250, '1', '0' + i, 13);
            now = TestDisplay.settled(this::lcd);
            assertFalse("VOID: number " + (10 + i) + " did not arrive", now.sameAs(before));
        }
        TypedKeys.press(activity, 100, 250, '2', '0', 13, 'I', 'D', 'N', 13);
        SystemClock.sleep(2500);
        Bitmap matrix = TestDisplay.settled(this::lcd);
        assertFalse("VOID: the matrix did not arrive", matrix.sameAs(now));
        if (paused) assertTrue("a copy is written: the calculator is paused for it",
                ui(() -> NativeLib.keepState(new java.io.File(activity.getCacheDir(), "paused.state").getPath())));
        SystemClock.sleep(2500);
        TypedKeys.press(activity, 100, 250, 'D', 'E', 'P', 'T', 'H', 13);
        SystemClock.sleep(1000);
        Bitmap counted = TestDisplay.settled(this::lcd);
        assertFalse("DEPTH shows its result", counted.sameAs(matrix));
        TestDisplay.save(activity, paused ? "reset-with-a-pause" : "reset-without-a-pause", counted);
        // ten numbers and the matrix: with 11 typed in place of the count the display is the same
        TypedKeys.press(activity, 100, 250, 'D', 'R', 'O', 'P', 13);
        SystemClock.sleep(1000);
        TypedKeys.press(activity, 100, 250, '1', '1', 13);
        SystemClock.sleep(1000);
        boolean eleven = TestDisplay.settled(this::lcd).sameAs(counted);
        android.util.Log.i("TestResult", "28C reset, " + (paused ? "with" : "without") + " a pause: DEPTH is " + (eleven ? "11" : "NOT 11"));
        assertTrue((paused ? "after the pause" : "VOID: before any pause") + " ten numbers and the matrix are on the stack", eleven);
        return counted;
    }

    private Bitmap lcd() throws Exception {
        return ui(() -> TypedKeys.view(activity).getBitmap().copy(Bitmap.Config.ARGB_8888, false));
    }

    @Test public void theFirstPauseAfterAResetKeepsTheMemory() throws Exception {
        UnsavedState.discard(instrumentation.getTargetContext());
        EmuApplication.getSettings().putString("lastDocument", "");
        activity = instrumentation.startActivitySync(new Intent("org.emuplus.action.NEW_FACE").putExtra("script", "real28c-adaptive.kml")
                .setClassName(instrumentation.getTargetContext().getPackageName(), "org.emulator.twenty.eight.MainActivity")
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
        long deadline = SystemClock.uptimeMillis() + 30000;
        while (!ui(NativeLib::isDocumentAvailable)) {
            assertTrue("the calculator is open", SystemClock.uptimeMillis() < deadline);
            SystemClock.sleep(100);
        }
        SystemClock.sleep(4000);
        Bitmap expected = filled(false), paused = filled(true);
        assertTrue("the display is the same with a pause and without one", paused.sameAs(expected));
    }
}
