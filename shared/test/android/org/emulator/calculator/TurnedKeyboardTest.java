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
import android.view.View;
import android.view.ViewGroup;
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
 * the whole screen unless the app asks it not to. The log has the place of the display and of the keyboard.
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
        Bitmap screen = automation.takeScreenshot();
        assertNotNull("a picture of the screen", screen);
        Bitmap picture = screen.copy(Bitmap.Config.ARGB_8888, false);
        Rect r = new Rect(display);
        assertTrue("the display " + display + " is on the screen", r.intersect(0, 0, picture.getWidth(), picture.getHeight()));
        int[] pixels = new int[r.width() * r.height()];
        picture.getPixels(pixels, 0, r.width(), r.left, r.top, r.width(), r.height());
        int dark = 0;
        for (int p : pixels) if (((p >> 16 & 255) * 3 + (p >> 8 & 255) * 6 + (p & 255)) / 10 < 90) dark++;
        return dark;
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
                for (int i = 0; i < rotations.length; i++) {
                    String what = face + " " + names[i];
                    assertTrue(automation.setRotation(rotations[i]));
                    SystemClock.sleep(2500);
                    boolean wide = ui(() -> activity.getWindow().getDecorView().getWidth() > activity.getWindow().getDecorView().getHeight());
                    assertEquals(what + ": the screen is wide", i > 0, wide);
                    MainScreenView view = ui(() -> find(activity.getWindow().getDecorView()));
                    assertNotNull("the calculator's view", view);
                    int inkBefore = ink(display(view));
                    ui(() -> { view.toggleSoftKeyboard(); return null; });   // what the menu does
                    assertTrue(what + ": the keyboard comes", awaitKeyboard(true));
                    SystemClock.sleep(1500);
                    InputMethodManager manager = (InputMethodManager) activity.getSystemService(Context.INPUT_METHOD_SERVICE);
                    boolean whole = ui(manager::isFullscreenMode);
                    int height = ui(() -> {
                        int[] at = new int[2];
                        View decor = activity.getWindow().getDecorView();
                        decor.getLocationOnScreen(at);
                        return at[1] + decor.getHeight();
                    });
                    int top = whole ? 0 : height - keyboard();
                    Rect display = display(view);
                    shell("screencap -p /data/local/tmp/keyboard-" + what.replace(' ', '-') + ".png");   // stays when the app is uninstalled
                    ui(() -> { view.toggleSoftKeyboard(); return null; });
                    assertTrue(what + ": the keyboard goes", awaitKeyboard(false));
                    SystemClock.sleep(1000);
                    int inkAfter = ink(display(view));
                    Log.i("TurnedKeyboard", what + ": whole screen " + whole + ", display " + display + ", keyboard from " + top + " of " + height
                            + ", between them " + (top - display.bottom) + ", dark pixels before " + inkBefore + ", after " + inkAfter);
                    if (whole) bad.append(what).append(": the keyboard takes the whole screen\n");
                    else if (display.bottom > top) bad.append(what).append(": the keyboard covers the display from ").append(top)
                            .append(", the display is ").append(display).append('\n');
                    if (inkBefore < 20 || inkAfter < inkBefore / 2) bad.append(what).append(": the display had ").append(inkBefore)
                            .append(" dark pixels, after the keyboard ").append(inkAfter).append('\n');
                }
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
