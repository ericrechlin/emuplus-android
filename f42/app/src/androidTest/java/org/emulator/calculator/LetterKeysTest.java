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
 * letters, which F1 to F6 press too, whether the calculator is in HEX or not. Only Shift+E, which a capital E of the keyboard
 * on the screen stands for, starts an exponent. The HP-10B has no letters on its keys.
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

    private void key(int action, int code, int meta, long down) throws Exception {
        KeyEvent event = new KeyEvent(down, SystemClock.uptimeMillis(), action, code, 0, meta,
                KeyCharacterMap.VIRTUAL_KEYBOARD, 0, 0, InputDevice.SOURCE_KEYBOARD);
        MainScreenView view = ui(() -> TypedKeys.view(activity));
        ui(() -> action == KeyEvent.ACTION_DOWN ? view.onKeyDown(code, event) : view.onKeyUp(code, event));
        SystemClock.sleep(action == KeyEvent.ACTION_DOWN ? 150 : 500);
    }

    private void type(int... codes) throws Exception {
        for (int code : codes) {
            long down = SystemClock.uptimeMillis();
            key(KeyEvent.ACTION_DOWN, code, 0, down);
            key(KeyEvent.ACTION_UP, code, 0, down);
        }
    }

    private static final int LEFT = KeyEvent.META_SHIFT_ON | KeyEvent.META_SHIFT_LEFT_ON,
            RIGHT = KeyEvent.META_SHIFT_ON | KeyEvent.META_SHIFT_RIGHT_ON, CAPS = KeyEvent.META_CAPS_LOCK_ON;

    /** With a Shift key held, or with Caps Lock on. */
    private void typeWith(int meta, int code) throws Exception {
        int modifier = meta == LEFT ? KeyEvent.KEYCODE_SHIFT_LEFT : meta == RIGHT ? KeyEvent.KEYCODE_SHIFT_RIGHT : KeyEvent.KEYCODE_CAPS_LOCK;
        long first = SystemClock.uptimeMillis();
        key(KeyEvent.ACTION_DOWN, modifier, meta, first);
        if (meta == CAPS) key(KeyEvent.ACTION_UP, modifier, meta, first);
        long down = SystemClock.uptimeMillis();
        key(KeyEvent.ACTION_DOWN, code, meta, down);
        key(KeyEvent.ACTION_UP, code, meta, down);
        if (meta != CAPS) key(KeyEvent.ACTION_UP, modifier, 0, first);
    }

    /** The left shift of the calculator, on the faceplate. */
    private void leftShift() throws Exception {
        Bitmap face = ui(() -> TypedKeys.view(activity).getBitmap());
        TypedKeys.touch(activity, 129 * face.getWidth() / 1000, 751 * face.getHeight() / 1000, 150, 800);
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

    private void same(String what, Bitmap expected, Bitmap now) throws Exception {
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
            two(true);
            typeWith(CAPS, KeyEvent.KEYCODE_A + i);
            same(what + " with Caps Lock", key, display());
            two(true);
            TypedKeys.write(activity, 500, letter.toLowerCase(java.util.Locale.ROOT));
            same(what + " small on the keyboard of the screen", key, display());

            Bitmap shifted = key;
            if (i == 4) {                   // the calculator's own way to E: the left shift and +/-
                two(true);
                leftShift();
                type(KeyEvent.KEYCODE_N);
                shifted = display();
                TestDisplay.save(activity, "letters-" + model + "-" + mode + "-exponent", shifted);
                assertFalse(what + ": the exponent is something else", shifted.sameAs(key));
            }
            for (int shift : new int[]{LEFT, RIGHT}) {
                two(true);
                typeWith(shift, KeyEvent.KEYCODE_A + i);
                same(what + (shift == LEFT ? " with the left" : " with the right") + " Shift key", shifted, display());
            }
            two(true);
            TypedKeys.write(activity, 500, letter);
            same(what + " capital on the keyboard of the screen", shifted, display());
        }
    }

    /** 2 E 3 is 2000. */
    private void exponent(String model) throws Exception {
        type(KeyEvent.KEYCODE_ESCAPE, KeyEvent.KEYCODE_2, KeyEvent.KEYCODE_0, KeyEvent.KEYCODE_0, KeyEvent.KEYCODE_0, KeyEvent.KEYCODE_EQUALS);
        Bitmap number = display();
        TestDisplay.save(activity, "letters-" + model + "-2000", number);
        for (int shift : new int[]{LEFT, RIGHT}) {
            type(KeyEvent.KEYCODE_ESCAPE, KeyEvent.KEYCODE_2);
            typeWith(shift, KeyEvent.KEYCODE_E);
            type(KeyEvent.KEYCODE_3, KeyEvent.KEYCODE_EQUALS);
            same(model + " 2 Shift+E 3 is 2000", number, display());
        }
        type(KeyEvent.KEYCODE_ESCAPE);
        TypedKeys.write(activity, 500, "2E3+");
        same(model + " 2E3 on the keyboard of the screen is 2000", number, display());
        type(KeyEvent.KEYCODE_ESCAPE);
    }

    @Test public void lettersOf20s() throws Exception {
        open("20s");
        letters("20s", "decimal");
        exponent("20s");
        type(KeyEvent.KEYCODE_ESCAPE);
        Bitmap decimal = display();
        leftShift();
        type(KeyEvent.KEYCODE_4);
        assertFalse("HEX is on", decimal.sameAs(display()));
        letters("20s", "hex");
    }

    /** It has no HEX. */
    @Test public void lettersOf21s() throws Exception {
        open("21s");
        letters("21s", "decimal");
        exponent("21s");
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
