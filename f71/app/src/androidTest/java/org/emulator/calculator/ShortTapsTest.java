// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import static org.junit.Assert.assertEquals;

import android.app.Instrumentation;
import android.content.Intent;
import android.os.SystemClock;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.emulator.seventy.one.MainActivity;
import org.junit.After;
import org.junit.Test;
import org.junit.runner.RunWith;

/** Short taps on the digit keys of the faceplate: each digit arrives once and in its place, however short the tap. */
@RunWith(AndroidJUnit4.class)
public class ShortTapsTest {
    private static final String DIGITS = "13579246801472583690";
    private static final int[] KEYS = {411, 311, 312, 313, 211, 212, 213, 111, 112, 113};     // 0 to 9
    private static final int TIMES = 3, STEP = 250;     // ms from tap to tap
    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();

    @After public void finish() throws Exception {
        SavedState.onMain(a -> { NativeLib.onFileClose(); a.finish(); });
        UnsavedState.discard(instrumentation.getTargetContext());
        EmuApplication.getSettings().putString("lastDocument", "");
    }

    @Test public void noneIsLostOrDoubled() throws Exception {
        UnsavedState.discard(instrumentation.getTargetContext());
        EmuApplication.getSettings().putString("lastDocument", "");
        MainActivity activity = (MainActivity) instrumentation.startActivitySync(
                new Intent(instrumentation.getTargetContext(), MainActivity.class)
                        .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
        SystemClock.sleep(5000);
        StringBuilder wrong = new StringBuilder();
        for (int held : new int[]{20, 30, 50, 80}) {
            SavedState.onMain(a -> {
                NativeLib.onFileClose();
                assertEquals("New", 1, NativeLib.onFileNew("real71b-adaptive.kml", null));
            });
            SystemClock.sleep(5000);
            int[][] places = EarlyKeysTest.places(activity, KEYS);
            StringBuilder wanted = new StringBuilder();
            long longest = 0;
            for (int time = 0; time < TIMES; time++)
                for (char digit : DIGITS.toCharArray()) {
                    int[] at = places[digit - '0'];
                    long began = SystemClock.uptimeMillis();
                    TypedKeys.touch(activity, at[0], at[1], held, 0);
                    long took = SystemClock.uptimeMillis() - began;
                    longest = Math.max(longest, took);
                    SystemClock.sleep(Math.max(0, STEP - took));
                    wanted.append(digit);
                }
            SystemClock.sleep(4000);
            String[] shown = {""};
            SavedState.onMain(a -> {
                String file = SavedState.newFile(a, "short-" + SystemClock.uptimeMillis() + ".e71");
                assertEquals("Save As", 1, NativeLib.onFileSaveAs(file));
                shown[0] = SavedState.display(SavedState.save(a)).replaceAll("[^0-9]", "");
            });
            android.util.Log.i("ShortTaps", held + " ms, the longest " + longest + " ms: " + (shown[0].contentEquals(wanted) ? "all "
                    + wanted.length() + " digits right" : "typed " + wanted + ", shown " + shown[0]));
            if (!shown[0].contentEquals(wanted)) wrong.append("; taps of ").append(held).append(" ms: typed ").append(wanted).append(", shown ").append(shown[0]);
        }
        assertEquals("lines that are not as typed", "", wrong.toString());
    }
}
