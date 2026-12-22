// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertTrue;
import static org.junit.Assume.assumeTrue;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ShortcutManager;
import android.graphics.drawable.Icon;
import android.os.Build;
import android.os.SystemClock;
import android.view.accessibility.AccessibilityNodeInfo;

import androidx.fragment.app.FragmentActivity;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;
import androidx.test.runner.lifecycle.ActivityLifecycleMonitorRegistry;
import androidx.test.runner.lifecycle.Stage;

import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.File;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/**
 * What a start of the calculator asks for (New in the list of calculators, a home-screen shortcut) is done
 * once and to the right calculator: the one in use is not replaced when Android creates the screen again, New
 * gives a new one also for the model that is open, and a shortcut goes on with the calculator it fits.
 */
@RunWith(AndroidJUnit4.class)
public class StartRequestTest {
    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();
    private final Context context = instrumentation.getTargetContext();
    private String kml, saved;

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    private void await(String what, Callable<Boolean> condition) throws Exception {
        long deadline = SystemClock.uptimeMillis() + 30000;
        while (!ui(condition)) {
            assertTrue(what, SystemClock.uptimeMillis() < deadline);
            SystemClock.sleep(100);
        }
    }

    /** The calculator's activity in front, or null. */
    private static Activity shown() {
        for (Activity a : ActivityLifecycleMonitorRegistry.getInstance().getActivitiesInStage(Stage.RESUMED))
            if (a.getClass().getSimpleName().equals("MainActivity")) return a;
        return null;
    }

    private Intent intent(String action) {
        String family = Family.is28() ? "twenty.eight" : Family.is42() ? "forty.two"
                : Family.is48() ? "forty.eight" : "seventy.one";
        return new Intent(action).setClassName(context.getPackageName(), "org.emulator." + family + ".MainActivity");
    }

    private Intent newFace() {
        return intent("org.emuplus.action.NEW_FACE").putExtra("script", kml);
    }

    private void launch(Intent intent) {
        instrumentation.startActivitySync(intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
    }

    private void awaitCalculator() throws Exception {
        await(kml + " is open", () -> shown() != null && NativeLib.isDocumentAvailable()
                && kml.equals(KmlChoice.fileName(NativeLib.getCurrentKml())));
        SystemClock.sleep(2500);
    }

    /** A new calculator that then has a file, as after Save As. */
    private void savedCalculator() throws Exception {
        launch(newFace());
        awaitCalculator();
        File file = LocalFileProvider.file(context, "start-" + System.nanoTime() + ".state");
        saved = "content://" + LocalFileProvider.AUTHORITY + "/" + file.getName();
        assertEquals("Save As", 1, (int) ui(() -> NativeLib.onFileSaveAs(saved)));
        EmuApplication.getSettings().putString("lastDocument", saved);
        UnsavedState.discard(context);
        assertEquals(saved, NativeLib.getCurrentFilename());
    }

    @Before public void start() {
        // not the faces the app starts with
        kml = Family.is28() ? "real28c-adaptive-compact.kml" : Family.is42() ? "real32sii-adaptive.kml"
                : Family.is48() ? "real39g-adaptive.kml" : "real71b-adaptive-compact.kml";
        UnsavedState.discard(context);
    }

    @After public void finish() throws Exception {
        Activity activity = ui(StartRequestTest::shown);
        if (activity != null) {
            ui(() -> { activity.finish(); return null; });
            await("the app is closed", activity::isDestroyed);
        }
        UnsavedState.discard(context);
        EmuApplication.getSettings().putString("lastDocument", "");
    }

    private void recreate() throws Exception {
        Activity before = ui(StartRequestTest::shown);
        ui(() -> { before.recreate(); return null; });
        await("the activity is created again", () -> shown() != null && shown() != before && before.isDestroyed());
    }

    @Test public void newIsNotRepeatedWhenAndroidCreatesTheScreenAgain() throws Exception {
        savedCalculator();
        recreate();
        awaitCalculator();
        assertEquals("the calculator in use comes back", saved, NativeLib.getCurrentFilename());
    }

    @Test public void newOnTheOpenModelMakesANewCalculator() throws Exception {
        savedCalculator();
        context.startActivity(newFace().addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_SINGLE_TOP));
        await("a new calculator without a file", () -> NativeLib.isDocumentAvailable() && NativeLib.getCurrentFilename().isEmpty());
        awaitCalculator();
    }

