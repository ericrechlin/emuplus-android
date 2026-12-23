// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.

package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertTrue;

import android.app.Activity;
import android.app.Instrumentation;
import android.app.UiAutomation;
import android.content.Context;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Rect;
import android.os.ParcelFileDescriptor;
import android.os.SystemClock;
import android.util.Log;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.inputmethod.InputMethodManager;

import androidx.core.graphics.Insets;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowInsetsCompat;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.InputStream;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/**
 * Virtual Keyboard in the menu, on a phone held upright and turned to either side: the calculator's display stays in
 * view above the keyboard of the phone, and it is there after the keyboard has gone. A turned phone gives a keyboard
 * the whole screen unless the app asks it not to, and a calculator whose display it covers moves up by that part.
 * On the 28C and the 48GX, turned, a digit typed there is seen in the lowest quarter of the display, a touch on the
 * calculator's key 7 is a 7, and the calculator is back in its place afterwards, also after the phone was turned or
 * another calculator was opened with the keyboard still there. The log has the place of the display and of the keyboard.
 */
@RunWith(AndroidJUnit4.class)
public class TurnedKeyboardTest {
    private static final String SETTING = "show_ime_with_hard_keyboard";
    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();
    private final UiAutomation automation = instrumentation.getUiAutomation();
    private Activity activity;

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    private String shell(String command) throws Exception {
        try (InputStream in = new ParcelFileDescriptor.AutoCloseInputStream(automation.executeShellCommand(command))) {
            java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
            byte[] buffer = new byte[1024];
            for (int n; (n = in.read(buffer)) > 0; ) out.write(buffer, 0, n);
            return out.toString().trim();
        }
    }

    private static MainScreenView find(View view) {
        if (view instanceof MainScreenView) return (MainScreenView) view;
        if (view instanceof ViewGroup) for (int i = 0; i < ((ViewGroup) view).getChildCount(); i++) {
            MainScreenView found = find(((ViewGroup) view).getChildAt(i));
            if (found != null) return found;
        }
        return null;
    }

    /** How much of the window the keyboard takes, from below; 0 when it is not shown. */
    private int keyboard() throws Exception {
        return ui(() -> {
            WindowInsetsCompat insets = ViewCompat.getRootWindowInsets(activity.getWindow().getDecorView());
            if (insets == null || !insets.isVisible(WindowInsetsCompat.Type.ime())) return 0;
            Insets ime = insets.getInsets(WindowInsetsCompat.Type.ime());
            return Math.max(ime.bottom, 1);
        });
    }

    private boolean awaitKeyboard(boolean shown) throws Exception {
        for (long end = SystemClock.uptimeMillis() + 10000; SystemClock.uptimeMillis() < end; SystemClock.sleep(100))
            if (keyboard() > 0 == shown) return true;
        return false;
    }

    /** The calculator's display on the screen; on the HP-71B with the terminal the display of the calculator itself. */
    private Rect display(MainScreenView view) throws Exception {
        return ui(() -> {
            int[] at = new int[2];
            view.getLocationOnScreen(at);
            float x = at[0] + view.viewPanOffsetX, y = at[1] + view.viewPanOffsetY, sx = view.viewScaleFactorX, sy = view.viewScaleFactorY;
            int left = NativeLib.getScreenPositionX(), top = NativeLib.getScreenPositionY();
            return new Rect(Math.round(x + left * sx), Math.round(y + top * sy),
                    Math.round(x + (left + NativeLib.getScreenWidth()) * sx), Math.round(y + (top + NativeLib.getScreenHeight()) * sy));
        });
    }

    /** The dark pixels of the display as they are on the screen. */
    private int ink(Rect display) {
        Bitmap picture = screen();
        Rect r = new Rect(display);
        assertTrue("the display " + display + " is on the screen", r.intersect(0, 0, picture.getWidth(), picture.getHeight()));
        int[] pixels = new int[r.width() * r.height()];
        picture.getPixels(pixels, 0, r.width(), r.left, r.top, r.width(), r.height());
        int dark = 0;
        for (int p : pixels) if (((p >> 16 & 255) * 3 + (p >> 8 & 255) * 6 + (p & 255)) / 10 < 90) dark++;
        return dark;
    }

