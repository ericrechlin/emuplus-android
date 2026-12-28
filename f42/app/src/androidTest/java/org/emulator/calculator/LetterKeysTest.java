package org.emulator.calculator;

import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.os.SystemClock;
import android.view.InputDevice;
import android.view.KeyCharacterMap;
import android.view.KeyEvent;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.After;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/**
 * A to F of a connected keyboard and of the keyboard on the screen. On the HP-20S and HP-21S they press the keys with these
 * letters, which F1 to F6 press too, whether the calculator is in HEX or not. The HP-10B has no letters on its keys.
 */
@RunWith(AndroidJUnit4.class)
public class LetterKeysTest {
    private final Instrumentation test = InstrumentationRegistry.getInstrumentation();
    private Activity activity;

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        test.runOnMainSync(task);
        return task.get();
    }

    private void open(String model) throws Exception {
        UnsavedState.discard(test.getTargetContext());
        String kml = "real" + model + "-adaptive.kml";
        activity = test.startActivitySync(new Intent("org.emuplus.action.NEW_FACE").putExtra("script", kml)
                .setClassName(test.getTargetContext().getPackageName(), "org.emulator.forty.two.MainActivity")
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
        long end = SystemClock.uptimeMillis() + 30000;
        while (!ui(() -> NativeLib.isDocumentAvailable() && kml.equals(KmlChoice.fileName(NativeLib.getCurrentKml())))) {
            assertTrue(kml + " is open", SystemClock.uptimeMillis() < end);
            SystemClock.sleep(100);
        }
        SystemClock.sleep(4000);
    }

    @After public void close() throws Exception {
        if (activity == null) return;
        ui(() -> { activity.finish(); return null; });
        for (int i = 0; i < 150 && !activity.isDestroyed(); i++) SystemClock.sleep(100);
        UnsavedState.discard(test.getTargetContext());
        EmuApplication.getSettings().putString("lastDocument", "");
    }

    private void type(int... codes) throws Exception {
        for (int code : codes) {
            long down = SystemClock.uptimeMillis();
            for (int action : new int[]{KeyEvent.ACTION_DOWN, KeyEvent.ACTION_UP}) {
                KeyEvent event = new KeyEvent(down, SystemClock.uptimeMillis(), action, code, 0, 0,
                        KeyCharacterMap.VIRTUAL_KEYBOARD, 0, 0, InputDevice.SOURCE_KEYBOARD);
                MainScreenView view = ui(() -> TypedKeys.view(activity));
                ui(() -> event.getAction() == KeyEvent.ACTION_DOWN ? view.onKeyDown(code, event) : view.onKeyUp(code, event));
                SystemClock.sleep(action == KeyEvent.ACTION_DOWN ? 150 : 500);
            }
        }
    }

    private Bitmap display() throws Exception {
        return TestDisplay.settled(() -> ui(() -> TypedKeys.view(activity).copyLcd()));
    }

    /** CL-sum and C, then 2: the same state before each key. */
    private Bitmap two(boolean sums) throws Exception {
        type(KeyEvent.KEYCODE_ESCAPE);
        if (sums) type(KeyEvent.KEYCODE_TAB, KeyEvent.KEYCODE_NUMPAD_ADD, KeyEvent.KEYCODE_ESCAPE);
        type(KeyEvent.KEYCODE_2);
        return display();
    }

    private Bitmap after(boolean sums, int code) throws Exception {
        two(sums);
        type(code);
        return display();
    }

    private void same(String what, Bitmap expected, Bitmap now) {
        if (!expected.sameAs(now)) {
            TestDisplay.save(activity, "letters-expected", expected);
            TestDisplay.save(activity, "letters-now", now);
        }
        assertTrue(what, expected.sameAs(now));
    }

    private void letters(String model, String mode) throws Exception {
        for (int i = 0; i < 6; i++) {
            String letter = String.valueOf((char) ('A' + i)), what = model + " " + mode + " " + letter;
            Bitmap before = two(true), key = after(true, KeyEvent.KEYCODE_F1 + i);
            TestDisplay.save(activity, "letters-" + model + "-" + mode + "-" + letter, key);
            assertFalse(what + ": the key does something", key.sameAs(before));
            same(what + " on a connected keyboard", key, after(true, KeyEvent.KEYCODE_A + i));
            for (String text : new String[]{letter, letter.toLowerCase(java.util.Locale.ROOT)}) {
                two(true);
                TypedKeys.write(activity, 500, text);
                same(what + " on the keyboard of the screen, " + text, key, display());
            }
        }
    }

    @Test public void lettersOf20s() throws Exception {
        open("20s");
        letters("20s", "decimal");
        type(KeyEvent.KEYCODE_ESCAPE);
        Bitmap decimal = display();
        type(KeyEvent.KEYCODE_GRAVE, KeyEvent.KEYCODE_4);
        assertFalse("HEX is on", decimal.sameAs(display()));
        letters("20s", "hex");
    }

    /** It has no HEX. */
    @Test public void lettersOf21s() throws Exception {
        open("21s");
        letters("21s", "decimal");
    }

    /** As in 1.0: A MAR, B RM, C CST, D nothing, E an exponent, F FV. */
    @Test public void lettersOf10b() throws Exception {
        open("10b");
        Bitmap two = two(false);
        int[][] keys = {{KeyEvent.KEYCODE_A, KeyEvent.KEYCODE_F12}, {KeyEvent.KEYCODE_C, KeyEvent.KEYCODE_F10},
                {KeyEvent.KEYCODE_F, KeyEvent.KEYCODE_F5}};
        for (int[] key : keys) {
            after(false, key[1]);           // the first one can calculate, where the next ones only store
            same("10b " + KeyEvent.keyCodeToString(key[0]), after(false, key[1]), after(false, key[0]));
        }
        same("10b D", two, after(false, KeyEvent.KEYCODE_D));
        assertFalse("10b B: RM", two.sameAs(after(false, KeyEvent.KEYCODE_B)));
        type(KeyEvent.KEYCODE_ESCAPE, KeyEvent.KEYCODE_2, KeyEvent.KEYCODE_E, KeyEvent.KEYCODE_3, KeyEvent.KEYCODE_EQUALS);
        Bitmap exponent = display();
        type(KeyEvent.KEYCODE_ESCAPE, KeyEvent.KEYCODE_2, KeyEvent.KEYCODE_0, KeyEvent.KEYCODE_0, KeyEvent.KEYCODE_0, KeyEvent.KEYCODE_EQUALS);
        TestDisplay.save(activity, "letters-10b-2E3", exponent);
        same("10b 2 E 3 = is 2000", display(), exponent);
    }
}
