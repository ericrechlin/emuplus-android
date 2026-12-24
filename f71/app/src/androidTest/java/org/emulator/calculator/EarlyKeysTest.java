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

/** Keys typed on a new HP-71B while it still sets up its memory, before it shows Memory Lost. */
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
