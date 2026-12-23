package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.os.SystemClock;
import android.view.MenuItem;
import android.view.View;
import android.view.ViewGroup;

import androidx.fragment.app.DialogFragment;
import androidx.fragment.app.Fragment;
import androidx.fragment.app.FragmentActivity;
import androidx.preference.Preference;
import androidx.preference.PreferenceFragmentCompat;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import com.google.android.material.navigation.NavigationView;

import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.File;
import java.io.FileOutputStream;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/** The settings screen: one part for all calculators, one for the open calculator. Pictures go to the app's external files/shots. */
@RunWith(AndroidJUnit4.class)
public class SettingsPartsTest {
    private static final String[] BARS = {"settings_hide_bar_status", "settings_hide_bar_nav", "settings_hide_button_menu"};
    private Instrumentation instrumentation;
    private FragmentActivity activity;

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    @Before public void start() throws Exception {
        instrumentation = InstrumentationRegistry.getInstrumentation();
        for (String key : BARS) EmuApplication.getSettings().removeValue(key);
        Intent launch = new Intent().setClassName(instrumentation.getTargetContext().getPackageName(),
                Family.is28() ? "org.emulator.twenty.eight.MainActivity" : Family.is42()
                        ? "org.emulator.forty.two.MainActivity" : Family.is71()
                        ? "org.emulator.seventy.one.MainActivity" : "org.emulator.forty.eight.MainActivity");
        launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        activity = (FragmentActivity) instrumentation.startActivitySync(launch);
        await("a calculator is open", () -> NativeLib.isDocumentAvailable());
        SystemClock.sleep(1500);
    }

    @After public void finish() throws Exception {
        for (String key : BARS) EmuApplication.getSettings().removeValue(key);
        if (activity != null) ui(() -> { activity.finish(); return null; });
    }

    private void await(String what, Callable<Boolean> condition) throws Exception {
        long deadline = SystemClock.uptimeMillis() + 30000;
        while (!ui(condition)) {
            assertTrue(what, SystemClock.uptimeMillis() < deadline);
            SystemClock.sleep(100);
        }
    }

    private void choose(String id) throws Exception {
        ui(() -> {
            NavigationView menu = shownMenu(activity.getWindow().getDecorView());
            MenuItem item = menu.getMenu().findItem(activity.getResources().getIdentifier(id, "id", activity.getPackageName()));
            return ((NavigationView.OnNavigationItemSelectedListener) activity).onNavigationItemSelected(item);
        });
        SystemClock.sleep(700);
    }

    private static NavigationView shownMenu(View view) {
        if (view instanceof NavigationView) return (NavigationView) view;
        if (view instanceof ViewGroup)
            for (int i = 0; i < ((ViewGroup) view).getChildCount(); i++) {
                NavigationView found = shownMenu(((ViewGroup) view).getChildAt(i));
                if (found != null) return found;
            }
        return null;
    }

    private void picture(String name) throws Exception {
        instrumentation.waitForIdleSync();
        SystemClock.sleep(500);
        Bitmap screen = instrumentation.getUiAutomation().takeScreenshot();
        File folder = new File(activity.getExternalFilesDir(null), "shots");
        folder.mkdirs();
        try (FileOutputStream out = new FileOutputStream(new File(folder, (Family.is28() ? "f28-" : Family.is42() ? "f42-" : Family.is71() ? "f71-" : "f48-") + name + ".png"))) {
            screen.compress(Bitmap.CompressFormat.PNG, 90, out);
        }
    }

    /** The list of settings on the screen, or null. */
    private PreferenceFragmentCompat list() {
        for (Fragment f : activity.getSupportFragmentManager().getFragments())
            if (f instanceof DialogFragment && f.isAdded())
                for (Fragment inner : f.getChildFragmentManager().getFragments())
                    if (inner instanceof PreferenceFragmentCompat && inner.getView() != null) return (PreferenceFragmentCompat) inner;
        return null;
    }

