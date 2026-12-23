package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.util.Log;
import android.view.InputDevice;
import android.view.KeyCharacterMap;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.After;
import org.junit.Assume;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/** Keys of a hardware keyboard: a release that comes before its press, and typing fast. */
@RunWith(AndroidJUnit4.class)
public class HardwareKeysTest {
    private Instrumentation instrumentation;
    private Activity activity;

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    @Before public void start() {
        instrumentation = InstrumentationRegistry.getInstrumentation();
        UnsavedState.discard(instrumentation.getTargetContext());
    }

    @After public void finish() throws Exception {
        close();
        UnsavedState.discard(instrumentation.getTargetContext());
        // the next test must not look for this one's file
        EmuApplication.getSettings().putString("lastDocument", "");
    }

    private void launch(String kml) {
        String family = Family.is28() ? "twenty.eight" : Family.is42() ? "forty.two"
                : Family.is48() ? "forty.eight" : "seventy.one";
        Intent intent = new Intent().setClassName(instrumentation.getTargetContext().getPackageName(),
                "org.emulator." + family + ".MainActivity");
        if (kml != null) intent.setAction("org.emuplus.action.NEW_FACE").putExtra("script", kml);
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        activity = instrumentation.startActivitySync(intent);
    }

    private void close() throws Exception {
        if (activity == null) return;
        Activity closing = activity;
        activity = null;
        ui(() -> { closing.finish(); return null; });
        await("the app is closed", () -> closing.isDestroyed());
    }

    private void await(String what, Callable<Boolean> condition) throws Exception {
        long deadline = SystemClock.uptimeMillis() + 30000;
        while (!ui(condition)) {
            assertTrue(what, SystemClock.uptimeMillis() < deadline);
            SystemClock.sleep(100);
        }
    }

    private void awaitCalculator(String kml) throws Exception {
        await(kml + " is open", () -> NativeLib.isDocumentAvailable()
                && kml.equals(KmlChoice.fileName(NativeLib.getCurrentKml())));
        SystemClock.sleep(3000);
        // a question over the new calculator would take the keys
        await("nothing is asked about a new calculator", () -> activity.hasWindowFocus());
    }

    private boolean key(int action, int code, long downTime) {
        KeyEvent event = new KeyEvent(downTime, SystemClock.uptimeMillis(), action, code, 0, 0,
                KeyCharacterMap.VIRTUAL_KEYBOARD, 0, 0, InputDevice.SOURCE_KEYBOARD);
        MainScreenView view = screen(activity.getWindow().getDecorView());
        return action == KeyEvent.ACTION_DOWN ? view.onKeyDown(code, event) : view.onKeyUp(code, event);
    }

    /** One key after the other, slowly. */
    private void type(int... codes) throws Exception {
        for (int code : codes) {
            long downTime = SystemClock.uptimeMillis();
            ui(() -> key(KeyEvent.ACTION_DOWN, code, downTime));
            SystemClock.sleep(150);
            ui(() -> key(KeyEvent.ACTION_UP, code, downTime));
            SystemClock.sleep(400);
        }
        SystemClock.sleep(1500);
    }

    /** On the HP-71B the ON key clears the line. */
    private void erase(int count) throws Exception {
        if (Family.is71()) type(KeyEvent.KEYCODE_ESCAPE);
        else for (int i = 0; i < count; i++) type(KeyEvent.KEYCODE_DEL);
    }

    private void open() throws Exception {
        String kml = Family.is28() ? "real28c-adaptive.kml" : Family.is42() ? "real42s-adaptive.kml"
                : Family.is48() ? "real48gx-adaptive.kml" : "real71b-adaptive.kml";
        launch(kml);
        awaitCalculator(kml);
        if (Family.is48()) type(KeyEvent.KEYCODE_F);             // the answer to "Try To Recover Memory?" of a new 48
        type(KeyEvent.KEYCODE_1); erase(1);          // the message of a new calculator goes away
    }

    private static MainScreenView screen(View view) {
        if (view instanceof MainScreenView) return (MainScreenView) view;
        if (view instanceof ViewGroup)
            for (int i = 0; i < ((ViewGroup) view).getChildCount(); i++) {
                MainScreenView found = screen(((ViewGroup) view).getChildAt(i));
                if (found != null) return found;
            }
        return null;
    }

