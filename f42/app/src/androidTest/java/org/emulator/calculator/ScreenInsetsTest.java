package org.emulator.calculator;

import static org.junit.Assert.*;

import android.app.Activity;
import android.app.Instrumentation;
import android.app.UiAutomation;
import android.content.Context;
import android.content.Intent;
import android.graphics.Rect;
import android.os.SystemClock;
import android.util.Log;
import android.view.Choreographer;
import android.view.View;
import android.view.ViewGroup;

import androidx.core.graphics.Insets;
import androidx.core.view.OneShotPreDrawListener;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowInsetsCompat;
import androidx.fragment.app.DialogFragment;
import androidx.fragment.app.Fragment;
import androidx.fragment.app.FragmentManager;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;
import androidx.test.runner.lifecycle.ActivityLifecycleMonitorRegistry;
import androidx.test.runner.lifecycle.Stage;

import com.google.android.material.navigation.NavigationView;

import org.emulator.forty.two.MainActivity;
import org.emulator.forty.two.R;
import org.emulator.forty.two.SettingsFragment;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.TimeoutException;

/** API 35 draws full-window dialogs edge to edge. Exercise both orientations with a cutout. */
@RunWith(AndroidJUnit4.class)
public class ScreenInsetsTest {
    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();

    // A running calculator never idles. Check actual window state on the UI thread each frame.
    private <T> T await(String description, Callable<T> condition) throws Exception {
        // Cold launches can spend most of the first frames loading the ROM.
        long deadline = SystemClock.uptimeMillis() + 60_000;
        do {
            FutureTask<T> frame = new FutureTask<>(condition);
            instrumentation.runOnMainSync(() ->
                    Choreographer.getInstance().postFrameCallback(time -> frame.run()));
            T value = frame.get(60, TimeUnit.SECONDS);
            if (value != null) return value;
        } while (SystemClock.uptimeMillis() < deadline);
        throw new AssertionError("Timed out waiting for " + description);
    }

    private static MainActivity resumed() {
        for (Activity activity : ActivityLifecycleMonitorRegistry.getInstance().getActivitiesInStage(Stage.RESUMED))
            if (activity instanceof MainActivity) return (MainActivity) activity;
        return null;
    }

    private static boolean laidOut(View decor, int rotation) {
        return decor.isAttachedToWindow() && decor.isLaidOut() && decor.getWidth() > 0 && decor.getHeight() > 0
                && decor.getDisplay().getRotation() == rotation && ViewCompat.getRootWindowInsets(decor) != null;
    }

    private static void checkHeader(String name, DialogFragment screen, View decor, int rotation) {
        assertTrue(name + " window has no layout or insets", laidOut(decor, rotation));
        View toolbar = screen instanceof DebuggerFragment
                ? ((ViewGroup) screen.requireView()).getChildAt(0) : decor.findViewById(R.id.my_toolbar);
        assertNotNull(name, toolbar);
        assertTrue(name, toolbar.isShown() && toolbar.getWidth() > 0 && toolbar.getHeight() > 0);
        Insets bars = ViewCompat.getRootWindowInsets(decor).getInsets(
                WindowInsetsCompat.Type.systemBars() | WindowInsetsCompat.Type.displayCutout());
        Rect safe = new Rect(bars.left, bars.top, decor.getWidth() - bars.right, decor.getHeight() - bars.bottom);
        int[] at = new int[2];
        toolbar.getLocationInWindow(at);
        Rect bar = new Rect(at[0], at[1], at[0] + toolbar.getWidth(), at[1] + toolbar.getHeight());
        String bounds = name + " toolbar " + bar + ", safe area " + safe;
        Log.i("ScreenInsets", bounds);
        assertTrue(bounds, safe.contains(bar));
    }

    private void checkScreen(int rotation, int item, Class<? extends DialogFragment> type) throws Exception {
        String name = type.getSimpleName() + " at rotation " + rotation;
        FutureTask<DialogFragment> measured = await(name + " menu", () -> {
            MainActivity current = resumed();
            if (current == null || !laidOut(current.getWindow().getDecorView(), rotation)) return null;
            NavigationView nav = current.findViewById(R.id.nav_view);
            assertTrue(name, nav.getMenu().performIdentifierAction(item, 0));
            FragmentManager manager = current.getSupportFragmentManager();
            manager.executePendingTransactions();
            for (Fragment fragment : manager.getFragments()) {
                if (!type.isInstance(fragment)) continue;
                DialogFragment screen = type.cast(fragment);
                assertTrue(name, screen.requireDialog().isShowing());
                View decor = screen.requireDialog().getWindow().getDecorView();
                // Measure after insets and layout, even if another window has input focus.
                FutureTask<DialogFragment> task = new FutureTask<>(() -> {
                    checkHeader(name, screen, decor, rotation);
                    return screen;
                });
                OneShotPreDrawListener.add(decor, task);
                return task;
            }
            throw new AssertionError(name + " did not open");
        });
        try {
            DialogFragment shown = measured.get(60, TimeUnit.SECONDS);
            instrumentation.runOnMainSync(shown::dismissNow);
        } catch (TimeoutException timeout) {
            throw new AssertionError(name + " did not draw", timeout);
        }
    }

    @Test public void toolbarsClearTheSystemBarsAndCutout() throws Exception {
        Context target = instrumentation.getTargetContext();
        Intent launch = target.getPackageManager().getLaunchIntentForPackage(target.getPackageName());
        UiAutomation automation = instrumentation.getUiAutomation();
        try {
            Boolean firstPortrait = null;
            for (int rotation : new int[]{UiAutomation.ROTATION_FREEZE_0, UiAutomation.ROTATION_FREEZE_90}) {
                assertTrue(automation.setRotation(rotation));
                if (firstPortrait == null)
                    target.startActivity(launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
                Boolean previous = firstPortrait;
                firstPortrait = await("calculator at rotation " + rotation, () -> {
                    MainActivity current = resumed();
                    if (current == null) return null;
                    View decor = current.getWindow().getDecorView();
                    if (!laidOut(decor, rotation)) return null;
                    boolean portrait = decor.getHeight() > decor.getWidth();
                    return previous == null || previous != portrait ? portrait : null;
                });
                checkScreen(rotation, R.id.nav_settings, SettingsFragment.class);
                checkScreen(rotation, R.id.nav_about, InfoFragment.class);
                checkScreen(rotation, R.id.nav_help, InfoWebFragment.class);
                checkScreen(rotation, R.id.nav_show_printer, PrinterSimulatorFragment.class);
                checkScreen(rotation, R.id.nav_debugger, DebuggerFragment.class);
            }
        } finally {
            automation.setRotation(UiAutomation.ROTATION_UNFREEZE);
            instrumentation.runOnMainSync(() -> {
                MainActivity last = resumed();
                if (last != null) last.finish();
            });
        }
    }
}
