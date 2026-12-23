package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertTrue;

import android.util.Log;

import androidx.test.core.app.ActivityScenario;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.emulator.seventy.one.MainActivity;
import org.junit.Assume;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.File;
import java.util.Arrays;

/**
 * The Large Screen keeps what it shows when the calculator is saved, closed and
 * opened again: J-F Garnier's Reversi draws its board and takes a
 * move, the state is saved, the document closed and opened, and the board is
 * on the screen row for row as before. Reversi is not part of the repository:
 * pass its path with -e reversi PATH (a file the app can read, such as one in
 * its external files directory); the test replaces the running document, so it
 * also needs -e allowNewDocument true.
 */
@RunWith(AndroidJUnit4.class)
public class LargeScreenResumeTest {
    private static final String TAG = "LargeScreenResume";

    /**
     * Presses the button with this id in a dialog window of the app, if one is shown; true when it did.
     * Espresso is not used: it waits for the app to be idle, and a running calculator never is.
     */
    private static boolean pressDialogButton(int id) {
        final boolean[] pressed = {false};
        InstrumentationRegistry.getInstrumentation().runOnMainSync(() -> {
            try {
                Class<?> global = Class.forName("android.view.WindowManagerGlobal");
                Object instance = global.getMethod("getInstance").invoke(null);
                java.lang.reflect.Field field = global.getDeclaredField("mViews");
                field.setAccessible(true);
                @SuppressWarnings("unchecked")
                java.util.List<android.view.View> views = new java.util.ArrayList<>((java.util.List<android.view.View>) field.get(instance));
                for (int i = views.size() - 1; i >= 0 && !pressed[0]; --i) {
                    android.view.View button = views.get(i).findViewById(id);
                    if (button != null && button.isShown() && button.isEnabled()) pressed[0] = button.performClick();
                }
            } catch (ReflectiveOperationException e) {
                throw new AssertionError(e);
            }
        });
        return pressed[0];
    }

    /** The text of the app's dialogs that are open. */
    private static String dialogText() {
        StringBuilder text = new StringBuilder();
        try {
            Class<?> global = Class.forName("android.view.WindowManagerGlobal");
            java.lang.reflect.Field field = global.getDeclaredField("mViews");
            field.setAccessible(true);
            for (Object v : (java.util.List<?>) field.get(global.getMethod("getInstance").invoke(null))) {
                android.view.View message = ((android.view.View) v).findViewById(android.R.id.message);
                if (message instanceof android.widget.TextView) text.append(((android.widget.TextView) message).getText()).append('\n');
            }
        } catch (ReflectiveOperationException e) { throw new AssertionError(e); }
        return text.toString();
    }

    private static boolean pressDialogButton(int id, long ms) throws InterruptedException {
        long until = System.currentTimeMillis() + ms;
        do {
            if (pressDialogButton(id)) return true;
            Thread.sleep(200);
        } while (System.currentTimeMillis() < until);
        return false;
    }

    private static void dismissDialogIfShown() throws InterruptedException {
        pressDialogButton(android.R.id.button2, 1500);
    }

    private static MainActivity activity;

    /** On the main thread, without ActivityScenario.onActivity: that waits for the app to be idle first. */
    private interface OnActivity { void run(MainActivity a); }

    private static void onMain(OnActivity action) {
        InstrumentationRegistry.getInstrumentation().runOnMainSync(() -> action.run(activity));
    }

    private static void type(ActivityScenario<MainActivity> scenario, String text) throws InterruptedException {
        for (char c : text.toCharArray()) {
            onMain(a -> {
                VirtualKeyMapper.MappedKey k = VirtualKeyMapper.resolve(c);
                assertNotNull("key for " + (int) c, k);
                assertTrue("key " + (int) c, NativeLib.keyTap(k.vk, k.shift));
            });
            Thread.sleep(80);
        }
    }

    private static String screen(ActivityScenario<MainActivity> scenario) {
        final String[] text = {null};
        onMain(a -> text[0] = LargeScreen.screenText());
        return text[0] == null ? "" : text[0];
    }

    private static boolean waitFor(ActivityScenario<MainActivity> scenario, String want, long ms) throws InterruptedException {
        long until = System.currentTimeMillis() + ms;
        while (System.currentTimeMillis() < until) {
            if (screen(scenario).contains(want)) return true;
            Thread.sleep(250);
        }
        Log.i(TAG, "not on the screen: " + want + "\n" + screen(scenario));
        return false;
    }

    /** The rows of the loop display: the screen without its last row, the internal screen. */
    private static String[] glass(String text) {
        String[] rows = text.split("\n", -1);
        String[] glass = Arrays.copyOf(rows, Math.max(0, rows.length - 1));
        for (int i = 0; i < glass.length; i++) glass[i] = glass[i].replaceAll("\\s+$", "");
        return glass;
    }