    private Bitmap lcd() throws Exception {
        return ui(this::picture);
    }

    /** On the main thread. Only the Emu42+ has a picture of the display alone; the others give the whole face. */
    private Bitmap picture() {
        MainScreenView screen = screen(activity.getWindow().getDecorView());
        return Family.is42() ? screen.copyLcd() : screen.getBitmap().copy(Bitmap.Config.ARGB_8888, false);
    }

    @Test public void aReleaseBeforeItsPressTypesTheSame() throws Exception {
        open();
        // The letters of the HP-42S are two keys, one at the press and one at the release.
        if (Family.is42()) type(KeyEvent.KEYCODE_TAB, KeyEvent.KEYCODE_ENTER);     // ALPHA
        int code = Family.is42() ? KeyEvent.KEYCODE_T : KeyEvent.KEYCODE_5;
        Bitmap empty = lcd();
        type(code);
        Bitmap typed = lcd();
        assertFalse("typing shows on the display", typed.sameAs(empty));
        erase(1);

        long downTime = SystemClock.uptimeMillis();
        ui(() -> key(KeyEvent.ACTION_UP, code, downTime));
        SystemClock.sleep(200);
        ui(() -> key(KeyEvent.ACTION_DOWN, code, downTime));
        SystemClock.sleep(3000);                                 // a key that stayed down repeats
        await("the same as in the usual order", () -> picture().sameAs(typed));    // (the HP-71B's cursor blinks)
    }

    /** Typed as soon as a new calculator is there: every key arrives, as when it is typed later. */
    @Test public void theFirstKeysOfANewCalculatorArrive() throws Exception {
        Assume.assumeTrue("a new HP-48 asks a question first", !Family.is48());
        String kml = Family.is28() ? "real28c-adaptive.kml" : Family.is42() ? "real42s-adaptive.kml" : "real71b-adaptive.kml";
        int[] keys = {KeyEvent.KEYCODE_7, KeyEvent.KEYCODE_7, KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_2, KeyEvent.KEYCODE_8, KeyEvent.KEYCODE_5};
        Bitmap[] typed = new Bitmap[1];
        for (int i = 0; i < 2; i++) {
            launch(kml);
            if (i == 0) {
                await("the new calculator", () -> NativeLib.isDocumentAvailable()
                        && activity.hasWindowFocus() && activity.getCurrentFocus() instanceof MainScreenView);
                SystemClock.sleep(1000);                         // nobody is faster
            } else awaitCalculator(kml);
            for (int code : keys)
                for (int action : new int[] {KeyEvent.ACTION_DOWN, KeyEvent.ACTION_UP}) {
                    ui(() -> activity.dispatchKeyEvent(event(action, code, 0)));
                    SystemClock.sleep(150);
                }
            SystemClock.sleep(1500);
            Bitmap now = TestDisplay.settled(this::lcd);
            TestDisplay.save(activity, "first-keys-" + (i == 0 ? "at-once" : "later"), now);
            if (i == 0) typed[0] = now;
            else await("the same as typed later", () -> picture().sameAs(typed[0]));   // the cursor may blink
            close();
            UnsavedState.discard(instrumentation.getTargetContext());
        }
    }

    /** F1 to F12 press what the KML script says: here what the same keys of the faceplate do. */
    @Test public void functionKeysPressTheMenuKeys() throws Exception {
        open();
        await("the calculator has the focus", () -> activity.getCurrentFocus() instanceof MainScreenView);
        View view = ui(() -> activity.getCurrentFocus());
        // 28: 1 2, F7 for the TRIG menu, and F1 for SIN in it; 42: 4 and F2, which is 1/x; 48: F1, a menu key;
        // 71: F1, which is the f key, and D, which then writes RETURN
        if (Family.is28()) type(KeyEvent.KEYCODE_1, KeyEvent.KEYCODE_2, KeyEvent.KEYCODE_F7);
        else if (Family.is42()) type(KeyEvent.KEYCODE_4);
        Bitmap before = TestDisplay.settled(this::lcd);
        type(Family.is42() ? KeyEvent.KEYCODE_F2 : KeyEvent.KEYCODE_F1);
        if (Family.is71()) type(KeyEvent.KEYCODE_D);
        Bitmap after = TestDisplay.settled(this::lcd);
        TestDisplay.save(activity, "function-key-before", before);
        TestDisplay.save(activity, "function-key-after", after);
        int changed = 0;
        for (int y = 0; y < before.getHeight(); y++)
            for (int x = 0; x < before.getWidth(); x++) if (before.getPixel(x, y) != after.getPixel(x, y)) changed++;
        // on the whole face of the 28 and the 71 the blinking cursor alone is some 800 and 2200 pixels
        assertTrue("the key does something: " + changed, changed > (Family.is28() ? 1500 : Family.is71() ? 3500 : 0));
        for (int code = KeyEvent.KEYCODE_F1; code <= KeyEvent.KEYCODE_F12; code++)
            for (int action : new int[] {KeyEvent.ACTION_DOWN, KeyEvent.ACTION_UP}) {
                int key = code;
                assertTrue("F" + (code - KeyEvent.KEYCODE_F1 + 1), ui(() -> view.dispatchKeyEventPreIme(event(action, key, 0))));
                SystemClock.sleep(150);
            }
    }

