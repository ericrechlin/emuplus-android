// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.calculator;

import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import android.app.Instrumentation;
import android.app.UiAutomation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Rect;
import android.os.Build;
import android.os.SystemClock;
import android.view.DisplayCutout;
import android.view.MenuItem;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;

import androidx.fragment.app.DialogFragment;
import androidx.fragment.app.FragmentActivity;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import com.google.android.material.navigation.NavigationView;

import org.junit.After;
import org.junit.Assume;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.File;
import java.io.FileOutputStream;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/**
 * The camera cutout of a phone covers no part of the calculator, the side panel or the printer, upright and turned
 * to both sides. For a device without a cutout, Android shows one after
 * {@code adb shell cmd overlay enable com.android.internal.display.cutout.emulation.tall} (or hole, corner, double).
 */
@RunWith(AndroidJUnit4.class)
public class CutoutTest {
    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();
    private final UiAutomation automation = instrumentation.getUiAutomation();
    private FragmentActivity activity;
    private boolean panelBefore;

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

    @Before public void start() {
        UnsavedState.discard(instrumentation.getTargetContext());
        panelBefore = EmuApplication.getSettings().getBoolean("settings_side_panel", false);
    }

    @After public void finish() throws Exception {
        automation.setRotation(UiAutomation.ROTATION_UNFREEZE);
        EmuApplication.getSettings().putBoolean("settings_side_panel", panelBefore);
        close();
        UnsavedState.discard(instrumentation.getTargetContext());
        EmuApplication.getSettings().putString("lastDocument", "");
    }

    private void launch(boolean panel) throws Exception {
        EmuApplication.getSettings().putBoolean("settings_side_panel", panel);
        String family = Family.is28() ? "twenty.eight" : Family.is42() ? "forty.two" : Family.is48() ? "forty.eight" : "seventy.one";
        String kml = Family.is28() ? "real28c-adaptive.kml" : Family.is42() ? "real42s-adaptive.kml"
                : Family.is48() ? "real48gx-adaptive.kml" : "real71b-adaptive.kml";
        Intent intent = new Intent("org.emuplus.action.NEW_FACE").setClassName(instrumentation.getTargetContext().getPackageName(),
                "org.emulator." + family + ".MainActivity").putExtra("script", kml);
        activity = (FragmentActivity) instrumentation.startActivitySync(
                intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
        await("a calculator is open", NativeLib::isDocumentAvailable);
        SystemClock.sleep(2000);
    }

    private void close() throws Exception {
        if (activity == null) return;
        FragmentActivity closing = activity;
        activity = null;
        ui(() -> { closing.finish(); return null; });
        await("the app is closed", closing::isDestroyed);
    }

    private static <T> void collect(View view, Class<T> type, List<T> out) {
        if (type.isInstance(view) && view.isShown()) out.add(type.cast(view));
        if (view instanceof ViewGroup)
            for (int i = 0; i < ((ViewGroup) view).getChildCount(); i++) collect(((ViewGroup) view).getChildAt(i), type, out);
    }

    private void picture(String name) throws Exception {
        SystemClock.sleep(500);
        Bitmap screen = automation.takeScreenshot();
        File folder = new File(activity.getExternalFilesDir(null), "shots");
        folder.mkdirs();
        try (FileOutputStream out = new FileOutputStream(new File(folder, name + ".png"))) {
            screen.compress(Bitmap.CompressFormat.PNG, 90, out);
        }
    }

    /** No view of this window that shows or takes something may reach under the cutout. */
    private void check(String name, View decor, List<View> views) throws Exception {
        assertFalse(name + ": something to look at", views.isEmpty());
        ui(() -> {
            WindowInsets insets = decor.getRootWindowInsets();
            DisplayCutout cutout = insets == null ? null : insets.getDisplayCutout();
            // null: Android keeps this whole window away from the cutout
            List<Rect> holes = cutout == null ? new ArrayList<>() : cutout.getBoundingRects();
            for (View view : views) {
                int[] at = new int[2];
                view.getLocationInWindow(at);
                Rect box = new Rect(at[0], at[1], at[0] + view.getWidth(), at[1] + view.getHeight());
                for (Rect hole : holes)
                    assertFalse(name + ": " + view.getClass().getSimpleName() + " " + box + " under the cutout " + hole,
                            Rect.intersects(box, hole));
            }
            return null;
        });
    }

    private List<View> parts(View decor) throws Exception {
        return ui(() -> {
            List<View> out = new ArrayList<>();
            for (Class<? extends View> type : new Class[]{MainScreenView.class, PrinterPaperView.class,
                    com.google.android.material.tabs.TabLayout.class, androidx.appcompat.widget.Toolbar.class,
                    android.widget.ImageButton.class}) {
                List<View> found = new ArrayList<>();
                collect(decor, (Class<View>) type, found);
                out.addAll(found);
            }
            return out;
        });
    }

    private interface Step { void at(String side) throws Exception; }

    private void turned(Step step) throws Exception {
        int[] rotations = {UiAutomation.ROTATION_FREEZE_0, UiAutomation.ROTATION_FREEZE_90, UiAutomation.ROTATION_FREEZE_270};
        String[] names = {"upright", "left", "right"};
        for (int i = 0; i < rotations.length; i++) {
            automation.setRotation(rotations[i]);
            SystemClock.sleep(3500);
            step.at(names[i]);
        }
    }

    private void needsCutout() throws Exception {
        Assume.assumeTrue(Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q);
        Assume.assumeTrue("this device has a cutout", ui(() -> activity.getWindowManager().getDefaultDisplay().getCutout() != null));
    }

    @Test public void theCalculatorIsClearOfTheCamera() throws Exception {
        launch(false);
        needsCutout();
        turned(side -> {
            View decor = activity.getWindow().getDecorView();
            picture("cutout-" + side);
            check(side, decor, parts(decor));
        });
    }

    @Test public void theSidePanelIsClearOfTheCamera() throws Exception {
        Assume.assumeFalse("no side panel", Family.is71());
        launch(true);
        needsCutout();
        turned(side -> {
            View decor = activity.getWindow().getDecorView();
            await("the printer in the side panel", () -> {
                List<PrinterPaperView> papers = new ArrayList<>();
                collect(decor, PrinterPaperView.class, papers);
                return !papers.isEmpty();
            });
            picture("cutout-panel-" + side);
            check("panel " + side, decor, parts(decor));
        });
    }

    @Test public void thePrinterScreenIsClearOfTheCamera() throws Exception {
        launch(false);
        needsCutout();
        MenuItem item = ui(() -> {
            View menu = activity.findViewById(activity.getResources().getIdentifier("nav_view", "id", activity.getPackageName()));
            return ((NavigationView) menu).getMenu().findItem(
                    activity.getResources().getIdentifier("nav_show_printer", "id", activity.getPackageName()));
        });
        Assume.assumeTrue("a printer", item != null && item.isVisible());
        ui(() -> ((NavigationView.OnNavigationItemSelectedListener) activity).onNavigationItemSelected(item));
        await("the printer screen", () -> activity.getSupportFragmentManager().findFragmentByTag("PrinterSimulatorFragment") != null);
        turned(side -> {
            View decor = ui(() -> ((DialogFragment) activity.getSupportFragmentManager()
                    .findFragmentByTag("PrinterSimulatorFragment")).requireDialog().getWindow().getDecorView());
            picture("cutout-printer-" + side);
            check("printer " + side, decor, parts(decor));
        });
    }
}
