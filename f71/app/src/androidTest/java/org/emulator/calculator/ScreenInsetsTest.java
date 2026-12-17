package org.emulator.calculator;

import static org.junit.Assert.assertTrue;

import android.app.Activity;
import android.app.Dialog;
import android.content.Context;
import android.content.Intent;
import android.app.UiAutomation;
import android.graphics.Bitmap;
import android.graphics.Rect;
import android.util.Log;
import android.os.SystemClock;
import android.view.View;
import android.view.ViewGroup;

import androidx.core.graphics.Insets;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowInsetsCompat;
import androidx.fragment.app.DialogFragment;
import androidx.fragment.app.Fragment;
import androidx.fragment.app.FragmentActivity;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;
import androidx.test.runner.lifecycle.ActivityLifecycleMonitorRegistry;
import androidx.test.runner.lifecycle.Stage;

import org.junit.Assume;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.File;
import java.io.FileOutputStream;
import java.util.ArrayList;
import java.util.List;

/**
 * Every full-window screen keeps its title bar clear of the status bar and the
 * display cutout. Since Android 15 an app that targets API 35 is drawn edge to
 * edge, dialogs included, so a screen must apply the window insets itself.
 * For each screen the app has (Settings, About, Help Topics, Printer, Debugger, and
 * Emu71+'s Port Configuration), in portrait and in landscape, the test opens
 * it, checks that its toolbar lies inside the window minus the system bar and
 * cutout insets, saves a screenshot to the app's external files directory
 * (insets/), and closes it. On Port Configuration, MODULES must be a toolbar
 * action, not in the overflow menu. Run it with a display cutout emulated:
 * adb shell cmd overlay enable com.android.internal.display.cutout.emulation.tall
 * and -e screenInsets true.
 */
@RunWith(AndroidJUnit4.class)
public class ScreenInsetsTest {
    private static final String TAG = "ScreenInsets";
    /** MainActivity methods that open a full-window screen, where the app has them. */
    private static final String[] SCREENS = {"OnSettings", "OnAbout", "OnTopics", "OnViewPrinter", "Debugger", "OnPortConfiguration"};

    private static void onMain(Runnable r) {
        InstrumentationRegistry.getInstrumentation().runOnMainSync(r);
    }

    /** The resumed activity, without ActivityScenario.onActivity: that waits for the app to be idle, and a running calculator never is. */
    private static FragmentActivity resumed() {
        final FragmentActivity[] a = {null};
        onMain(() -> {
            for (Activity r : ActivityLifecycleMonitorRegistry.getInstance().getActivitiesInStage(Stage.RESUMED))
                if (r instanceof FragmentActivity) a[0] = (FragmentActivity) r;
        });
        return a[0];
    }

    private static DialogFragment shownDialog(FragmentActivity a) {
        DialogFragment shown = null;
        for (Fragment f : a.getSupportFragmentManager().getFragments())
            if (f instanceof DialogFragment && ((DialogFragment) f).getDialog() != null && ((DialogFragment) f).getDialog().isShowing())
                shown = (DialogFragment) f;
        return shown;
    }

    private static View findToolbar(View v) {
        if (v instanceof androidx.appcompat.widget.Toolbar || v instanceof android.widget.Toolbar) return v.isShown() ? v : null;
        if (v instanceof ViewGroup)
            for (int i = 0; i < ((ViewGroup) v).getChildCount(); i++) {
                View t = findToolbar(((ViewGroup) v).getChildAt(i));
                if (t != null) return t;
            }
        return null;
    }

    private static void screenshot(Context context, String name) throws Exception {
        Bitmap shot = InstrumentationRegistry.getInstrumentation().getUiAutomation().takeScreenshot();
        if (shot == null) return;
        File dir = new File(context.getExternalFilesDir(null), "insets");
        //noinspection ResultOfMethodCallIgnored
        dir.mkdirs();
        try (FileOutputStream out = new FileOutputStream(new File(dir, name + ".png"))) {
            shot.compress(Bitmap.CompressFormat.PNG, 100, out);
        }
    }

