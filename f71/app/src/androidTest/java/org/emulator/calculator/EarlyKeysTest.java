// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import android.app.Instrumentation;
import android.content.Intent;
import android.os.SystemClock;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.emulator.seventy.one.MainActivity;
import org.junit.After;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;

/** Keys pressed on a new HP-71B while it still sets up its memory, before it shows Memory Lost. */
@RunWith(AndroidJUnit4.class)
public class EarlyKeysTest {
    private static final int ROUNDS = 10;
    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();

    @After public void finish() throws Exception {
        SavedState.onMain(a -> { NativeLib.onFileClose(); a.finish(); });
        UnsavedState.discard(instrumentation.getTargetContext());
        EmuApplication.getSettings().putString("lastDocument", "");
    }

    @Test public void noneOfAConnectedKeyboardIsLost() throws Exception {
        type("connected keyboard", activity -> TypedKeys.press(activity, 20, 20, '1', '2', '3', '4'));
    }

    @Test public void noneOfTheKeyboardOnTheScreenIsLost() throws Exception {
        type("keyboard on the screen", activity -> TypedKeys.write(activity, 40, "1234"));
    }

    @Test public void noneOfTheFaceplateIsLost() throws Exception {
        type("faceplate", activity -> {
            int[][] places = places(activity, 311, 312, 313, 211);      // 1, 2, 3 and 4
            for (int[] at : places) TypedKeys.touch(activity, at[0], at[1], 60, 60);
        });
    }

    /** The middles of these keys in the picture of the faceplate layout that is on the screen. */
    private static int[][] places(MainActivity activity, int... keys) {
        float[] size = new float[2];
        InstrumentationRegistry.getInstrumentation().runOnMainSync(() -> {
            MainScreenView view = TypedKeys.view(activity);
            size[0] = view.virtualSizeWidth;
            size[1] = view.virtualSizeHeight;
        });
        int[][] best = null;
        float nearest = Float.MAX_VALUE;
        for (String face : new String[]{"real71b-adaptive.face", "real71b-adaptive-full.face", "real71b-adaptive-portrait.face"}) {
            float width = 0, height = 1;
            int[][] found = new int[keys.length][];
            try (BufferedReader in = new BufferedReader(new InputStreamReader(activity.getAssets().open("calculators/" + face)))) {
                for (String line; (line = in.readLine()) != null; ) {
                    String[] w = line.trim().split("\\s+");
                    if (w[0].equals("size")) { width = Float.parseFloat(w[1]); height = Float.parseFloat(w[2]); }
                    if (w.length > 5 && w[0].equals("key"))
                        for (int i = 0; i < keys.length; i++)
                            if (w[1].equals("" + keys[i]))
                                found[i] = new int[]{(int) ((Integer.parseInt(w[2]) + Integer.parseInt(w[4]) / 2) * size[0] / width),
                                        (int) ((Integer.parseInt(w[3]) + Integer.parseInt(w[5]) / 2) * size[1] / height)};
                }
            } catch (IOException e) { throw new AssertionError(face, e); }
            float off = Math.abs(size[0] / size[1] - width / height);
            if (off < nearest) { nearest = off; best = found; }
        }
        for (int[] at : best) assertTrue("the four keys are in the layout", at != null);
        return best;
    }

    private void type(String keyboard, java.util.function.Consumer<MainActivity> typing) throws Exception {
        UnsavedState.discard(instrumentation.getTargetContext());
        EmuApplication.getSettings().putString("lastDocument", "");
        MainActivity activity = (MainActivity) instrumentation.startActivitySync(
                new Intent(instrumentation.getTargetContext(), MainActivity.class)
                        .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
        SystemClock.sleep(5000);
        StringBuilder all = new StringBuilder(), wanted = new StringBuilder();
        for (int round = 0; round < ROUNDS; round++) {
            SavedState.onMain(a -> {
                NativeLib.onFileClose();
                assertEquals("New", 1, NativeLib.onFileNew("real71b-adaptive.kml", null));
            });
            typing.accept(activity);
            SystemClock.sleep(4000);
            String[] shown = {""};
            for (long end = SystemClock.uptimeMillis() + 10000; !shown[0].endsWith("1234") && SystemClock.uptimeMillis() < end; )  {
                SavedState.onMain(a -> {
                    String file = SavedState.newFile(a, "early-" + SystemClock.uptimeMillis() + ".e71");
                    assertEquals("Save As", 1, NativeLib.onFileSaveAs(file));
                    shown[0] = SavedState.display(SavedState.save(a));
                });
                SystemClock.sleep(300);
            }
            all.append(shown[0].replaceAll("[^0-9]", "")).append(' ');
            wanted.append("1234 ");
        }
        android.util.Log.i("EarlyKeys", keyboard + ": typed in " + ROUNDS + " new calculators: " + all);
        assertEquals("the digits of each new calculator", wanted.toString(), all.toString());
    }
}