    /** The on-screen keyboard is asked after the calculator, so it can neither delay a key nor keep Esc. */
    @Test public void keysReachTheCalculatorBeforeTheOnScreenKeyboard() throws Exception {
        open();
        await("the calculator has the focus", () -> activity.getCurrentFocus() instanceof MainScreenView);
        View view = ui(() -> activity.getCurrentFocus());
        for (int code : new int[] {KeyEvent.KEYCODE_5, KeyEvent.KEYCODE_ESCAPE, KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_BACK}) {
            boolean ours = code != KeyEvent.KEYCODE_BACK;
            for (int action : new int[] {KeyEvent.ACTION_DOWN, KeyEvent.ACTION_UP}) {
                assertEquals("key " + code + " action " + action, ours, ui(() -> view.dispatchKeyEventPreIme(event(action, code, 0))));
                SystemClock.sleep(200);
            }
        }
        assertFalse("a key of the on-screen keyboard itself", ui(() -> view.dispatchKeyEventPreIme(
                event(KeyEvent.ACTION_DOWN, KeyEvent.KEYCODE_5, KeyEvent.FLAG_SOFT_KEYBOARD))));
    }

    private static KeyEvent event(int action, int code, int flags) {
        long now = SystemClock.uptimeMillis();
        return new KeyEvent(now, now, action, code, 0, 0, android.view.KeyCharacterMap.VIRTUAL_KEYBOARD, 0, flags,
                android.view.InputDevice.SOURCE_KEYBOARD);
    }

    /** Ten keys a second, each still down when the next one goes down. */
    @Test public void fastTypingLosesNothing() throws Exception {
        open();
        Bitmap empty = TestDisplay.settled(this::lcd);
        int[] codes = new int[10];
        for (int i = 0; i < 10; i++) codes[i] = i == 9 ? KeyEvent.KEYCODE_0 : KeyEvent.KEYCODE_1 + i;
        type(codes);
        Bitmap typed = TestDisplay.settled(this::lcd);          // a busy device may still be at the last keys
        TestDisplay.save(activity, "typed-slowly", typed);
        assertFalse("typing shows on the display", typed.sameAs(empty));
        erase(10);
        assertFalse("the display is erased", TestDisplay.settled(this::lcd).sameAs(typed));

        Handler handler = new Handler(Looper.getMainLooper());
        long start = SystemClock.uptimeMillis() + 300;
        long[] late = new long[1];
        for (int i = 0; i < codes.length; i++) {
            int code = codes[i];
            long down = start + i * 100L, up = down + 130;
            handler.postAtTime(() -> key(KeyEvent.ACTION_DOWN, code, down), down);
            handler.postAtTime(() -> {
                key(KeyEvent.ACTION_UP, code, down);
                late[0] = Math.max(late[0], SystemClock.uptimeMillis() - up);
            }, up);
        }
        long end = start + (codes.length - 1) * 100L + 130;
        SystemClock.sleep(end - SystemClock.uptimeMillis());
        try {
            await("every digit, in order", () -> picture().sameAs(typed));
        } catch (AssertionError e) {
            TestDisplay.save(activity, "typed-fast", lcd());
            throw e;
        }
        Log.i("HardwareKeysTest", "shown " + (SystemClock.uptimeMillis() - end) + " ms after the last key, events up to "
                + late[0] + " ms late");
    }
}