    private String partOf(PreferenceFragmentCompat list, String key) {
        for (Preference p = list.findPreference(key); p != null; p = p.getParent())
            if (p.getKey() != null && p.getKey().startsWith("settings_part_")) return p.getTitle().toString();
        return null;
    }

    @Test public void theScreenHasTwoPartsAndTheBarsAreInTheFirst() throws Exception {
        choose("nav_settings");
        await("the settings", () -> list() != null);
        picture("settings");
        String all = activity.getString(R.string.settings_part_app_title);
        String own = activity.getString(R.string.settings_part_state_title);
        PreferenceFragmentCompat list = ui(this::list);
        for (String key : BARS) assertEquals(key, all, ui(() -> partOf(list, key)));
        for (String key : new String[]{"settings_realspeed", "settings_autosave", "settings_sound_volume"})
            assertEquals(key, own, ui(() -> partOf(list, key)));
        for (int page = 2; page <= 3; page++) {
            ui(() -> { list.getListView().scrollBy(0, list.getListView().getHeight() * 4 / 5); return null; });
            picture("settings-" + page);
        }
    }

    /** Each calculator is a process of its own: this one takes up a change made in another when it comes to the front. */
    @Test public void aChangeInAnotherCalculatorShowsWhenThisOneIsBack() throws Exception {
        View button = activity.findViewById(activity.getResources().getIdentifier("button_menu", "id", activity.getPackageName()));
        assertEquals(View.VISIBLE, button.getVisibility());
        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });
        EmuApplication.getSettings().putBoolean("settings_hide_button_menu", true);
        assertEquals("not told", View.VISIBLE, button.getVisibility());
        ui(() -> { instrumentation.callActivityOnResume(activity); return null; });
        assertEquals(View.GONE, button.getVisibility());
        assertFalse(EmuApplication.getSettings().getBoolean("settings_hide_bar_status", false));
        assertTrue(EmuApplication.getSettings().hasValue("settings_hide_button_menu"));
    }

    /** Android made the screen again with the settings open: what is changed in them then still takes effect. */
    @Test public void aRestoredSettingsScreenAppliesItsChanges() throws Exception {
        choose("nav_settings");
        await("the settings", () -> list() != null);
        FragmentActivity before = activity;
        ui(() -> { before.recreate(); return null; });
        await("the screen is made again", () -> {
            for (android.app.Activity a : androidx.test.runner.lifecycle.ActivityLifecycleMonitorRegistry.getInstance()
                    .getActivitiesInStage(androidx.test.runner.lifecycle.Stage.RESUMED))
                if (a != before && a.getClass() == before.getClass()) activity = (FragmentActivity) a;
            return activity != before && list() != null;
        });
        SystemClock.sleep(1500);
        View button = activity.findViewById(activity.getResources().getIdentifier("button_menu", "id", activity.getPackageName()));
        assertEquals(View.VISIBLE, button.getVisibility());
        ui(() -> {
            EmuApplication.getSettings().putBoolean("settings_hide_button_menu", true);
            for (Fragment f : activity.getSupportFragmentManager().getFragments())
                if (f instanceof DialogFragment && f.isAdded()) ((DialogFragment) f).requireDialog().onBackPressed();
            return null;
        });
        await("the menu button is hidden", () -> button.getVisibility() == View.GONE);
    }

    @Test public void aKeyboardDoesNotRestartTheCalculator() throws Exception {
        int handled = activity.getPackageManager().getActivityInfo(activity.getComponentName(), 0).configChanges;
        int keyboard = android.content.pm.ActivityInfo.CONFIG_KEYBOARD | android.content.pm.ActivityInfo.CONFIG_KEYBOARD_HIDDEN
                | android.content.pm.ActivityInfo.CONFIG_NAVIGATION;
        assertEquals(keyboard, handled & keyboard);
    }
}
