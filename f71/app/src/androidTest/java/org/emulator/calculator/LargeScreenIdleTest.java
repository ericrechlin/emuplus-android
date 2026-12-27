// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import android.os.SystemClock;
import android.util.Log;
import android.view.KeyEvent;

import androidx.lifecycle.Lifecycle;
import androidx.test.core.app.ActivityScenario;
import androidx.test.ext.junit.runners.AndroidJUnit4;

import org.emulator.seventy.one.MainActivity;
import org.emulator.seventy.one.R;
import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.lang.reflect.Method;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

/** The Large Screen paints when something changed on it, at once, and not without a pause while the calculator waits. */
@RunWith(AndroidJUnit4.class)
public class LargeScreenIdleTest {
    private ActivityScenario<MainActivity> scenario;

    @Before public void start() {
        scenario = ActivityScenario.launch(MainActivity.class);
        SystemClock.sleep(3000);
        newCalculator();
    }

    @After public void end() {
        SavedState.onMain(a -> NativeLib.onFileClose());
        scenario.close();
    }

    private static void newCalculator() {
        SavedState.onMain(a -> {
            Method make = MainActivity.class.getDeclaredMethod("newFileFromKML", String.class, String.class, boolean.class);
            make.setAccessible(true);
            make.invoke(a, "real71b-terminal.kml", null, false);
        });
        await("Memory Lost", 30000);
        SystemClock.sleep(2000);
    }

    private static String screen() {
        final String[] text = {null};
        SavedState.onMain(a -> text[0] = LargeScreen.screenText());
        return text[0] == null ? "" : text[0];
    }

    private static void await(String wanted, long ms) {
        for (long end = SystemClock.uptimeMillis() + ms; !screen().contains(wanted) && SystemClock.uptimeMillis() < end; ) SystemClock.sleep(50);
        String now = screen();
        assertTrue("the screen shows " + wanted + ": " + now.trim(), now.contains(wanted));
    }

    /** Types as the keyboard on the screen does; the next key goes when the screen shows the one before. */
    private static void type(String text) {
        for (char c : text.toCharArray()) {
            String was = screen();
            SavedState.onMain(a -> ((MainScreenView) a.findViewById(R.id.main_screen_view)).processCharInput(c));
            for (int i = 0; i < 60 && screen().equals(was); i++) SystemClock.sleep(50);
            SystemClock.sleep(80);
        }
    }

    private static void press(int keyCode) {
        SavedState.onMain(a -> ((MainScreenView) a.findViewById(R.id.main_screen_view)).processKeyCodeInput(keyCode));
    }

    /** A program that writes the numbers 1 to 60, faster than the screen is painted; the numbers on the screen at the end. */
    private static String numbers() {
        type("DELAY 0,0\n");
        type("10 FOR I=1 TO 60\n");
        type("20 DISP I\n");
        type("30 NEXT I\n");
        type("RUN\n");
        String was = "";
        for (int same = 0, i = 0; same < 12 && i < 240; i++, SystemClock.sleep(250)) {
            String now = screen();
            same = now.equals(was) && now.contains("60") ? same + 1 : 0;
            was = now;
        }
        StringBuilder found = new StringBuilder();
        String[] rows = was.split("\n");
        // the last row is the calculator's own line, which still holds the last number
        for (int i = 0; i < rows.length - 1; i++) if (rows[i].trim().matches("[0-9]+")) found.append(rows[i].trim()).append(' ');
        return found.toString().trim();
    }

    /** The end of 1 2 3 ... 60, without a gap, at least 15 numbers. */
    private static void complete(String numbers) {
        String all = "";
        for (int i = 1; i <= 60; i++) all += (i > 1 ? " " : "") + i;
        assertTrue("the last numbers, none missing: " + numbers, all.endsWith(numbers) && numbers.split(" ").length >= 15);
    }

    private static long count(String what) {
        Matcher m = Pattern.compile(Pattern.quote(what) + " ([0-9]+)").matcher(LargeScreen.counters());
        return m.find() ? Long.parseLong(m.group(1)) : 0;
    }

    /** Paints in five seconds in which nothing happens: the blink of the cursor makes two a second. */
    private static void idle(String when) {
        SystemClock.sleep(2000);
        long before = count("paints");
        SystemClock.sleep(5000);
        long n = count("paints") - before;
        Log.i("LargeScreenIdle", when + ": " + n + " paints in 5 s; " + LargeScreen.counters());
        assertTrue(when + ": " + n + " paints in 5 s", n <= 12);
    }

    @Test public void resizeAndLeaveTogether() {
        int next = LargeScreen.getSizeIndex() == 0 ? 1 : 0;
        SavedState.onMain(a -> {
            Method resize = MainActivity.class.getDeclaredMethod("largeScreenCommand", int.class, int.class);
            resize.setAccessible(true);
            resize.invoke(a, LargeScreen.COMMAND_SIZE, next);
            // The completion callback cannot run until this UI turn ends.
            android.app.Instrumentation tests = androidx.test.platform.app.InstrumentationRegistry.getInstrumentation();
            tests.callActivityOnPause(a);
            try {
                assertEquals(next, LargeScreen.getSizeIndex());
                assertEquals(next, a.getSharedPreferences("large_screen", 0).getInt("Size", -1));
            } finally {
                tests.callActivityOnResume(a);
            }
        });
        scenario.recreate();
        assertTrue(NativeLib.isDocumentAvailable());
        assertEquals(next, LargeScreen.getSizeIndex());
    }

    @Test public void itPaintsOnlyChanges() {
        idle("after the start");
        type("578");
        await(">578", 5000);
        idle("after typing");
    }

    /** The arrow keys change the place of the cursor and no text: the change itself asks for the paint, not the timer. */
    @Test public void theCursorMovesAtOnce() {
        type("12345");
        await(">12345", 5000);
        for (int i = 0; i < 4; i++) {
            SystemClock.sleep(1000);
            long before = count("VideoChanged");
            press(i % 2 == 0 ? KeyEvent.KEYCODE_DPAD_LEFT : KeyEvent.KEYCODE_DPAD_RIGHT);
            long start = SystemClock.uptimeMillis();
            while (count("VideoChanged") == before && SystemClock.uptimeMillis() < start + 3000) SystemClock.sleep(5);
            Log.i("LargeScreenIdle", "arrow " + i + ": asked for a paint after " + (SystemClock.uptimeMillis() - start) + " ms");
            assertTrue("arrow " + i + " asks for a paint", count("VideoChanged") > before);
        }
    }

    /** A new calculator that shows the same as the one before, and the way back from the background. */
    @Test public void itIsDrawnAgain() {
        for (int i = 0; i < 2; i++) {
            long before = count("full");
            newCalculator();
            assertTrue("the new calculator is drawn", count("full") > before);
        }
        type("57");
        await(">57", 5000);
        String was = screen();
        long before = count("full");
        scenario.moveToState(Lifecycle.State.CREATED);
        SystemClock.sleep(1000);
        scenario.moveToState(Lifecycle.State.RESUMED);
        SystemClock.sleep(2000);
        Log.i("LargeScreenIdle", "back from the background: " + (count("full") - before) + " full paints");
        assertEquals("the screen after the background", was, screen());
    }

    @Test public void aProgramShowsEveryLine() {
        String numbers = numbers();
        Log.i("LargeScreenIdle", "numbers: " + numbers);
        complete(numbers);
    }
}