    private int top() throws Exception {
        int height = ui(() -> {
            int[] at = new int[2];
            View decor = activity.getWindow().getDecorView();
            decor.getLocationOnScreen(at);
            return at[1] + decor.getHeight();
        });
        return height - keyboard();
    }

    /** The HP-71B's Large Screen is on; only its library has it. */
    private static boolean largeScreen() {
        return Family.is71() && LargeScreen.isActive();
    }

    /** The app asks whether to save a calculator that has no file yet. */
    private void doNotSave() throws Exception {
        for (long end = SystemClock.uptimeMillis() + 15000; SystemClock.uptimeMillis() < end; SystemClock.sleep(200)) {
            AccessibilityNodeInfo root = automation.getRootInActiveWindow();
            if (root != null) for (AccessibilityNodeInfo no : root.findAccessibilityNodeInfosByViewId("android:id/button2"))
                if (no.performAction(AccessibilityNodeInfo.ACTION_CLICK)) return;
        }
        throw new AssertionError("the app did not ask whether to save the open calculator");
    }

    private void keyboardOpen(MainScreenView view, String what) throws Exception {
        if (keyboard() == 0) ui(() -> { view.showSoftKeyboard(); return null; });
        assertTrue(what + ": the keyboard comes", awaitKeyboard(true));
        SystemClock.sleep(1000);
        assertTrue(what + ": the keyboard stays", keyboard() > 0);
    }

    /**
     * Follows the keyboard and the calculator, ten times a second, until both have stood still for two seconds, and
     * for at least this long: a busy phone tells the place of the keyboard after a turn seconds later. The calculator
     * may come to its place half a second after the last word about the keyboard, not later.
     */
    private String settle(MainScreenView view, String what, int atLeast) throws Exception {
        return settle(view, what, atLeast, null);
    }

    /** On the main thread. The width alone does not tell one side from the other. */
    private boolean hasTurned(int rotation) {
        View decor = activity.getWindow().getDecorView();
        return decor.getDisplay() != null && decor.getDisplay().getRotation() == rotation
                && (decor.getWidth() > decor.getHeight()) == (rotation != UiAutomation.ROTATION_FREEZE_0);
    }

    /** After a turn, atLeast counts from when Android has turned the screen, which can take many seconds on a busy emulator. */
    private String settle(MainScreenView view, String what, int atLeast, Integer rotation) throws Exception {
        long from = SystemClock.uptimeMillis(), keyboardAt = from, placeAt = from, now = from, turned = rotation == null ? from : 0;
        String keyboard = null, place = null, height = null;
        for (; turned == 0 || now - turned < atLeast || now - Math.max(keyboardAt, placeAt) < 2000; SystemClock.sleep(100), now = SystemClock.uptimeMillis()) {
            if (turned == 0 && ui(() -> hasTurned(rotation))) {
                turned = SystemClock.uptimeMillis();
                Log.i("TurnedKeyboard", what + ": Android has turned the screen to " + rotation + " after " + (turned - from) + " ms");
            }
            if (turned == 0 && now - from > 60000) return what + ": the screen does not turn to " + rotation + " in 60 s\n";
            if (turned != 0 && now - turned > 20000) return what + ": the keyboard and the calculator do not stand still in 20 s\n";
            String k = ui(() -> {
                View decor = activity.getWindow().getDecorView();
                WindowInsetsCompat insets = ViewCompat.getRootWindowInsets(decor);
                boolean open = insets != null && insets.isVisible(WindowInsetsCompat.Type.ime());
                int covered = open ? insets.getInsets(WindowInsetsCompat.Type.ime()).bottom : 0;
                return (open ? "from " + (decor.getHeight() - covered) : "closed") + " of " + decor.getHeight();
            });
            // the height alone counts: a turn from one side to the other also shifts the calculator sideways, away from the camera
            Rect display = display(view);
            String h = display.top + ", moved up " + Math.round(-ui(view::getTranslationY));
            String p = display + h.substring(h.indexOf(','));
            now = SystemClock.uptimeMillis();
            if (k.equals(keyboard) && p.equals(place)) continue;
            Log.i("TurnedKeyboard", what + ", after " + (now - from) + " ms: keyboard " + k + ", display " + p);
            if (!k.equals(keyboard)) keyboardAt = keyboard == null ? from : now;
            if (!h.equals(height)) placeAt = height == null ? from : now;
            keyboard = k;
            place = p;
            height = h;
        }
        Log.i("TurnedKeyboard", what + ": still since, keyboard " + (keyboardAt - from) + " ms, calculator " + (placeAt - from) + " ms");
        return placeAt - keyboardAt > 500 ? what + ": the calculator comes to its place " + (placeAt - keyboardAt) + " ms after the keyboard\n" : "";
    }