    @Test
    public void toolbarsClearTheSystemBarsAndCutout() throws Exception {
        Assume.assumeTrue("true".equals(InstrumentationRegistry.getArguments().getString("screenInsets")));
        Context target = InstrumentationRegistry.getInstrumentation().getTargetContext();
        Intent launch = target.getPackageManager().getLaunchIntentForPackage(target.getPackageName());
        List<String> failures = new ArrayList<>();
        launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        target.startActivity(launch);
        {
            UiAutomation automation = InstrumentationRegistry.getInstrumentation().getUiAutomation();
            final FragmentActivity[] activity = {null};
            for (long end = SystemClock.uptimeMillis() + 10000; resumed() == null && SystemClock.uptimeMillis() < end; )
                Thread.sleep(100);
            Thread.sleep(1000);
            for (int rotation : new int[]{UiAutomation.ROTATION_FREEZE_0, UiAutomation.ROTATION_FREEZE_90}) {
                automation.setRotation(rotation);
                final boolean landscape = rotation == UiAutomation.ROTATION_FREEZE_90;
                final int[] size = {0, 0};
                // wait for the resumed activity's window to take the new orientation
                for (long end = SystemClock.uptimeMillis() + 8000; SystemClock.uptimeMillis() < end; Thread.sleep(100)) {
                    activity[0] = resumed();
                    if (activity[0] == null) continue;
                    onMain(() -> { View d = activity[0].getWindow().getDecorView(); size[0] = d.getWidth(); size[1] = d.getHeight(); });
                    if (size[0] > 0 && (size[0] > size[1]) == landscape) break;
                }
                Thread.sleep(500);
                activity[0] = resumed();
                if (activity[0] == null) { failures.add("no resumed activity after rotating"); break; }
                onMain(() -> { View d = activity[0].getWindow().getDecorView(); size[0] = d.getWidth(); size[1] = d.getHeight(); });
                String o = size[1] > size[0] ? "portrait" : "landscape";
                screenshot(target, "main-" + o);
                for (String method : SCREENS) {
                    final java.lang.reflect.Method[] m = {null};
                    if (!method.equals("Debugger")) {
                        try {
                            m[0] = activity[0].getClass().getDeclaredMethod(method);
                            m[0].setAccessible(true);
                        } catch (NoSuchMethodException e) {
                            continue;
                        }
                    }
                    onMain(() -> {
                        if (m[0] == null) { DebuggerFragment.show(activity[0].getSupportFragmentManager()); return; }
                        try { m[0].invoke(activity[0]); } catch (ReflectiveOperationException e) { throw new AssertionError(e); }
                    });
                    // check until the screen is laid out clear of the bars, at most 4 s; then report
                    final String[] result = {null};
                    for (long end = SystemClock.uptimeMillis() + 4000; ; Thread.sleep(100)) {
                        onMain(() -> {
                            DialogFragment f = shownDialog(activity[0]);
                            if (f == null) { result[0] = "no screen shown"; return; }
                            Dialog dialog = f.getDialog();
                            View decor = dialog.getWindow().getDecorView();
                            WindowInsetsCompat insets = ViewCompat.getRootWindowInsets(decor);
                            Insets bars = insets == null ? Insets.NONE
                                    : insets.getInsets(WindowInsetsCompat.Type.systemBars() | WindowInsetsCompat.Type.displayCutout());
                            View toolbar = findToolbar(decor);
                            if (toolbar == null && f.getView() instanceof ViewGroup && ((ViewGroup) f.getView()).getChildCount() > 0)
                                toolbar = ((ViewGroup) f.getView()).getChildAt(0);      // the debugger's header
                            if (toolbar == null) { result[0] = f.getClass().getSimpleName() + ": no toolbar"; return; }
                            int[] at = new int[2];
                            toolbar.getLocationInWindow(at);
                            Rect safe = new Rect(bars.left, bars.top, decor.getWidth() - bars.right, decor.getHeight() - bars.bottom);
                            Rect bar = new Rect(at[0], at[1], at[0] + toolbar.getWidth(), at[1] + toolbar.getHeight());
                            StringBuilder s = new StringBuilder(f.getClass().getSimpleName() + " " + o + ": toolbar " + bar.toShortString()
                                    + ", window " + decor.getWidth() + "x" + decor.getHeight() + ", insets " + bars);
                            boolean ok = safe.contains(bar);
                            int modulesId = activity[0].getResources().getIdentifier("menu_port_settings_modules", "id", activity[0].getPackageName());
                            if (method.equals("OnPortConfiguration") && modulesId != 0) {
                                View modules = toolbar.findViewById(modulesId);
                                boolean shown = modules != null && modules.isShown();
                                s.append(", MODULES ").append(shown ? "in the toolbar" : "NOT in the toolbar");
                                ok = ok && shown;
                            }
                            result[0] = (ok ? "OK " : "FAIL ") + s;
                        });
                        if (result[0].startsWith("OK ") || SystemClock.uptimeMillis() >= end) break;
                    }
                    Log.i(TAG, result[0]);
                    if (!result[0].startsWith("OK ")) failures.add(result[0]);
                    screenshot(target, method.replaceFirst("^On", "").toLowerCase() + "-" + o);
                    onMain(() -> {
                        DialogFragment f = shownDialog(activity[0]);
                        if (f != null) f.dismissAllowingStateLoss();
                    });
                    final boolean[] closed = {false};
                    for (long end = SystemClock.uptimeMillis() + 3000; !closed[0] && SystemClock.uptimeMillis() < end; Thread.sleep(100))
                        onMain(() -> closed[0] = shownDialog(activity[0]) == null);
                }
            }
            automation.setRotation(UiAutomation.ROTATION_UNFREEZE);
            FragmentActivity last = resumed();
            if (last != null) onMain(last::finish);
        }
        assertTrue(String.join("\n", failures), failures.isEmpty());
    }
}
