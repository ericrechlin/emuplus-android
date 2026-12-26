package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.os.SystemClock;
import android.view.MenuItem;
import android.view.View;
import android.view.ViewGroup;

import androidx.fragment.app.Fragment;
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
import java.lang.reflect.Field;
import java.util.List;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;
import java.util.regex.Pattern;

/** Stack and Registers of the Emu42+ calculators, with keys typed on the calculator: a complex number of the
 *  HP-42S, and a fraction of the HP 32SII while it is typed. Pictures go to the app's external files/shots. */
@RunWith(AndroidJUnit4.class)
public class RegistersTextTest {
    private Instrumentation instrumentation;
    private FragmentActivity activity;
    private boolean before;

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    @Before public void start() throws Exception {
        instrumentation = InstrumentationRegistry.getInstrumentation();
        Assume.assumeTrue("the Emu42+ calculators", Family.is42());
        before = EmuApplication.getSettings().getBoolean("settings_side_panel", false);
        EmuApplication.getSettings().putBoolean("settings_side_panel", false);
        Intent launch = new Intent().setClassName(instrumentation.getTargetContext().getPackageName(),
                "org.emulator.forty.two.MainActivity");
        launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        activity = (FragmentActivity) instrumentation.startActivitySync(launch);
        await("a calculator is open", () -> NativeLib.isDocumentAvailable());
        SystemClock.sleep(1500);
    }

    @After public void finish() throws Exception {
        if (!Family.is42()) return;
        EmuApplication.getSettings().putBoolean("settings_side_panel", before);
        if (activity != null) ui(() -> { activity.finish(); return null; });
    }

    private void await(String what, Callable<Boolean> condition) throws Exception {
        long deadline = SystemClock.uptimeMillis() + 30000;
        while (!ui(condition)) {
            assertTrue(what, SystemClock.uptimeMillis() < deadline);
            SystemClock.sleep(100);
        }
    }

    private void open(String kml) throws Exception {
        final Throwable[] error = {null};
        instrumentation.runOnMainSync(() -> {
            try {
                String folder = null;
                Class<?> type = activity.getClass();
                try {
                    java.lang.reflect.Method extract = type.getDeclaredMethod("extractKMLScripts");
                    extract.setAccessible(true);
                    extract.invoke(activity);
                    Field list = type.getDeclaredField("kmlScripts");
                    list.setAccessible(true);
                    for (Object item : (List<?>) list.get(activity)) {
                        if (!kml.equals(item.getClass().getField("filename").get(item))) continue;
                        folder = (String) item.getClass().getField("folder").get(item);
                        for (java.lang.reflect.Method m : type.getDeclaredMethods())
                            if (m.getName().equals("prepareSkin") && m.getParameterTypes().length == 1) {
                                m.setAccessible(true);
                                m.invoke(activity, item);
                            }
                        break;
                    }
                } catch (NoSuchMethodException | NoSuchFieldException none) { /* this family opens a bundled face by name */ }
                for (java.lang.reflect.Method m : type.getDeclaredMethods()) {
                    Class<?>[] p = m.getParameterTypes();
                    boolean two = m.getName().equals("createCalculator") && p.length == 2;
                    boolean three = m.getName().equals("newFileFromKML") && p.length == 3 && p[2] == boolean.class;
                    if (!two && !three) continue;
                    m.setAccessible(true);
                    if (two) m.invoke(activity, kml, folder); else m.invoke(activity, kml, folder, false);
                    return;
                }
                error[0] = new IllegalStateException("no new-calculator method in " + type);
            } catch (Throwable x) { error[0] = x; }
        });
        if (error[0] != null) throw new AssertionError(error[0]);
        await(kml + " is open", () -> NativeLib.isDocumentAvailable()
                && kml.equals(KmlChoice.fileName(NativeLib.getCurrentKml())));
        SystemClock.sleep(2000);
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
        try (FileOutputStream out = new FileOutputStream(new File(folder, name + ".png"))) {
            screen.compress(Bitmap.CompressFormat.PNG, 90, out);
        }
    }

