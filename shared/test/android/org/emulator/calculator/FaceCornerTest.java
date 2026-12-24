package org.emulator.calculator;

import static org.junit.Assert.assertTrue;

import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.os.SystemClock;
import android.view.View;

import androidx.fragment.app.FragmentActivity;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.File;
import java.io.FileOutputStream;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/**
 * Everything outside a calculator's case is transparent, so the theme's background shows past a rounded corner and
 * not a black rectangle. For every bundled face (both orientations, and the Compact ones) the four corners of the
 * picture the emulator paints are read, and the view as it is drawn: a corner the case does not reach has alpha
 * below 255 and shows the theme's background; no corner is opaque black unless the face is a Compact one (a plain
 * rectangle by design). Run it in light and dark mode (cmd uimode night yes|no).
 */
@RunWith(AndroidJUnit4.class)
public class FaceCornerTest {
    private Instrumentation instrumentation;
    private FragmentActivity activity;

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    @Before public void start() throws Exception {
        instrumentation = InstrumentationRegistry.getInstrumentation();
        Intent launch = new Intent().setClassName(instrumentation.getTargetContext().getPackageName(),
                Family.is28() ? "org.emulator.twenty.eight.MainActivity" : Family.is42()
                        ? "org.emulator.forty.two.MainActivity" : Family.is71()
                        ? "org.emulator.seventy.one.MainActivity" : "org.emulator.forty.eight.MainActivity");
        launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        activity = (FragmentActivity) instrumentation.startActivitySync(launch);
        long end = SystemClock.uptimeMillis() + 30000;
        while (!NativeLib.isDocumentAvailable() && SystemClock.uptimeMillis() < end) SystemClock.sleep(100);
        SystemClock.sleep(1500);
    }

    @After public void finish() throws Exception {
        if (activity != null) ui(() -> { activity.finish(); return null; });
    }

    /** The calculator family of a face by its name (the app's assets hold every family's; the 28S is one of the 42's). */
    private static boolean mine(String kml) {
        boolean f28 = kml.startsWith("real28c"), f71 = kml.startsWith("real71");
        boolean f48 = kml.matches("real(38|39|40|48|49|50).*");
        return Family.is28() ? f28 : Family.is71() ? f71 : Family.is42() ? !(f28 || f71 || f48) : f48;
    }

    /** The faces this calculator bundles (its own assets: a family cannot open another one's). */
    private List<String> faces() throws Exception {
        List<String> out = new ArrayList<>();
        for (String name : activity.getAssets().list("calculators"))
            if (name.endsWith(".kml") && mine(name) && !name.contains("1x1") && !name.contains("4x5")) out.add(name);
        java.util.Collections.sort(out);
        return out;
    }

    /** Makes a new calculator with a bundled faceplate script, as the picker of New does. */
    private boolean openFace(String kml) throws Exception {
        final Throwable[] error = {null};
        ui(() -> {
            try {
                String folder = null;
                Class<?> type = activity.getClass();
                try {
                    Method extract = type.getDeclaredMethod("extractKMLScripts");
                    extract.setAccessible(true);
                    extract.invoke(activity);
                    Field list = type.getDeclaredField("kmlScripts");
                    list.setAccessible(true);
                    for (Object item : (List<?>) list.get(activity)) {
                        if (!kml.equals(item.getClass().getField("filename").get(item))) continue;
                        folder = (String) item.getClass().getField("folder").get(item);
                        for (Method m : type.getDeclaredMethods())
                            if (m.getName().equals("prepareSkin") && m.getParameterTypes().length == 1) {
                                m.setAccessible(true);
                                m.invoke(activity, item);
                            }
                        break;
                    }
                } catch (NoSuchMethodException | NoSuchFieldException none) { /* this family opens a bundled face by name */ }
                for (Method m : type.getDeclaredMethods()) {
                    Class<?>[] p = m.getParameterTypes();
                    boolean two = m.getName().equals("createCalculator") && p.length == 2;
                    boolean three = m.getName().equals("newFileFromKML") && p.length == 3 && p[2] == boolean.class;
                    if (!two && !three) continue;
                    m.setAccessible(true);
                    if (two) m.invoke(activity, kml, folder); else m.invoke(activity, kml, folder, false);
                    return null;
                }
                error[0] = new IllegalStateException("no new-calculator method in " + type);
            } catch (Throwable x) { error[0] = x; }
            return null;
        });
        if (error[0] != null) throw new AssertionError(error[0]);
        long deadline = SystemClock.uptimeMillis() + 12000;
        boolean opened = false;
        while (SystemClock.uptimeMillis() < deadline && !opened) {
            opened = NativeLib.isDocumentAvailable() && kml.equals(KmlChoice.fileName(NativeLib.getCurrentKml()));
            SystemClock.sleep(100);
        }
        if (!opened) {
            // a face whose ROM this build does not hold shows a dialog: dismiss it and go on
            for (int i = 0; i < 3; i++) { instrumentation.sendKeyDownUpSync(android.view.KeyEvent.KEYCODE_BACK); SystemClock.sleep(300); }
            return false;
        }
        SystemClock.sleep(1500);
        instrumentation.waitForIdleSync();
        return true;
    }