    @Test public void theRestoredPrinterScreenDoesNotCrash() throws Exception {
        savedCalculator();
        ui(() -> {
            PrinterSimulatorFragment printer = new PrinterSimulatorFragment();
            printer.setPrinterSimulator(new PrinterSimulator());
            printer.show(((FragmentActivity) shown()).getSupportFragmentManager(), "printer-test");
            return null;
        });
        await("the printer screen", () -> printer() != null && printer().getView() != null);
        recreate();
        await("the copy without a printer closes", () -> printer() == null);
        awaitCalculator();
    }

    private static androidx.fragment.app.Fragment printer() {
        Activity activity = shown();
        return activity == null ? null : ((FragmentActivity) activity).getSupportFragmentManager().findFragmentByTag("printer-test");
    }

    private boolean clickButton(String label) {
        return click(instrumentation.getUiAutomation().getRootInActiveWindow(), label);
    }

    private static boolean click(AccessibilityNodeInfo node, String label) {
        if (node == null) return false;
        CharSequence text = node.getText();
        if (text != null && node.isClickable() && text.toString().toLowerCase(java.util.Locale.US).startsWith(label)
                && node.performAction(AccessibilityNodeInfo.ACTION_CLICK)) return true;
        for (int i = 0; i < node.getChildCount(); i++) if (click(node.getChild(i), label)) return true;
        return false;
    }

    @Test public void aShortcutGoesOnWithTheCalculatorItFits() throws Exception {
        assumeTrue(Build.VERSION.SDK_INT >= Build.VERSION_CODES.O);
        savedCalculator();
        String script = NativeLib.getCurrentKml();
        Intent shortcut = intent(FaceShortcuts.OPEN_FACE)
                .putExtra(FaceShortcuts.EXTRA_KML, script).putExtra(FaceShortcuts.EXTRA_FOLDER, "");
        if (!FaceShortcuts.isPinned(context, script, "")) {
            ShortcutManager manager = context.getSystemService(ShortcutManager.class);
            assertNotNull(manager);
            assumeTrue("the home screen takes shortcuts", manager.isRequestPinShortcutSupported());
            // The home screen of a busy device can miss a request or stop answering for a while: ask again.
            for (int attempt = 0; attempt < 4 && !FaceShortcuts.isPinned(context, script, ""); attempt++) {
                clickButton("wait");
                await("the calculator is in front", () -> shown() != null);
                assertTrue(ui(() -> FaceShortcuts.pin(shown(), manager, "start-request-test", script, script,
                        Icon.createWithResource(context, android.R.drawable.sym_def_app_icon), shortcut)));
                long deadline = SystemClock.uptimeMillis() + 20000;
                while (!FaceShortcuts.isPinned(context, script, "") && SystemClock.uptimeMillis() < deadline) {
                    if (!clickButton("add")) clickButton("wait");
                    SystemClock.sleep(1000);
                }
                if (!FaceShortcuts.isPinned(context, script, "") && ui(StartRequestTest::shown) == null)
                    instrumentation.getUiAutomation().performGlobalAction(android.accessibilityservice.AccessibilityService.GLOBAL_ACTION_BACK);
            }
            assertTrue("the shortcut is on the home screen", FaceShortcuts.isPinned(context, script, ""));
        }
        await("the calculator is back in front", () -> shown() != null);
        Activity first = ui(StartRequestTest::shown);
        ui(() -> { first.finish(); return null; });
        await("the app is closed", first::isDestroyed);

        launch(new Intent(shortcut));
        awaitCalculator();
        assertEquals("the calculator in use stays", saved, NativeLib.getCurrentFilename());
    }
}