    /** Turned upright, where the keyboard leaves the display free: the calculator is where it was, not a line higher. */
    private String upright(MainScreenView view, String what, Rect home) throws Exception {
        Rect display = display(view);
        int up = Math.round(-ui(view::getTranslationY));
        shell("screencap -p /data/local/tmp/upright-" + what.replace(' ', '-').replace(",", "") + ".png");
        return up == 0 && (home == null || home.equals(display)) ? "" : what + ": moved up " + up + ", the display was " + home + ", now " + display + "\n";
    }

    /** The calculator stands where it belongs: at home, or up by as much as the keyboard covers of its display. */
    private String place(MainScreenView view, String what) throws Exception {
        SystemClock.sleep(500);
        Rect display = display(view);
        int up = Math.round(-ui(view::getTranslationY)), keyboard = keyboard(), top = top();
        Log.i("TurnedKeyboard", what + ": keyboard " + (keyboard > 0 ? "from " + top : "closed") + ", display " + display + ", moved up " + up);
        boolean right = keyboard == 0 || largeScreen() ? up == 0 : display.bottom <= top && (up == 0 || display.bottom >= top - 2);
        return right ? "" : what + ": the display " + display + " is moved up " + up + ", the keyboard is " + (keyboard > 0 ? "from " + top : "closed") + "\n";
    }

    /** A busy phone gives no picture now and then. */
    private Bitmap screen() {
        for (int i = 0; i < 10; i++, SystemClock.sleep(500)) {
            Bitmap screen = automation.takeScreenshot();
            if (screen != null) return screen.copy(Bitmap.Config.ARGB_8888, false);
            Log.i("TurnedKeyboard", "no picture of the screen, try " + (i + 1));
        }
        throw new AssertionError("the phone gave no picture of the screen in ten tries");
    }

    private Bitmap picture(Rect part) {
        Bitmap screen = screen();
        return Bitmap.createBitmap(screen, part.left, part.top, part.width(), part.height());
    }

    /** How long until this part of the screen shows the picture (a cursor may blink); -1: not in 15 seconds. */
    private long shows(Rect part, Bitmap wanted) {
        long from = SystemClock.uptimeMillis();
        for (long now = from; now - from < 15000; SystemClock.sleep(130), now = SystemClock.uptimeMillis())
            if (picture(part).sameAs(wanted)) return now - from;
        return -1;
    }

    /** How long until it no longer shows the picture, seen at least eight times in 2.5 seconds; -1: not in 15 seconds. */
    private long leaves(Rect part, Bitmap old) {
        long from = SystemClock.uptimeMillis(), last = from;
        int other = 0;
        while (last - from < 15000) {
            if (picture(part).sameAs(old)) {
                last = SystemClock.uptimeMillis();
                other = 0;
            } else other++;
            if (other >= 8 && SystemClock.uptimeMillis() - last > 2500) return last - from;
            SystemClock.sleep(130);
        }
        return -1;
    }

    /** The place of a key in the picture of the faceplate, as its .face file has it. */
    private Rect key(String kml, int number) throws Exception {
        boolean wide = NativeLib.getFaceOrientation() == 2;
        java.util.List<String> names = new java.util.ArrayList<>();
        String face = kml.replace(".kml", "");
        if (wide) names.add(face + "-landscape.face");
        names.add(face + ".face");
        for (String name : names) {
            try (java.io.BufferedReader in = new java.io.BufferedReader(new java.io.InputStreamReader(activity.getAssets().open("calculators/" + name)))) {
                for (String line; (line = in.readLine()) != null; ) {
                    String[] w = line.trim().split("\\s+");
                    if (w.length > 5 && w[0].equals("key") && w[1].equals("" + number))
                        return new Rect(Integer.parseInt(w[2]), Integer.parseInt(w[3]), Integer.parseInt(w[2]) + Integer.parseInt(w[4]), Integer.parseInt(w[3]) + Integer.parseInt(w[5]));
                }
            } catch (java.io.FileNotFoundException none) { /* one layout for both */ }
        }
        throw new AssertionError("no key " + number + " in " + names);
    }

