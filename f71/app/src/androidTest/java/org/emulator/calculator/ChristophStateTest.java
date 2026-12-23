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
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;

/**
 * A state as Christoph Giesselink's Emu71 1.19 writes it opens here. Emu71+
 * writes the same sections as 1.19 and then two of its own: the Large Screen
 * block (after an empty breakpoint list when there are no breakpoints) and, on
 * Android, the embedded settings. The test saves a calculator that has a
 * variable set, cuts the file where 1.19 ends it, opens the cut file and reads
 * the variable back. It replaces the running document, so it needs
 * -e allowNewDocument true.
 */
@RunWith(AndroidJUnit4.class)
public class ChristophStateTest {
    private static final String TAG = "ChristophState";
    private static final byte[] SCREEN_TAG = "Emu71+ Screen\u0001\u0000".getBytes(StandardCharsets.ISO_8859_1);

    private static MainActivity activity;

    private interface OnActivity { void run(MainActivity a); }

    /** On the main thread, without ActivityScenario.onActivity: that waits for the app to be idle first. */
    private static void onMain(OnActivity action) {
        InstrumentationRegistry.getInstrumentation().runOnMainSync(() -> action.run(activity));
    }

    /** Presses the button with this id in a dialog of the app, if one is shown within ms. */
    private static boolean pressDialogButton(int id, long ms) throws InterruptedException {
        long until = System.currentTimeMillis() + ms;
        do {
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
            if (pressed[0]) return true;
            Thread.sleep(200);
        } while (System.currentTimeMillis() < until);
        return false;
    }

    /** Types text. keyTap() reports a key the ROM did not scan within its wait (the ROM is still
     *  busy, as just after ON); such a key usually lands a little later. So the test waits for its
     *  echo on the screen, and presses it again only if none comes within 3 s. */
    private static void type(String text) throws InterruptedException {
        for (char c : text.toCharArray()) {
            boolean landed = false;
            for (int attempt = 0; attempt < 3 && !landed; ++attempt) {
                final String before = screen();
                final boolean[] taken = {false};
                onMain(a -> {
                    VirtualKeyMapper.MappedKey k = VirtualKeyMapper.resolve(c);
                    assertNotNull("key for " + (int) c, k);
                    taken[0] = NativeLib.keyTap(k.vk, k.shift);
                });
                landed = taken[0];
                for (long end = System.currentTimeMillis() + 3000; !landed && System.currentTimeMillis() < end; Thread.sleep(100))
                    landed = !screen().equals(before);
            }
            assertTrue("key " + (int) c + " '" + c + "' neither taken nor echoed", landed);
            Thread.sleep(80);
        }
    }

    private static String screen() {
        final String[] text = {null};
        onMain(a -> text[0] = LargeScreen.screenText());
        return text[0] == null ? "" : text[0];
    }

    /** The resumed MainActivity, polled for up to 10 s. */
    private static MainActivity resumedActivity() throws InterruptedException {
        final MainActivity[] found = {null};
        for (long until = System.currentTimeMillis() + 10000; found[0] == null && System.currentTimeMillis() < until; Thread.sleep(100))
            InstrumentationRegistry.getInstrumentation().runOnMainSync(() -> {
                for (android.app.Activity a : androidx.test.runner.lifecycle.ActivityLifecycleMonitorRegistry.getInstance()
                        .getActivitiesInStage(androidx.test.runner.lifecycle.Stage.RESUMED))
                    if (a instanceof MainActivity) found[0] = (MainActivity) a;
            });
        assertNotNull("MainActivity resumed", found[0]);
        return found[0];
    }

    /** Polls a condition on the main thread instead of sleeping a fixed time. */
    private static boolean poll(long ms, java.util.concurrent.Callable<Boolean> condition) throws InterruptedException {
        for (long until = System.currentTimeMillis() + ms; System.currentTimeMillis() < until; Thread.sleep(100)) {
            final boolean[] met = {false};
            onMain(a -> {
                try {
                    met[0] = condition.call();
                } catch (Exception e) {
                    throw new AssertionError(e);
                }
            });
            if (met[0]) return true;
        }
        return false;
    }

    private static boolean waitFor(String want, long ms) throws InterruptedException {
        long until = System.currentTimeMillis() + ms;
        while (System.currentTimeMillis() < until) {
            if (screen().contains(want)) return true;
            Thread.sleep(250);
        }
        Log.i(TAG, "not on the screen: " + want + "\n" + screen());
        return false;
    }