    private static Object get(Object target, String name) throws Exception {
        for (Class<?> type = target.getClass(); type != null; type = type.getSuperclass()) {
            try {
                Field field = type.getDeclaredField(name);
                field.setAccessible(true);
                return field.get(target);
            } catch (NoSuchFieldException next) { /* the superclass */ }
        }
        throw new NoSuchFieldException(name);
    }

    private int theme() {
        android.util.TypedValue background = new android.util.TypedValue();
        activity.getTheme().resolveAttribute(android.R.attr.colorBackground, background, true);
        return background.data | 0xFF000000;
    }

    private String shell(String command) throws Exception {
        java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
        try (java.io.InputStream in = new android.os.ParcelFileDescriptor.AutoCloseInputStream(
                instrumentation.getUiAutomation().executeShellCommand(command))) {
            byte[] buffer = new byte[4096];
            for (int n; (n = in.read(buffer)) != -1; ) out.write(buffer, 0, n);
        }
        return out.toString("UTF-8");
    }

    /** The screen as a picture that can be read; null when Android gives none. */
    private Bitmap screen() {
        Bitmap screen = instrumentation.getUiAutomation().takeScreenshot();
        return screen == null ? null : screen.copy(Bitmap.Config.ARGB_8888, false);   // the first one lies in the graphics memory
    }

    private static boolean near(int a, int b) {
        for (int shift = 0; shift < 24; shift += 8)
            if (Math.abs((a >> shift & 255) - (b >> shift & 255)) > 8) return false;
        return true;
    }

    /**
     * Waits until the screen shows at these points what the view drew there, and keeps that picture. An empty text
     * when it does; otherwise what is wrong. after[0]: how long it took, in ms.
     */
    private String onTheScreen(String name, View view, Bitmap drawn, List<int[]> points, long[] after) throws Exception {
        int[] at = new int[2];
        ui(() -> { view.getLocationOnScreen(at); return null; });
        long start = SystemClock.uptimeMillis();
        Bitmap screen;
        String wrong;
        do {
            screen = screen();
            wrong = screen == null ? "not checked: no picture of the screen" : "";
            if (screen != null) for (int[] point : points) {
                int x = at[0] + point[0], y = at[1] + point[1];
                if (x < 0 || y < 0 || x >= screen.getWidth() || y >= screen.getHeight()) continue;
                int shown = screen.getPixel(x, y), wanted = drawn.getPixel(point[0], point[1]);
                if (!near(shown, wanted)) wrong += String.format(Locale.ROOT, " %d,%d shows %06x, not %06x;", x, y, shown & 0xFFFFFF, wanted & 0xFFFFFF);
            }
            after[0] = SystemClock.uptimeMillis() - start;
            if (!wrong.isEmpty()) SystemClock.sleep(500);
        } while (!wrong.isEmpty() && after[0] < 20000);
        File folder = new File(activity.getExternalFilesDir(null), "shots");
        folder.mkdirs();
        if (screen != null) try (FileOutputStream out = new FileOutputStream(new File(folder, name + ".png"))) {
            screen.compress(Bitmap.CompressFormat.PNG, 90, out);
        }
        if (wrong.isEmpty()) return "";
        try (FileOutputStream out = new FileOutputStream(new File(folder, name + "-window.txt"))) {
            out.write((shell("dumpsys window") + "\n" + shell("dumpsys gfxinfo " + activity.getPackageName())
                    + "\n" + shell("dumpsys SurfaceFlinger")).getBytes("UTF-8"));
        }
        // does the phone show anything at all?
        shell("input keyevent KEYCODE_HOME");
        SystemClock.sleep(4000);
        Bitmap home = screen();
        int same = 0, count = 0;
        if (home != null) for (int y = home.getHeight() / 10; y < home.getHeight() * 9 / 10; y += 37)
            for (int x = 0; x < home.getWidth(); x += 37, count++) if (near(home.getPixel(x, y), 0)) same++;
        return "the screen after 20 s:" + wrong + (home != null && same == count ? " the phone's home screen is black as well" : " the phone's home screen is shown");
    }

    @Test public void everythingOutsideTheCaseIsTransparent() throws Exception {
        corners(false);
    }

    @Test public void theSameOnADarkPhone() throws Exception {
        corners(true);
    }