    private static int boardRows(String[] rows) {
        int n = 0;
        for (String r : rows) if (r.contains("|--|--|--|--|--|--|--|--|")) ++n;
        return n;
    }

    @Test
    public void reversiBoardSurvivesSaveAndOpen() throws Exception {
        android.os.Bundle args = InstrumentationRegistry.getArguments();
        Assume.assumeTrue("true".equals(args.getString("allowNewDocument")));
        String reversi = args.getString("reversi");
        Assume.assumeTrue("-e reversi PATH names reversi.b71", reversi != null);
        assertTrue("reversi.b71 is not readable at " + reversi, new File(reversi).canRead());
        try (ActivityScenario<MainActivity> scenario = ActivityScenario.launch(MainActivity.class)) {
            Log.i(TAG, "launched");
            Thread.sleep(1500);
            dismissDialogIfShown();
            Log.i(TAG, "first dialog handled");
            final String[] folder = {null};
            SavedState.onMain(a -> {
                activity = a;
                folder[0] = NativeLib.getEmuDirectory();
                try {
                    java.lang.reflect.Method m = MainActivity.class.getDeclaredMethod("newFileFromKML", String.class, String.class);
                    m.setAccessible(true);
                    m.invoke(a, "real71b-terminal.kml", null);
                } catch (ReflectiveOperationException e) {
                    throw new AssertionError(e);
                }
            });
            Log.i(TAG, "new Large Screen calculator");
            dismissDialogIfShown();
            assertTrue("the firmware has started", waitFor(scenario, "Memory Lost", 30000));
            onMain(a -> assertTrue("a Large Screen calculator", NativeLib.isDocumentAvailable() && LargeScreen.isActive()));

            // File, Load Program: the loader runs on its own thread and waits for the OK of its report
            Thread loader = new Thread(() -> LargeScreen.loadProgram(new String[]{reversi}), "LoadProgram");
            loader.start();
            Log.i(TAG, "loading " + reversi);
            Thread.sleep(3000);
            onMain(a -> Log.i(TAG, "the report says: " + dialogText()));
            assertTrue("the report of the load", pressDialogButton(android.R.id.button1, 30000));
            Log.i(TAG, "load report answered");
            loader.join(30000);
            Log.i(TAG, "loader done: " + !loader.isAlive());
            Thread.sleep(500);

            type(scenario, "RUN \"REVERSI\"\n");
            Log.i(TAG, "RUN typed");
            assertTrue("Reversi starts", waitFor(scenario, "rules", 30000));
            for (String prompt : new String[]{"(M/P)", "your name", "(P/D)", "go first", "YOUR MOVE"}) {
                Thread.sleep(700);
                type(scenario, "\n");
                assertTrue("prompt " + prompt, waitFor(scenario, prompt, 30000));
            }
            Thread.sleep(1000);
            type(scenario, "3,5\n");
            assertTrue("Reversi moves", waitFor(scenario, "I MOVE IN", 60000));
            Thread.sleep(3000);
            String[] before = glass(screen(scenario));
            Log.i(TAG, "before the save:\n" + String.join("\n", before));
            assertTrue("the board before the save", boardRows(before) >= 8);

            File state = new File(InstrumentationRegistry.getInstrumentation().getTargetContext().getFilesDir(), "resume-test.e71");
            final int[] result = {0, 0};
            onMain(a -> {
                result[0] = NativeLib.onFileSaveAs(state.getAbsolutePath());
                NativeLib.onFileClose();
            });
            assertEquals("saved", 1, result[0]);
            Thread.sleep(1500);
            onMain(a -> {
                result[1] = NativeLib.onFileOpen(state.getAbsolutePath(), folder[0]);
                try {                                               // as the app does after File, Open
                    java.lang.reflect.Method m = MainActivity.class.getDeclaredMethod("refreshAfterNativeChange");
                    m.setAccessible(true);
                    m.invoke(a);
                } catch (ReflectiveOperationException e) {
                    throw new AssertionError(e);
                }
            });
            assertEquals("opened", 1, result[1]);
            assertTrue("the board after opening", waitFor(scenario, "I MOVE IN", 15000));
            Thread.sleep(2000);
            String[] after = glass(screen(scenario));
            Log.i(TAG, "after opening:\n" + String.join("\n", after));
            assertTrue("the board rows after opening", boardRows(after) >= 8);
            assertEquals("the screen row for row", String.join("\n", before), String.join("\n", after));

            onMain(a -> NativeLib.onFileClose());     // the test document is not kept
            //noinspection ResultOfMethodCallIgnored
            state.delete();
        }
    }
}