    private static int indexOf(byte[] data, byte[] pattern) {
        outer:
        for (int i = 0; i + pattern.length <= data.length; i++) {
            for (int j = 0; j < pattern.length; j++) if (data[i + j] != pattern[j]) continue outer;
            return i;
        }
        return -1;
    }

    private static void refresh(MainActivity a) {
        try {                                               // as the app does after File, Open
            java.lang.reflect.Method m = MainActivity.class.getDeclaredMethod("refreshAfterNativeChange");
            m.setAccessible(true);
            m.invoke(a);
        } catch (ReflectiveOperationException e) {
            throw new AssertionError(e);
        }
    }

    @Test
    public void stateAsEmu71WritesItOpens() throws Exception {
        Assume.assumeTrue("true".equals(InstrumentationRegistry.getArguments().getString("allowNewDocument")));
        File dir = InstrumentationRegistry.getInstrumentation().getTargetContext().getFilesDir();
        File plus = new File(dir, "christoph-test-plus.e71");
        File original = new File(dir, "christoph-test-1.19.e71");
        // No ActivityScenario.onActivity: it waits for the main thread to be idle first, and with
        // a calculator running it never is (the test then hung without a result).
        try (ActivityScenario<MainActivity> scenario = ActivityScenario.launch(MainActivity.class)) {
          try {
            activity = resumedActivity();
            Thread.sleep(1000);
            pressDialogButton(android.R.id.button2, 1500);
            final String[] folder = {null};
            onMain(a -> {
                folder[0] = NativeLib.getEmuDirectory();
                try {
                    java.lang.reflect.Method m = MainActivity.class.getDeclaredMethod("newFileFromKML", String.class, String.class);
                    m.setAccessible(true);
                    m.invoke(a, "real71b-terminal.kml", null);
                } catch (ReflectiveOperationException e) {
                    throw new AssertionError(e);
                }
            });
            pressDialogButton(android.R.id.button2, 1500);
            assertTrue("a Large Screen calculator", poll(10000, () -> NativeLib.isDocumentAvailable() && LargeScreen.isActive()));
            assertTrue("the calculator runs", poll(10000, () -> NativeLib.getState() == 0 /*SM_RUN*/));
            Thread.sleep(1000);                               // the firmware takes keys

            assertTrue("the firmware has started", waitFor("Memory Lost", 30000)); // the first key after it must not be lost
            type("A=12345");
            assertTrue("every key arrived", waitFor("a=12345", 5000));
            type("\n");
            Thread.sleep(500);
            type("A+1\n");
            assertTrue("A is set", waitFor("12346", 15000));

            final int[] result = {0, 0};
            onMain(a -> {
                result[0] = NativeLib.onFileSaveAs(plus.getAbsolutePath());
                NativeLib.onFileClose();
            });
            assertEquals("saved", 1, result[0]);

            byte[] data = Files.readAllBytes(plus.toPath());
            int end = indexOf(data, SCREEN_TAG);
            assertTrue("the Large Screen block of Emu71+", end > 0);
            if (end >= 4 && data[end - 4] == 0 && data[end - 3] == 0 && data[end - 2] == (byte) 0xFF && data[end - 1] == (byte) 0xFF)
                end -= 4;                                   // the empty breakpoint list in front of it
            Files.write(original.toPath(), Arrays.copyOf(data, end));
            Log.i(TAG, "saved " + data.length + " bytes; as Emu71 1.19 writes it: " + end + " bytes");

            onMain(a -> {
                result[1] = NativeLib.onFileOpen(original.getAbsolutePath(), folder[0]);
                refresh(a);
            });
            assertEquals("opened", 1, result[1]);
            assertTrue("the opened calculator runs", poll(10000, () -> NativeLib.getState() == 0 /*SM_RUN*/));
            Thread.sleep(1000);
            type("A*2\n");
            assertTrue("A after opening", waitFor("24690", 15000));
            Log.i(TAG, "the state as Emu71 1.19 writes it opened with A = 12345");
          } finally {
            onMain(a -> NativeLib.onFileClose());           // the test documents are not kept; close() then finds the app idle
          }
        } finally {
            //noinspection ResultOfMethodCallIgnored
            plus.delete();
            //noinspection ResultOfMethodCallIgnored
            original.delete();
        }
    }
}
