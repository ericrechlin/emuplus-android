package org.emulator.calculator;

import android.app.Activity;
import android.app.Instrumentation;
import android.os.SystemClock;
import android.view.InputDevice;
import android.view.KeyCharacterMap;
import android.view.KeyEvent;
import android.view.View;
import android.view.ViewGroup;

import androidx.test.platform.app.InstrumentationRegistry;

/**
 * Keys for the tests, given to the calculator's view as Android gives it those of a connected keyboard. NativeLib.keyDown()
 * alone would only put a key into the queue of the 28, 42 and 48: the view is what keeps that queue going.
 */
final class TypedKeys {
    private TypedKeys() { }

    /** Presses these keys of a PC, one after the other: Windows key codes, as the KML scripts name them. */
    static void press(Activity activity, int held, int after, int... windowsKeys) {
        for (int key : windowsKeys) {
            long down = SystemClock.uptimeMillis();
            send(activity, KeyEvent.ACTION_DOWN, androidKey(key), down);
            SystemClock.sleep(held);
            send(activity, KeyEvent.ACTION_UP, androidKey(key), down);
            SystemClock.sleep(after);
        }
    }

    /** Writes this text a character at a time, as the keyboard on the phone's screen hands it over. */
    static void write(Activity activity, int after, String text) {
        for (int i = 0; i < text.length(); i++) {
            String character = text.substring(i, i + 1);
            onMain(() -> view(activity).onCreateInputConnection(new android.view.inputmethod.EditorInfo()).commitText(character, 1));
            SystemClock.sleep(after);
        }
    }

    /** Presses the faceplate at this point of its picture. */
    static void touch(Activity activity, int x, int y, int held, int after) {
        onMain(() -> view(activity).touchKeys.down(0, x, y));
        SystemClock.sleep(held);
        onMain(() -> view(activity).touchKeys.up(0, x, y));
        SystemClock.sleep(after);
    }

    private static void send(Activity activity, int action, int code, long downTime) {
        onMain(() -> {
            KeyEvent event = new KeyEvent(downTime, SystemClock.uptimeMillis(), action, code, 0, 0,
                    KeyCharacterMap.VIRTUAL_KEYBOARD, 0, 0, InputDevice.SOURCE_KEYBOARD);
            MainScreenView view = view(activity);
            if (!view.dispatchKeyEventPreIme(event)) view.dispatchKeyEvent(event);
        });
    }

    private static int androidKey(int windowsKey) {
        if (windowsKey >= '0' && windowsKey <= '9') return KeyEvent.KEYCODE_0 + windowsKey - '0';
        if (windowsKey >= 'A' && windowsKey <= 'Z') return KeyEvent.KEYCODE_A + windowsKey - 'A';
        if (windowsKey >= 112 && windowsKey <= 123) return KeyEvent.KEYCODE_F1 + windowsKey - 112;
        switch (windowsKey) {
            case 8: return KeyEvent.KEYCODE_DEL;
            case 9: return KeyEvent.KEYCODE_TAB;
            case 13: return KeyEvent.KEYCODE_ENTER;
            case 32: return KeyEvent.KEYCODE_SPACE;
            case 109: return KeyEvent.KEYCODE_MINUS;
            case 190: return KeyEvent.KEYCODE_PERIOD;
            default: throw new IllegalArgumentException("key " + windowsKey);
        }
    }

    /** The key C of the HP-22S. A new one takes a number from the clipboard only after it. */
    static void clear(Activity activity) throws Exception {
        android.graphics.Bitmap[] face = new android.graphics.Bitmap[1];
        onMain(() -> face[0] = view(activity).getBitmap());
        touch(activity, 139 * face[0].getWidth() / 1080, 910 * face[0].getHeight() / 1000, 150, 1500);
    }

    static MainScreenView view(Activity activity) {
        MainScreenView view = find(activity.getWindow().getDecorView());
        if (view == null) throw new AssertionError("no calculator on the screen");
        return view;
    }

    private static MainScreenView find(View view) {
        if (view instanceof MainScreenView) return (MainScreenView) view;
        if (view instanceof ViewGroup)
            for (int i = 0; i < ((ViewGroup) view).getChildCount(); i++) {
                MainScreenView found = find(((ViewGroup) view).getChildAt(i));
                if (found != null) return found;
            }
        return null;
    }

    private static void onMain(Runnable run) {
        Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();
        Throwable[] error = {null};
        instrumentation.runOnMainSync(() -> {
            try { run.run(); } catch (Throwable t) { error[0] = t; }
        });
        if (error[0] != null) throw new AssertionError(error[0]);
    }
}
