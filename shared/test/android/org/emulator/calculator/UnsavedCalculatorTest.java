package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.os.SystemClock;
import android.view.View;
import android.view.ViewGroup;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/** A calculator that was never saved to a file is still there, with what was typed, when the app starts again. */
@RunWith(AndroidJUnit4.class)
public class UnsavedCalculatorTest {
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
    }

    private static void press(int... keys) {
        for (int key : keys) {
            NativeLib.keyDown(key);
            SystemClock.sleep(150);
            NativeLib.keyUp(key);
            SystemClock.sleep(400);
        }
        SystemClock.sleep(1500);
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

    @Test public void neverSavedCalculatorComesBack() throws Exception {
        // Not the face the app starts with, so that a fresh calculator cannot pass for this one.
        String kml = Family.is28() ? "real28c-adaptive-compact.kml" : Family.is42() ? "real32sii-adaptive.kml"
                : Family.is48() ? "real39g-adaptive.kml" : "real71b-adaptive-compact.kml";
        // A file was open before: New must still give a new calculator.
        EmuApplication.getSettings().putString("lastDocument",
                new java.io.File(instrumentation.getTargetContext().getFilesDir(), "earlier-state").getAbsolutePath());
        launch(kml);
        awaitCalculator(kml);
        if (Family.is48()) press(117);     // F6 is OK: a new HP 39G shows "Memory Clear" and takes no digits before
        Bitmap empty = lcd();
        press('1', '2', '3', '4', '5');
        Bitmap typed = lcd();
        assertFalse("typing shows on the display", typed.sameAs(empty));
        assertEquals("never saved", "", NativeLib.getCurrentFilename());
        close();
        assertTrue("the calculator is kept", UnsavedState.file(instrumentation.getTargetContext()).isFile());

        launch(null);
        awaitCalculator(kml);
        assertEquals("still without a file", "", NativeLib.getCurrentFilename());
        // (the HP-71B's cursor blinks)
        await("the display is as it was left", () -> picture().sameAs(typed));
    }
}