    private void press(int... windowsKeys) {
        TypedKeys.press(activity, 150, 400, windowsKeys);
        SystemClock.sleep(1000);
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

    /** A key of the face by its place in the picture (the keyboard of a PC has no key for STO). */
    private void touch(float x, float y) throws Exception {
        Bitmap picture = ui(() -> {
            Field field = MainScreenView.class.getDeclaredField("bitmapMainScreen");
            field.setAccessible(true);
            return (Bitmap) field.get(screen(activity.getWindow().getDecorView()));
        });
        int px = Math.round(x * picture.getWidth()), py = Math.round(y * picture.getHeight());
        TypedKeys.touch(activity, px, py, 150, 600);
    }

    private void awaitRegisters(String line, String shot) throws Exception {
        choose("nav_registers");
        Pattern wanted = Pattern.compile("(?m)^" + line + "$");
        final String[] seen = {""};
        try {
            await("the stack", () -> {
                Fragment f = activity.getSupportFragmentManager().findFragmentByTag("registers");
                if (!(f instanceof RegistersFragment)) return false;
                seen[0] = ((RegistersFragment) f).shownText();
                return wanted.matcher(seen[0]).find();
            });
        } catch (AssertionError failed) {
            picture(shot + "-failed");
            throw new AssertionError("no line '" + line + "' in:\n" + seen[0], failed);
        }
        picture(shot);
    }

    @Test public void complexNumberOfThe42S() throws Exception {
        open("real42s-adaptive.kml");
        press('3', 13, '4');                  // 3 ENTER 4
        touch(0.13f, 0.829f);                 // the shift key
        touch(0.127f, 0.514f);                // STO: COMPLEX
        SystemClock.sleep(1000);
        awaitRegisters("X:  3\\.?0* i4\\.?0*", "registers-complex");
    }

    @Test public void fractionWhileTypedOnThe32SII() throws Exception {
        open("real32sii-adaptive.kml");
        press('2', 190, '3', 190, '5');
        awaitRegisters("X:  2 3/5", "registers-fraction");
    }

    private void sums(String model, int before, int after, boolean allSix) throws Exception {
        open("real" + model + "-adaptive.kml");
        String empty = ui(() -> RegistersText.lines(RegistersNative.text()));
        press('7');
        touch(0.872f, 0.436f);          // Σ+
        SystemClock.sleep(1000);
        String text = ui(() -> RegistersText.lines(RegistersNative.text()));
        android.util.Log.i("TestResult", model + " before and after 7 Σ+\n" + empty + "\n" + text);
        awaitRegisters("Sum y:  " + (allSix ? "0\\.?0*" : "not allocated"), model + "-sums");
        assertTrue(empty, empty.contains("MEM:  " + before + " bytes free"));
        assertTrue(text, text.contains("MEM:  " + after + " bytes free"));
        String[] labels = {"n", "Sum x", "Sum y", "Sum x^2", "Sum y^2", "Sum xy"};
        int[] sums = {1, 7, 0, 49, 0, 0};
        for (int i = 0; i < labels.length; i++) {
            String label = labels[i];
            String start = "(?m)^" + Pattern.quote(label) + ":  ";
            assertTrue(empty, Pattern.compile(start + "not allocated$").matcher(empty).find());
            boolean stored = allSix || sums[i] != 0;
            assertEquals(label, stored, ui(() -> RegistersNative.canWrite(false, label)).booleanValue());
            String value = stored ? sums[i] + "(?:\\.0*)?" : "not allocated";
            assertTrue(text, Pattern.compile(start + value + "$").matcher(text).find());
        }
    }

    @Test public void sumsOfThe32S() throws Exception {
        sums("32s", 390, 342, true);
    }

    @Test public void sumsOfThe32SII() throws Exception {
        sums("32sii", 384, 360, false);
    }
}