    /** A finger on the part of this key that is seen above the keyboard, sent to the phone, not to the app. */
    private void touch(MainScreenView view, String kml, int number) throws Exception {
        Rect key = key(kml, number);
        int top = top();
        float[] at = ui(() -> {
            int[] on = new int[2];
            view.getLocationOnScreen(on);
            float y = on[1] + view.viewPanOffsetY, scale = view.viewScaleFactorY;
            return new float[]{on[0] + view.viewPanOffsetX + key.exactCenterX() * view.viewScaleFactorX, y + key.top * scale, y + key.bottom * scale};
        });
        float seen = Math.min(at[2], top) - at[1], y = at[1] + seen / 2;
        Log.i("TurnedKeyboard", "key " + number + " is on the screen from " + at[1] + " to " + at[2] + ", the keyboard from " + top + ", touched at " + at[0] + "," + y);
        assertTrue("the key " + number + " is seen above the keyboard: " + seen + " lines", seen >= 10);
        long down = SystemClock.uptimeMillis();
        for (int action : new int[]{MotionEvent.ACTION_DOWN, MotionEvent.ACTION_UP}) {
            MotionEvent e = MotionEvent.obtain(down, SystemClock.uptimeMillis(), action, at[0], y, 0);
            e.setSource(InputDevice.SOURCE_TOUCHSCREEN);
            assertTrue("the phone takes the touch", automation.injectInputEvent(e, true));
            e.recycle();
            SystemClock.sleep(150);
        }
    }

    /**
     * With the keyboard open: what is typed on it is seen, and the keys of the calculator that are still seen do what
     * they should: backspace on the 48GX, left and DEL of the 28C take away the last digit and nothing else.
     */
    private String typing(MainScreenView view, String kml, String what) throws Exception {
        Rect display = display(view), low = new Rect(display.left, display.bottom - display.height() / 4, display.right, display.bottom);
        if (low.bottom > top()) return what + ": the lowest quarter " + low + " is not in view\n";
        int[] back = Family.is28() ? new int[]{5, 2} : new int[]{55};
        SystemClock.sleep(1000);
        Bitmap empty = picture(low);
        ui(() -> { view.processCharInput('7'); return null; });
        long seven = leaves(low, empty);
        Bitmap typed = picture(low);
        ui(() -> { view.processCharInput('8'); return null; });
        long eight = leaves(low, typed);
        for (int key : back) touch(view, kml, key);
        long one = shows(low, typed);
        shell("screencap -p /data/local/tmp/typed-" + what.replace(' ', '-') + ".png");
        for (int key : back) touch(view, kml, key);
        long none = leaves(low, typed);
        ui(() -> { view.processCharInput('7'); return null; });
        long again = shows(low, typed);
        ui(() -> { view.processKeyCodeInput(KeyEvent.KEYCODE_DEL); return null; });
        long deleted = leaves(low, typed);
        String times = "7 after " + seven + ", 78 after " + eight + ", touched back to 7 after " + one + ", touched back to nothing after " + none
                + ", 7 again after " + again + ", Delete of the keyboard after " + deleted + " ms";
        Log.i("TurnedKeyboard", what + ": " + times);
        return Math.min(Math.min(Math.min(seven, eight), Math.min(one, none)), Math.min(again, deleted)) < 0 ? what + ": a key did not do what it should: " + times + "\n" : "";
    }

