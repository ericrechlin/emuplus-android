package org.emulator.calculator;

import static org.junit.Assert.*;

import android.app.Instrumentation;
import android.app.UiAutomation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Rect;
import android.os.SystemClock;
import android.util.Log;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;

import androidx.core.graphics.Insets;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowInsetsCompat;
import androidx.fragment.app.DialogFragment;
import androidx.fragment.app.Fragment;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import com.google.android.material.navigation.NavigationView;

import org.emulator.twenty.eight.MainActivity;
import org.emulator.twenty.eight.R;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.File;
import java.io.FileOutputStream;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/** API 35 draws full-window dialogs edge to edge. Exercise both layouts with a display cutout. */
@RunWith(AndroidJUnit4.class)
public class ScreenInsetsTest {
    private static final int[] SCREENS = {R.id.nav_settings, R.id.nav_about, R.id.nav_help,
            R.id.nav_show_printer, R.id.nav_debugger};
    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();

    private <T> T ui(Callable<T> fn) throws Exception {
        FutureTask<T> task = new FutureTask<>(fn);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    // A running calculator continuously repaints. Wait for the particular window, not global idle.
    private <T> T await(String what, Callable<T> ready) throws Exception {
        long deadline = SystemClock.uptimeMillis() + 30000;
        do {
            T result = ui(ready);
            if (result != null) return result;
            SystemClock.sleep(32);
        } while (SystemClock.uptimeMillis() < deadline);
        throw new AssertionError("Timed out waiting for " + what);
    }

    private static boolean laidOut(View decor) {
        // A system window can take input focus without changing the app's geometry.
        return decor.isShown() && decor.isLaidOut() && !decor.isLayoutRequested();
    }

    private static DialogFragment checkToolbar(MainActivity activity, String name) {
        for (Fragment f : activity.getSupportFragmentManager().getFragments()) {
            if (!(f instanceof DialogFragment)) continue;
            DialogFragment screen = (DialogFragment) f;
            if (screen.getDialog() == null || !screen.getDialog().isShowing()) continue;
            View decor = screen.requireDialog().getWindow().getDecorView();
            if (!laidOut(decor)) return null;
            WindowInsetsCompat insets = ViewCompat.getRootWindowInsets(decor);
            if (insets == null) return null;
            View toolbar = screen instanceof DebuggerFragment
                    ? ((ViewGroup) screen.requireView()).getChildAt(0) // debugger header
                    : screen.requireView().findViewById(R.id.my_toolbar);
            assertNotNull(name, toolbar);
            assertTrue(name, toolbar.isShown() && toolbar.getWidth() > 0 && toolbar.getHeight() > 0);
            Insets bars = insets.getInsets(WindowInsetsCompat.Type.systemBars() | WindowInsetsCompat.Type.displayCutout());
            Rect safe = new Rect(bars.left, bars.top, decor.getWidth() - bars.right, decor.getHeight() - bars.bottom);
            int[] at = new int[2];
            toolbar.getLocationInWindow(at);
            Rect bar = new Rect(at[0], at[1], at[0] + toolbar.getWidth(), at[1] + toolbar.getHeight());
            String detail = name + " toolbar " + bar + ", safe area " + safe + ", insets " + bars;
            Log.i("ScreenInsets", detail);
            assertTrue(detail, safe.contains(bar));
            return screen;
        }
        return null;
    }

    private void screenshot(UiAutomation automation, File dir, String name) throws Exception {
        Bitmap shot = automation.takeScreenshot();
        assertNotNull(name, shot);
        try (FileOutputStream out = new FileOutputStream(new File(dir, name + ".png"))) {
            assertTrue(shot.compress(Bitmap.CompressFormat.PNG, 100, out));
        } finally {
            shot.recycle();
        }
    }

    @Test public void toolbarsClearTheSystemBarsAndCutout() throws Exception {
        Intent launch = new Intent(instrumentation.getTargetContext(), MainActivity.class)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        MainActivity activity = (MainActivity) instrumentation.startActivitySync(launch);
        UiAutomation automation = instrumentation.getUiAutomation();
        try {
            instrumentation.runOnMainSync(() ->
                    activity.getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON));
            boolean capture = "true".equals(InstrumentationRegistry.getArguments().getString("screenInsets"));
            File dir = new File(activity.getExternalFilesDir(null), "insets");
            if (capture) assertTrue(dir.isDirectory() || dir.mkdirs());
            String previous = "";
            for (int rotation : new int[]{UiAutomation.ROTATION_FREEZE_0, UiAutomation.ROTATION_FREEZE_90}) {
                assertTrue(automation.setRotation(rotation));
                String before = previous;
                String orientation = await("calculator at rotation " + rotation, () -> {
                    View decor = activity.getWindow().getDecorView();
                    if (!laidOut(decor) || decor.getDisplay().getRotation() != rotation
                            || !NativeLib.isDocumentAvailable()) return null;
                    String layout = decor.getHeight() > decor.getWidth() ? "portrait" : "landscape";
                    return layout.equals(before) ? null : layout;
                });
                previous = orientation;
                if (capture) screenshot(automation, dir, "main-" + orientation);
                for (int id : SCREENS) {
                    String name = activity.getResources().getResourceEntryName(id) + "-" + orientation;
                    ui(() -> {
                        NavigationView nav = activity.findViewById(R.id.nav_view);
                        assertTrue(name, nav.getMenu().performIdentifierAction(id, 0));
                        return null;
                    });
                    DialogFragment screen = await(name, () -> checkToolbar(activity, name));
                    if (capture) screenshot(automation, dir, name);
                    instrumentation.runOnMainSync(screen::dismissNow);
                }
            }
        } finally {
            automation.setRotation(UiAutomation.ROTATION_UNFREEZE);
            instrumentation.runOnMainSync(activity::finish);
        }
    }
}