    private void corners(boolean dark) throws Exception {
        finish();
        shell("cmd uimode night " + (dark ? "yes" : "no"));
        SystemClock.sleep(1500);
        start();
        int theme = theme();
        boolean night = (activity.getResources().getConfiguration().uiMode
                & android.content.res.Configuration.UI_MODE_NIGHT_MASK) == android.content.res.Configuration.UI_MODE_NIGHT_YES;
        StringBuilder table = new StringBuilder(), bad = new StringBuilder();
        int checked = 0, transparent = 0;
        StringBuilder skipped = new StringBuilder();
        for (String kml : faces()) {
            if (!openFace(kml)) { skipped.append(' ').append(kml); continue; }
            View view = activity.findViewById(activity.getResources().getIdentifier("main_screen_view", "id", activity.getPackageName()));
            Bitmap[] seen = new Bitmap[2];
            float[][] where = new float[4][];
            // the picture the emulator paints (a copy), and the view drawn over the theme's background
            ui(() -> {
                view.invalidate();
                Bitmap drawn = Bitmap.createBitmap(view.getWidth(), view.getHeight(), Bitmap.Config.ARGB_8888);
                view.draw(new Canvas(drawn));
                seen[1] = drawn;
                Bitmap picture = null;
                try {
                    Method finished = view.getClass().getDeclaredMethod("finishedPicture");
                    finished.setAccessible(true);
                    if (!Family.is42()) picture = (Bitmap) finished.invoke(view);
                } catch (Exception none) { /* the Emu42+ paints into its one bitmap */ }
                if (picture == null) picture = (Bitmap) get(view, "bitmapMainScreen");
                seen[0] = picture.copy(Bitmap.Config.ARGB_8888, false);
                float scaleX = (Float) get(view, "viewScaleFactorX"), scaleY = (Float) get(view, "viewScaleFactorY");
                float panX = (Float) get(view, "viewPanOffsetX"), panY = (Float) get(view, "viewPanOffsetY");
                for (int i = 0; i < 4; i++) {
                    float x = (i & 1) == 0 ? 0.5f : seen[0].getWidth() - 0.5f, y = (i & 2) == 0 ? 0.5f : seen[0].getHeight() - 0.5f;
                    where[i] = new float[]{panX + scaleX * x, panY + scaleY * y};
                }
                return null;
            });
            boolean compact = kml.contains("compact");
            int middle = seen[0].getPixel(seen[0].getWidth() / 2, seen[0].getHeight() / 2) >>> 24;
            if (middle != 255) bad.append(kml).append(": the middle of the face is not opaque (alpha ").append(middle).append(")\n");
            StringBuilder row = new StringBuilder(kml);
            boolean roundedHere = false;
            for (int i = 0; i < 4; i++) {
                int px = seen[0].getPixel((i & 1) == 0 ? 0 : seen[0].getWidth() - 1, (i & 2) == 0 ? 0 : seen[0].getHeight() - 1);
                int alpha = px >>> 24;
                int x = Math.max(0, Math.min(seen[1].getWidth() - 1, Math.round(where[i][0])));
                int y = Math.max(0, Math.min(seen[1].getHeight() - 1, Math.round(where[i][1])));
                int shown = seen[1].getPixel(x, y) & 0xFFFFFF;
                row.append(String.format(Locale.ROOT, " a%d/%06x", alpha, shown));
                checked++;
                if (alpha < 255) {
                    transparent++;
                    roundedHere = true;
                    if (shown != (theme & 0xFFFFFF))
                        bad.append(kml).append(" corner ").append(i).append(": transparent but the view shows ").append(Integer.toHexString(shown)).append('\n');
                } else if (!compact && (px & 0xFFFFFF) == 0) {
                    bad.append(kml).append(" corner ").append(i).append(": opaque black\n");
                }
            }
            table.append(row).append('\n');
            // the same on the real screen
            List<int[]> points = new ArrayList<>();
            points.add(new int[]{Math.round((where[0][0] + where[3][0]) / 2), Math.round((where[0][1] + where[3][1]) / 2)});
            for (float[] corner : where) points.add(new int[]{Math.round(corner[0]), Math.round(corner[1])});
            for (int[] point : points) {
                point[0] = Math.max(0, Math.min(seen[1].getWidth() - 1, point[0]));
                point[1] = Math.max(0, Math.min(seen[1].getHeight() - 1, point[1]));
            }
            long[] after = new long[1];
            String fault = onTheScreen("corner-" + kml.replace(".kml", "") + (night ? "-dark" : "-light"), view, seen[1], points, after);
            table.append("    on the screen after ").append(after[0]).append(" ms ").append(fault).append('\n');
            if (!fault.isEmpty()) {
                bad.append(kml).append(": ").append(fault).append('\n');
                break;                       // the calculator is no longer in front
            }
        }
        File folder = new File(activity.getExternalFilesDir(null), "shots");
        folder.mkdirs();
        try (FileOutputStream out = new FileOutputStream(new File(folder, "corners-" + (night ? "dark" : "light") + ".txt"))) {
            out.write((table + "\nnot opened (no ROM here):" + skipped + "\n" + bad).getBytes("UTF-8"));
        }
        // the app's folder goes with the app: keep the pictures for a look
        shell("mkdir -p /data/local/tmp/shots");
        shell("cp -r " + folder.getPath() + " /data/local/tmp/");
        shell("cmd uimode night no");
        assertTrue("the phone is " + (dark ? "dark" : "light"), night == dark);
        assertTrue("no face opened", checked > 0);
        assertTrue("corners that are black or not the theme's background (" + (night ? "dark" : "light") + ", "
                + transparent + " of " + checked + " corners transparent):\n" + bad, bad.length() == 0);
    }
}