    private void open(String kml, String family) throws Exception {
        UnsavedState.discard(instrumentation.getTargetContext());
        activity = instrumentation.startActivitySync(new Intent("org.emuplus.action.NEW_FACE").putExtra("script", kml)
                .setClassName(instrumentation.getTargetContext().getPackageName(), "org.emulator." + family + ".MainActivity")
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
        for (long end = SystemClock.uptimeMillis() + 30000; SystemClock.uptimeMillis() < end; SystemClock.sleep(200))
            if (ui(() -> NativeLib.isDocumentAvailable() && kml.equals(KmlChoice.fileName(NativeLib.getCurrentKml())))) break;
        assertEquals(kml, ui(() -> KmlChoice.fileName(NativeLib.getCurrentKml())));
        SystemClock.sleep(8000);   // the calculator starts and shows its first message
        if (Family.is48()) TypedKeys.press(activity, 150, 3000, 117);   // Try To Recover Memory? NO
    }

    @Test public void theDisplayStaysInViewAboveTheKeyboard() throws Exception {
        String before = shell("settings get secure " + SETTING);
        shell("settings put secure " + SETTING + " 1");      // an emulator has a keyboard of its own
        StringBuilder bad = new StringBuilder();
        String family = Family.is28() ? "twenty.eight" : Family.is42() ? "forty.two" : Family.is48() ? "forty.eight" : "seventy.one";
        String[] faces = Family.is28() ? new String[]{"real28c-adaptive.kml"} : Family.is42() ? new String[]{"real42s-adaptive.kml"}
                : Family.is48() ? new String[]{"real48gx-adaptive.kml"} : new String[]{"real71b-adaptive.kml", "real71b-terminal.kml"};
        int[] rotations = {UiAutomation.ROTATION_FREEZE_0, UiAutomation.ROTATION_FREEZE_90, UiAutomation.ROTATION_FREEZE_270};
        String[] names = {"upright", "turned left", "turned right"};
        try {
            for (String face : faces) {
                assertTrue(automation.setRotation(rotations[0]));
                open(face, family);
                Rect uprightHome = null;
                for (int i = 0; i < rotations.length; i++) {
                    String what = face + " " + names[i];
                    assertTrue(automation.setRotation(rotations[i]));
                    bad.append(settle(ui(() -> find(activity.getWindow().getDecorView())), what + ", turned", 8000, rotations[i]));
                    boolean wide = ui(() -> activity.getWindow().getDecorView().getWidth() > activity.getWindow().getDecorView().getHeight());
                    assertEquals(what + ": the screen is wide", i > 0, wide);
                    MainScreenView view = ui(() -> find(activity.getWindow().getDecorView()));
                    assertNotNull("the calculator's view", view);
                    Rect home = display(view);
                    if (i == 0) uprightHome = home;
                    int inkBefore = ink(home);
                    ui(() -> { view.toggleSoftKeyboard(); return null; });   // what the menu does
                    assertTrue(what + ": the keyboard comes", awaitKeyboard(true));
                    bad.append(settle(view, what + ", opening", 3000));
                    InputMethodManager manager = (InputMethodManager) activity.getSystemService(Context.INPUT_METHOD_SERVICE);
                    boolean whole = ui(manager::isFullscreenMode);
                    int height = top() + keyboard();
                    int top = whole ? 0 : height - keyboard();
                    Rect display = display(view);
                    shell("screencap -p /data/local/tmp/keyboard-" + what.replace(' ', '-') + ".png");   // stays when the app is uninstalled
                    if (!whole) bad.append(place(view, what + ", open"));
                    if (!whole && i > 0 && (Family.is28() || Family.is48())) {
                        bad.append(typing(view, face, what));
                        inkBefore = ink(display(view));   // the typing took the first message away
                    }
                    ui(() -> { view.toggleSoftKeyboard(); return null; });
                    assertTrue(what + ": the keyboard goes", awaitKeyboard(false));
                    bad.append(settle(view, what + ", closing", 3000));
                    int inkAfter = ink(display(view));
                    Log.i("TurnedKeyboard", what + ": whole screen " + whole + ", display " + display + ", keyboard from " + top + " of " + height
                            + ", between them " + (top - display.bottom) + ", dark pixels before " + inkBefore + ", after " + inkAfter);
                    if (whole) bad.append(what).append(": the keyboard takes the whole screen\n");
                    else if (!largeScreen() && display.bottom > top) bad.append(what).append(": the keyboard covers the display from ").append(top)
                            .append(", the display is ").append(display).append('\n');
                    bad.append(place(view, what + ", closed"));
                    if (!home.equals(display(view))) bad.append(what).append(": the display was ").append(home).append(", now ").append(display(view)).append('\n');
                    if (inkBefore < 20 || inkAfter < inkBefore / 2) bad.append(what).append(": the display had ").append(inkBefore)
                            .append(" dark pixels, after the keyboard ").append(inkAfter).append('\n');
                }
                // turned, and another calculator opened, with the keyboard still open
                MainScreenView view = ui(() -> find(activity.getWindow().getDecorView()));
                keyboardOpen(view, face + " turned right" + bad);
                bad.append(place(view, face + " turned right, open again"));
                assertTrue(automation.setRotation(rotations[1]));
                bad.append(settle(view, face + " turned from right to left", 8000, rotations[1]));
                keyboardOpen(view, face + " turned from right to left" + bad);
                bad.append(place(view, face + " turned from right to left"));
                Rect left = display(view);
                // upright with the keyboard open, and closed there: back where it was before all this
                assertTrue(automation.setRotation(rotations[0]));
                bad.append(settle(view, face + " upright again", 8000, rotations[0]));
                keyboardOpen(view, face + " upright again" + bad);
                bad.append(upright(view, face + " upright again, open", uprightHome));
                ui(() -> { view.hideSoftKeyboard(); return null; });
                assertTrue(face + " upright again: the keyboard goes", awaitKeyboard(false));
                bad.append(settle(view, face + " upright again, closing", 5000));
                bad.append(upright(view, face + " upright again, closed", uprightHome));
                // from upright to the side with the keyboard open: moved up as when it is opened there
                keyboardOpen(view, face + " upright, before the turn" + bad);
                assertTrue(automation.setRotation(rotations[1]));
                bad.append(settle(view, face + " turned left again", 8000, rotations[1]));
                keyboardOpen(view, face + " turned left again" + bad);
                bad.append(place(view, face + " turned left again"));
                if (!left.equals(display(view))) bad.append(face).append(" turned left again: the display was ").append(left).append(", now ").append(display(view)).append('\n');
                String other = Family.is28() ? "real28c-adaptive-compact.kml" : Family.is42() ? "real32sii-adaptive.kml"
                        : Family.is48() ? "real39g-adaptive.kml" : "real71b-adaptive-compact.kml";
                UnsavedState.discard(instrumentation.getTargetContext());
                activity.startActivity(new Intent("org.emuplus.action.NEW_FACE").putExtra("script", other)
                        .setClassName(instrumentation.getTargetContext().getPackageName(), "org.emulator." + family + ".MainActivity")
                        .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_SINGLE_TOP));
                doNotSave();
                for (int i = 0; i < 75 && !other.equals(ui(() -> KmlChoice.fileName(NativeLib.getCurrentKml()))); i++) SystemClock.sleep(200);
                SystemClock.sleep(2000);
                assertEquals("the other calculator\n" + bad, other, ui(() -> KmlChoice.fileName(NativeLib.getCurrentKml())));
                MainScreenView next = ui(() -> find(activity.getWindow().getDecorView()));
                Log.i("TurnedKeyboard", other + ": the same view " + (next == view) + ", keyboard after the question " + keyboard());
                keyboardOpen(next, other + bad);
                bad.append(place(next, face + " turned left, then " + other));
                assertTrue(automation.setRotation(rotations[0]));
                bad.append(settle(next, other + " turned upright", 8000, rotations[0]));
                keyboardOpen(next, other + " turned upright" + bad);
                bad.append(upright(next, other + " turned upright, open", null));
                Rect open = display(next);
                ui(() -> { next.hideSoftKeyboard(); return null; });
                assertTrue(other + " turned upright: the keyboard goes", awaitKeyboard(false));
                bad.append(settle(next, other + " turned upright, closing", 5000));
                bad.append(upright(next, other + " turned upright, closed", open));
                ui(() -> { activity.finish(); return null; });
                SystemClock.sleep(2000);
            }
        } finally {
            automation.setRotation(UiAutomation.ROTATION_UNFREEZE);
            shell(before.isEmpty() || before.equals("null") ? "settings delete secure " + SETTING : "settings put secure " + SETTING + " " + before);
            UnsavedState.discard(instrumentation.getTargetContext());
            EmuApplication.getSettings().putString("lastDocument", "");
        }
        assertEquals("", bad.toString());
    }
}
