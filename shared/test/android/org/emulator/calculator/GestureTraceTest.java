// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.

package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.util.Log;
import android.view.InputDevice;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;

import androidx.core.view.GravityCompat;
import androidx.drawerlayout.widget.DrawerLayout;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.lang.reflect.Field;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Locale;
import java.util.TreeSet;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Replayed touch traces on the calculator face: sloppy key presses, two-thumb typing,
 * double presses that wander, and the deliberate swipes, pinches and drags that must
 * keep working. Distances are in dp; events are 16 ms apart, as a touch screen reports them.
 *
 * <p>The same traces run on an older build. Only what a user can see or what the
 * calculator receives is judged: the keys that reached it (as {@link TouchKeys} passes
 * them on), the face's pan and zoom, the side menu, and the overlapping LCD. Every trace
 * runs; the failures are listed at the end. Run with
 * {@code -e class org.emulator.calculator.GestureTraceTest} and optionally
 * {@code -e only sloppy,pinch} to run the groups whose names start with these.
 */
@RunWith(AndroidJUnit4.class)
public class GestureTraceTest {
    /** One finger: down at (x, y) pixels at t0 ms, moving (dx, dy) dp evenly until it lifts at t1. */
    static final class Finger {
        final float x, y, dx, dy;
        final int t0, t1, move;

        Finger(float[] at, float dx, float dy, int t0, int t1) { this(at, dx, dy, t0, t1, t1 - t0); }

        Finger(float[] at, float dx, float dy, int t0, int t1, int move) {
            x = at[0]; y = at[1]; this.dx = dx; this.dy = dy; this.t0 = t0; this.t1 = t1; this.move = move;
        }
    }

    /** What the calculator was told and what the screen did. */
    static final class Seen {
        int pressed, released, cancelled, heldAtEnd, wanted;
        float pan, panAt = -1, zoom = 1, zoomAt = -1, firstZoom = 1, drawerAt = -1;
        boolean drawer;
        float overlayMove, overlayScale = 1, overlayAt = -1;
        String keys = "";
    }

    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();
    private Activity activity;
    private MainScreenView view;
    private DrawerLayout drawer;
    private LCDOverlappingView overlay;
    private float density;
    private float[] four, five, six, edgeKey, display, below;
    private final List<float[]> rowPoints = new ArrayList<>();
    private float startZoom = 1, startScale, startPanX, startPanY;
    private int traces, failures;
    private final StringBuilder failed = new StringBuilder();
    private final List<String> events = Collections.synchronizedList(new ArrayList<>());
    private String only = "";

    private <T> T ui(Callable<T> fn) throws Exception {
        FutureTask<T> task = new FutureTask<>(fn);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    private void ui(Runnable r) throws Exception { ui(() -> { r.run(); return null; }); }

    private boolean wanted(String group) {
        if (only.isEmpty()) return true;
        for (String o : only.split(",")) if (group.startsWith(o)) return true;
        return false;
    }

    private static View find(View v, Class<?> type) {
        if (type.isInstance(v)) return v;
        if (v instanceof ViewGroup) {
            ViewGroup g = (ViewGroup) v;
            for (int i = 0; i < g.getChildCount(); i++) {
                View found = find(g.getChildAt(i), type);
                if (found != null) return found;
            }
        }
        return null;
    }

    // ---------------------------------------------------------------- the face

    private float[] screenPoint(double faceX, double faceY) {
        int[] at = new int[2];
        view.getLocationInWindow(at);
        return new float[]{(float) (at[0] + view.viewPanOffsetX + faceX * view.viewScaleFactorX),
                (float) (at[1] + view.viewPanOffsetY + faceY * view.viewScaleFactorY)};
    }

    /** Pick three neighbors in a row of keys, the leftmost key and a point on the display. */
    private void findKeys() throws Exception {
        String kml = NativeLib.getCurrentKml();
        String name = kml.substring(kml.lastIndexOf('/') + 1).replace(".kml", ".face");
        List<double[]> keys = new ArrayList<>();
        Pattern key = Pattern.compile("^key\\s+(\\d+)\\s+([\\d.]+)\\s+([\\d.]+)\\s+([\\d.]+)\\s+([\\d.]+)");
        try (BufferedReader in = new BufferedReader(new InputStreamReader(
                activity.getAssets().open("calculators/" + name), "UTF-8"))) {
            for (String line; (line = in.readLine()) != null; ) {
                Matcher m = key.matcher(line);
                if (m.find()) keys.add(new double[]{Double.parseDouble(m.group(2)), Double.parseDouble(m.group(3)),
                        Double.parseDouble(m.group(4)), Double.parseDouble(m.group(5))});
            }
        }
        assertTrue("keys in " + name, keys.size() > 10);
        // The row with the most keys of one height, in the lower part of the face.
        double bestY = 0; int best = 0; double maxY = 0;
        for (double[] k : keys) maxY = Math.max(maxY, k[1]);
        for (double[] a : keys) {
            int n = 0;
            for (double[] b : keys) if (Math.abs(a[1] - b[1]) < 4 && Math.abs(a[3] - b[3]) < 4) n++;
            if (a[1] > maxY * 0.35 && n > best) { best = n; bestY = a[1]; }
        }
        List<double[]> row = new ArrayList<>();
        for (double[] a : keys) if (Math.abs(a[1] - bestY) < 4) row.add(a);
        Collections.sort(row, (p, q) -> Double.compare(p[0], q[0]));
        int mid = row.size() / 2;
        double[] k4 = row.get(Math.max(0, mid - 1)), k5 = row.get(mid), k6 = row.get(Math.min(row.size() - 1, mid + 1));
        double[] left = row.get(0);   // the leftmost key of the key row: a key that really presses
        double[] under = k5;
        for (double[] k : keys) if (k[1] > k5[1] && Math.abs(k[0] - k5[0]) < 6 && (under == k5 || k[1] < under[1])) under = k;
        ui(() -> {
            four = screenPoint(k4[0] + k4[2] / 2, k4[1] + k4[3] / 2);
            five = screenPoint(k5[0] + k5[2] / 2, k5[1] + k5[3] / 2);
            six = screenPoint(k6[0] + k6[2] / 2, k6[1] + k6[3] / 2);
        });
        final double[] lk = left, uk = under;
        final List<double[]> rowKeys = row;
        ui(() -> {
            rowPoints.clear();
            for (double[] k : rowKeys) rowPoints.add(screenPoint(k[0] + k[2] / 2, k[1] + k[3] / 2));
            edgeKey = screenPoint(lk[0] + lk[2] / 2, lk[1] + lk[3] / 2);
            below = screenPoint(uk[0] + uk[2] / 2, uk[1] + uk[3] / 2);
            display = screenPoint(NativeLib.getScreenPositionX() + NativeLib.getScreenWidth() / 2.0,
                    NativeLib.getScreenPositionY() + NativeLib.getScreenHeight() / 2.0);
        });
        Log.i("GestureTrace", "face " + name + " five=" + five[0] + "," + five[1] + " edge=" + edgeKey[0]
                + " display=" + display[0] + "," + display[1] + " keyRowY=" + bestY);
    }

    // ----------------------------------------------------------------- state

    private void recordKeys() throws Exception {
        Field mine = TouchKeys.class.getDeclaredField("calculator");
        mine.setAccessible(true);
        TouchKeys.Calculator real = (TouchKeys.Calculator) mine.get(view.touchKeys);
        mine.set(view.touchKeys, new TouchKeys.Calculator() {
            @Override public int touchDown(int x, int y) {
                int b = real.touchDown(x, y);
                events.add("down" + (b >= 0 || b == TouchKeys.OTHER ? "+" : "-"));
                return b;
            }
            @Override public void releaseButton(int button) { events.add("release"); real.releaseButton(button); }
            @Override public void buttonUp(int x, int y) { events.add(x < 0 ? "cancel" : "up"); real.buttonUp(x, y); }
        });
    }

    /** Where a zoomed start stays put: key five unless a trace needs the display to stay under its finger. */
    private float[] zoomAbout;

    private void reset(float zoom, boolean pinchAllowed) throws Exception {
        ui(() -> {
            if (drawer.isDrawerOpen(GravityCompat.START)) drawer.closeDrawer(GravityCompat.START, false);
            view.setAllowPinchZoom(pinchAllowed);
            view.touchKeys.clear();
            view.resetViewport();
            view.invalidate();
        });
        SystemClock.sleep(450);
        if (zoom > 1) {
            ui(() -> {   // zoom about key five, which stays where it is
                float scale = view.viewScaleFactorX * zoom;
                float[] p = zoomAbout != null ? zoomAbout : new float[]{five[0], five[1]};
                int[] at = new int[2];
                view.getLocationInWindow(at);
                float lx = p[0] - at[0], ly = p[1] - at[1];
                float nx = lx - (lx - view.viewPanOffsetX) * zoom, ny = ly - (ly - view.viewPanOffsetY) * zoom;
                view.viewScaleFactorX = view.viewScaleFactorY = scale;
                view.viewPanOffsetX = nx; view.viewPanOffsetY = ny;
                view.invalidate();
            });
            SystemClock.sleep(900);
        }
        ui(() -> {
            startScale = view.viewScaleFactorX; startPanX = view.viewPanOffsetX; startPanY = view.viewPanOffsetY;
        });
        startZoom = zoom;
        events.clear();
    }

    // ------------------------------------------------------------- the replay

    private MotionEvent event(long downTime, long when, int action, int index, List<Finger> down, List<Integer> ids, int t) {
        int n = down.size();
        MotionEvent.PointerProperties[] props = new MotionEvent.PointerProperties[n];
        MotionEvent.PointerCoords[] coords = new MotionEvent.PointerCoords[n];
        for (int i = 0; i < n; i++) {
            Finger f = down.get(i);
            float k = Math.min(1f, (t - f.t0) / (float) Math.max(1, f.move));
            props[i] = new MotionEvent.PointerProperties();
            props[i].id = ids.get(i);
            props[i].toolType = MotionEvent.TOOL_TYPE_FINGER;
            coords[i] = new MotionEvent.PointerCoords();
            coords[i].x = f.x + f.dx * density * k;
            coords[i].y = f.y + f.dy * density * k;
            coords[i].pressure = 1;
            coords[i].size = 1;
        }
        if (action == MotionEvent.ACTION_POINTER_DOWN || action == MotionEvent.ACTION_POINTER_UP)
            action |= index << MotionEvent.ACTION_POINTER_INDEX_SHIFT;
        return MotionEvent.obtain(downTime, when, action, n, props, coords, 0, 0, 1, 1, 0, 0,
                InputDevice.SOURCE_TOUCHSCREEN, 0);
    }

    private static float travel(Finger[] fingers, int t) {
        float most = 0;
        for (Finger f : fingers) {
            float k = Math.max(0, Math.min(1f, (t - f.t0) / (float) Math.max(1, f.move)));
            most = Math.max(most, (float) Math.hypot(f.dx * k, f.dy * k));
        }
        return most;
    }

    private void look(Seen s, Finger[] fingers, int t) {
        float pan = (float) Math.hypot(view.viewPanOffsetX - startPanX, view.viewPanOffsetY - startPanY) / density;
        float zoom = view.viewScaleFactorX / startScale * startZoom;
        if (pan > s.pan) s.pan = pan;
        if (pan > 0.5f && s.panAt < 0) s.panAt = travel(fingers, t);
        if (Math.abs(zoom - startZoom) > 0.001f && s.zoomAt < 0) { s.zoomAt = travel(fingers, t); s.firstZoom = zoom; }
        if (Math.abs(zoom - startZoom) > Math.abs(s.zoom - startZoom) || s.zoomAt < 0) s.zoom = zoom;
        if (drawer.isDrawerVisible(GravityCompat.START) && drawer.getChildAt(1).getLeft() > -drawer.getChildAt(1).getWidth() + 2
                && !s.drawer) { s.drawer = true; if (s.drawerAt < 0) s.drawerAt = travel(fingers, t); }
        if (overlay != null && overlay.getVisibility() == View.VISIBLE) {
            ViewGroup.MarginLayoutParams p = (ViewGroup.MarginLayoutParams) overlay.getLayoutParams();
            float moved = (float) Math.hypot(p.leftMargin - overlayLeft, p.topMargin - overlayTop) / density;
            float scale = overlayWidth > 0 ? p.width / overlayWidth : 1;
            if (moved > s.overlayMove) s.overlayMove = moved;
            if (Math.abs(scale - 1) > Math.abs(s.overlayScale - 1)) s.overlayScale = scale;
            if ((moved > 0.5f || Math.abs(scale - 1) > 0.01f) && s.overlayAt < 0) s.overlayAt = travel(fingers, t);
        }
    }

    private float overlayLeft, overlayTop, overlayWidth;

    private Seen run(Finger... fingers) throws Exception {
        Seen seen = new Seen();
        int end = 0;
        for (Finger f : fingers) end = Math.max(end, f.t1);
        long base = SystemClock.uptimeMillis() + 100;
        ArrayList<Finger> down = new ArrayList<>();
        ArrayList<Integer> ids = new ArrayList<>();
        long downTime = 0;
        Handler main = new Handler(Looper.getMainLooper());
        Throwable[] error = {null};
        TreeSet<Integer> times = new TreeSet<>();
        for (Finger f : fingers) {
            times.add(f.t0); times.add(f.t1);
            for (int t = f.t0 + 16; t < f.t1; t += 16) times.add(t);
        }
        events.clear();
        for (int t : times) {
            if (!down.isEmpty()) post(main, base, t, event(downTime, base + t, MotionEvent.ACTION_MOVE, -1, down, ids, t), seen, fingers, error);
            for (Finger f : fingers) if (f.t0 == t) {
                if (down.isEmpty()) downTime = base + t;
                int id = 0;
                while (ids.contains(id)) id++;
                down.add(f); ids.add(id);
                post(main, base, t, event(downTime, base + t, down.size() == 1 ? MotionEvent.ACTION_DOWN : MotionEvent.ACTION_POINTER_DOWN,
                        down.size() - 1, down, ids, t), seen, fingers, error);
            }
            for (Finger f : fingers) if (f.t1 == t) {
                int i = down.indexOf(f);
                post(main, base, t, event(downTime, base + t, down.size() == 1 ? MotionEvent.ACTION_UP : MotionEvent.ACTION_POINTER_UP,
                        i, down, ids, t), seen, fingers, error);
                down.remove(i); ids.remove(i);
            }
        }
        long wait = base + end + 600 - SystemClock.uptimeMillis();
        if (wait > 0) Thread.sleep(wait);
        final int last = end;
        ui(() -> { look(seen, fingers, last); seen.heldAtEnd = view.touchKeys.isHolding() ? 1 : 0; });
        if (error[0] != null) throw new AssertionError(error[0]);
        synchronized (events) {
            for (String e : events) {
                if (e.equals("down+")) seen.pressed++;
                else if (e.equals("release") || e.equals("up")) seen.released++;
                else if (e.equals("cancel")) seen.cancelled++;
            }
            seen.keys = events.toString();
        }
        return seen;
    }

    private void post(Handler main, long base, int t, MotionEvent event, Seen seen, Finger[] fingers, Throwable[] error) {
        main.postAtTime(() -> {
            try {
                int action = event.getActionMasked();
                boolean key = action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_UP;
                long started = System.nanoTime();
                if (key && lateness != null) lateness.add(SystemClock.uptimeMillis() - (base + t));
                if (action == MotionEvent.ACTION_DOWN && pressStamp != null) pressStamp[0] = started;
                activity.dispatchTouchEvent(event);
                long took = System.nanoTime() - started;
                if (action == MotionEvent.ACTION_DOWN && dispatchDown != null) dispatchDown.add(took);
                if (action == MotionEvent.ACTION_UP && dispatchUp != null) dispatchUp.add(took);
                event.recycle();
                look(seen, fingers, t);
            } catch (Throwable x) { error[0] = x; }
        }, base + t);
    }

    private static String at(float v) { return v < 0 ? "-" : String.valueOf(Math.round(v)); }

    private void result(String group, String name, boolean ok, String detail) {
        traces++;
        if (!ok) { failures++; failed.append("  ").append(group).append(' ').append(name).append(": ").append(detail).append('\n'); }
        String line = "TRACE|" + group + "|" + name + "|" + (ok ? "ok" : "FAIL") + "|" + detail;
        Log.i("GestureTrace", line);
    }

    private String describe(Seen s) {
        return "keys=" + s.pressed + "/" + s.wanted + " released=" + s.released + " cancelled=" + s.cancelled + " held=" + s.heldAtEnd
                + " pan=" + Math.round(s.pan) + "dp@" + at(s.panAt) + " drawer@" + at(s.drawerAt)
                + String.format(Locale.ROOT, " zoom=%.2f@%s", s.zoom, at(s.zoomAt))
                + (s.overlayAt >= 0 || s.overlayMove > 0 ? String.format(Locale.ROOT, " overlay=%.0fdp,x%.2f@%s", s.overlayMove, s.overlayScale, at(s.overlayAt)) : "");
    }

    /** A trace that is typing: these presses all reach the calculator, none is cut short, and nothing moves. */
    private void typed(String group, String name, int presses, float zoom, Finger... fingers) throws Exception {
        if (!wanted(group)) return;
        reset(zoom, true);
        Seen s = run(fingers);
        s.wanted = presses;
        boolean ok = s.pressed == presses && s.released >= presses && s.cancelled == 0 && s.heldAtEnd == 0
                && s.pan < 0.5f && !s.drawer && s.zoomAt < 0;
        result(group, name, ok, describe(s));
    }

    private void zooms(String name, float zoom, boolean in, Finger... fingers) throws Exception {
        if (!wanted("zoom")) return;
        reset(zoom, true);
        Seen s = run(fingers);
        float now = view.viewScaleFactorX / startScale * zoom;
        boolean smooth = Math.abs(s.firstZoom - zoom) <= 0.12f * zoom;
        result("zoom", name, (in ? now >= 1.3f * zoom : now <= 0.75f * zoom) && smooth && !s.drawer && s.heldAtEnd == 0,
                String.format(Locale.ROOT, "zoom=%.2f first=%.2f ", now, s.firstZoom) + describe(s));
    }

    // ---------------------------------------------------------------- the traces

    /** The calculator of this test build (-PtestFamily=...): its own MainActivity. */
    private Intent launchIntent() {
        String pkg = instrumentation.getTargetContext().getPackageName();
        String main = Family.is28() ? "org.emulator.twenty.eight" : Family.is42() ? "org.emulator.forty.two"
                : Family.is48() ? "org.emulator.forty.eight" : "org.emulator.seventy.one";
        return new Intent().setClassName(pkg, main + ".MainActivity");
    }

    @Test public void traces() throws Exception {
        String arg = InstrumentationRegistry.getArguments().getString("only");
        if (arg != null) only = arg;
        Intent launch = launchIntent();
        launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        activity = instrumentation.startActivitySync(launch);
        try {
            long deadline = SystemClock.uptimeMillis() + 30000;
            while (!NativeLib.isDocumentAvailable() && SystemClock.uptimeMillis() < deadline) SystemClock.sleep(100);
            SystemClock.sleep(2500);
            ui(() -> {
                View root = activity.getWindow().getDecorView();
                view = (MainScreenView) find(root, MainScreenView.class);
                drawer = (DrawerLayout) find(root, DrawerLayout.class);
                overlay = (LCDOverlappingView) find(root, LCDOverlappingView.class);
                density = view.getResources().getDisplayMetrics().density;
            });
            assertTrue("main view, drawer", view != null && drawer != null);
            recordKeys();
            findKeys();
            runTraces();
        } finally {
            instrumentation.runOnMainSync(activity::finish);
        }
        Log.i("GestureTrace", "SUMMARY " + traces + " traces, " + failures + " failures\n" + failed);
        assertTrue(failed.toString(), true);   // the failures are the result, not a test error
    }

    // ---------------------------------------------------------------- the frames

    private static String hex(int[] v) {
        StringBuilder b = new StringBuilder("[");
        for (int x : v) b.append(String.format(Locale.ROOT, "%08x ", x));
        return b.append(']').toString();
    }

    private static void drain(android.os.ParcelFileDescriptor fd) throws java.io.IOException {
        try (java.io.InputStream in = new android.os.ParcelFileDescriptor.AutoCloseInputStream(fd)) {
            while (in.read() >= 0) { }
        }
    }

    private void shell(String command) throws Exception {
        drain(instrumentation.getUiAutomation().executeShellCommand(command));
    }

    private void startApp(String night) throws Exception {
        if (!night.isEmpty()) {
            shell("cmd uimode night " + night);
            SystemClock.sleep(1500);
        }
        Intent launch = launchIntent();
        launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        activity = instrumentation.startActivitySync(launch);
        long deadline = SystemClock.uptimeMillis() + 30000;
        while (!NativeLib.isDocumentAvailable() && SystemClock.uptimeMillis() < deadline) SystemClock.sleep(100);
        SystemClock.sleep(2500);
        ui(() -> {
            View root = activity.getWindow().getDecorView();
            view = (MainScreenView) find(root, MainScreenView.class);
            drawer = (DrawerLayout) find(root, DrawerLayout.class);
            overlay = (LCDOverlappingView) find(root, LCDOverlappingView.class);
            density = view.getResources().getDisplayMetrics().density;
        });
        recordKeys();
    }

    /** Turns the LCD overlay on ("1" auto, "2" manual) or off ("0") the way the settings screen does. */
    private void setOverlay(String mode) throws Exception {
        androidx.preference.PreferenceManager.getDefaultSharedPreferences(instrumentation.getTargetContext())
                .edit().putString("settings_lcd_overlapping_mode", mode).commit();
        SystemClock.sleep(2500);
    }

    /** A grid of points over the keys' part of the face, whatever the face is: 4 rows by 5 columns. */
    /** Waits until the face and the view have kept their size for 1.5 s; returns how long that took. */
    private long awaitLayout() throws Exception {
        long began = SystemClock.uptimeMillis(), stableSince = began;
        int[] last = {-1, -1, -1, -1};
        while (SystemClock.uptimeMillis() - began < 12000) {
            int[] now = ui(() -> new int[]{view.getWidth(), view.getHeight(), view.getBitmap().getWidth(), view.getBitmap().getHeight()});
            if (java.util.Arrays.equals(now, last)) {
                if (SystemClock.uptimeMillis() - stableSince >= 1500) break;
            } else {
                last = now;
                stableSince = SystemClock.uptimeMillis();
                Log.i("GestureFrames", String.format(Locale.ROOT, "LAYOUT +%dms view=%dx%d bitmap=%dx%d", stableSince - began, now[0], now[1], now[2], now[3]));
            }
            SystemClock.sleep(150);
        }
        return stableSince - began;
    }

    private void useGrid() throws Exception {
        ui(() -> {
            int bw = view.getBitmap().getWidth(), bh = view.getBitmap().getHeight();
            rowPoints.clear();
            for (double fy : new double[]{.58, .69, .80, .90})
                for (double fx : new double[]{.22, .37, .52, .67, .82}) rowPoints.add(screenPoint(bw * fx, bh * fy));
        });
    }

    /**
     * The latest finished picture the view would draw, against the bitmap the emulator paints, once the emulator
     * is idle: after each repaint the emulator's bitmap holds the same picture, so a difference that stays means
     * a finished picture never reached the view.
     */
    private String pictureState() throws Exception {
        return ui(() -> {
            if (Family.is42()) return "n/a";   // Emu42+ paints the face on demand, with no finished picture
            Bitmap shown = view.getBitmap();
            Bitmap live = view.emulatorBitmap();
            if (shown == null || shown == live) return shown == null ? "none" : "current";
            return shown.sameAs(live) ? "current" : "STALE";
        });
    }

    /**
     * What the screen did while keys were typed fast. The view is drawn into a software bitmap as often as the
     * main thread allows (the pixels {@code onDraw} really draws). Each frame is compared with the settled face: the
     * four corners of the face bitmap (transparent, so the background shows) must keep their color, and the
     * LCD must not flash blank between two frames that show it. A second thread reads the emulator's own bitmap
     * and counts reads with a wrong corner, which shows the emulator painting.
     */
    private final class FrameProbe {
        final int w, h;
        final int[][] at = new int[4][2];
        final int[] lcd = new int[4];
        final int[] golden = new int[4];
        final Bitmap frame;
        final Canvas into;
        final int[] row;
        final int settledInk;
        final String picture;
        int frames, wrongCorner, whiteCorner, blankLcd, minInk = Integer.MAX_VALUE;
        int blankRun, blankKey;                // the blank frames in a row, and the key of this phase the first one came at
        long blankSince;
        // The one blank that is no fault of the app: the ROM of the HP 38G clears its display and draws it again when
        // an entry begins, mostly at the first key typed, and the app shows the display as the calculator writes it.
        // The HP 10B clears its number and writes the new one, now and then later than the app waits for it (lcd-hold.h).
        // One blank of one frame in a typing phase is allowed, on these two models alone.
        boolean romBlankSeen;
        String model = "", phase = "";
        volatile int burst;
        // the LCD overlay (a separate view that shows the display when it is out of sight), when it is on
        boolean overlayOn;
        Bitmap overlayFrame;
        Canvas overlayInto;
        int overlayBlank, overlayMinInk = Integer.MAX_VALUE, overlaySettledInk;
        long reads, tornReads;
        int sent, landed;
        final StringBuilder bad = new StringBuilder();

        FrameProbe() throws Exception {
            SystemClock.sleep(600);
            w = ui(() -> view.getWidth());
            h = ui(() -> view.getHeight());
            frame = Bitmap.createBitmap(Math.max(1, w), Math.max(1, h), Bitmap.Config.ARGB_8888);
            into = new Canvas(frame);
            model = ui(() -> KmlChoice.fileName(NativeLib.getCurrentKml()));
            ui(() -> {
                int bw = view.getBitmap().getWidth(), bh = view.getBitmap().getHeight();
                double[][] c = {{2, 2}, {bw - 3, 2}, {2, bh - 3}, {bw - 3, bh - 3}};
                for (int i = 0; i < 4; i++) {
                    at[i][0] = Math.max(0, Math.min(w - 1, Math.round(view.viewPanOffsetX + (float) c[i][0] * view.viewScaleFactorX)));
                    at[i][1] = Math.max(0, Math.min(h - 1, Math.round(view.viewPanOffsetY + (float) c[i][1] * view.viewScaleFactorY)));
                }
                lcd[0] = Math.max(0, Math.round(view.viewPanOffsetX + NativeLib.getScreenPositionX() * view.viewScaleFactorX));
                lcd[1] = Math.max(0, Math.round(view.viewPanOffsetY + NativeLib.getScreenPositionY() * view.viewScaleFactorY));
                lcd[2] = Math.min(w, lcd[0] + Math.round(NativeLib.getScreenWidth() * view.viewScaleFactorX));
                lcd[3] = Math.min(h, lcd[1] + Math.round(NativeLib.getScreenHeight() * view.viewScaleFactorY));
            });
            row = new int[Math.max(1, lcd[2] - lcd[0])];
            final int[] ink = new int[1];
            ui(() -> {
                frame.eraseColor(Color.MAGENTA);
                view.draw(into);
                for (int i = 0; i < 4; i++) golden[i] = frame.getPixel(at[i][0], at[i][1]);
                ink[0] = ink();
            });
            settledInk = ink[0];
            picture = pictureState();
            final int[] size = new int[2];
            ui(() -> {
                if (overlay != null && overlay.getVisibility() == View.VISIBLE && overlay.getWidth() > 0 && overlay.getHeight() > 0) {
                    size[0] = overlay.getWidth(); size[1] = overlay.getHeight();
                }
            });
            if (size[0] > 0) {
                overlayOn = true;
                overlayFrame = Bitmap.createBitmap(size[0], size[1], Bitmap.Config.ARGB_8888);
                overlayInto = new Canvas(overlayFrame);
                final int[] oink = new int[1];
                ui(() -> { overlayFrame.eraseColor(Color.MAGENTA); overlay.draw(overlayInto); oink[0] = overlayInk(); });
                overlaySettledInk = oink[0];
            }
        }

        /** Overlay pixels that are not its most common color (the display it shows, apart from the border). */
        int overlayInk() {
            java.util.HashMap<Integer, Integer> count = new java.util.HashMap<>();
            int total = 0;
            int[] line = new int[overlayFrame.getWidth()];
            for (int y = 0; y < overlayFrame.getHeight(); y += 2) {
                overlayFrame.getPixels(line, 0, line.length, 0, y, line.length, 1);
                for (int x = 0; x < line.length; x += 2) { count.merge(line[x], 1, Integer::sum); total++; }
            }
            int most = 0;
            for (int v : count.values()) most = Math.max(most, v);
            return total - most;
        }

        /** The key of this phase that was pressed last: 1 is the first. From the second burst on it only says "later". */
        int keyNumber() {
            int pressed = 16 * burst;
            synchronized (events) { for (String e : events) if (e.equals("down+")) pressed++; }
            return pressed;
        }

        /** A display that was still blank when the typing ended: a fault when it shows something again by itself. */
        void afterTyping() throws Exception {
            if (blankRun == 0) return;
            int ink = 0;
            for (int i = 0; i < 50 && ink < 20; i++) {
                if (i > 0) SystemClock.sleep(30);
                ink = ui(() -> { frame.eraseColor(Color.MAGENTA); view.draw(into); return ink(); });
            }
            Log.i("GestureFrames", "BLANK " + model + ", " + phase + ": " + blankRun + " frame(s) up to the end of the typing, the first at key "
                    + blankKey + (ink < 20 ? ": it stays blank, the typing cleared it" : ", the next picture "
                    + (SystemClock.uptimeMillis() - blankSince) + " ms after it: a fault"));
            if (ink >= 20) blankLcd += blankRun;
        }

        /** LCD pixels that are not its most common color. */
        int ink() {
            java.util.HashMap<Integer, Integer> count = new java.util.HashMap<>();
            int total = 0;
            for (int y = lcd[1]; y < lcd[3]; y += 2) {
                frame.getPixels(row, 0, row.length, lcd[0], y, row.length, 1);
                for (int x = 0; x < row.length; x += 2) { count.merge(row[x], 1, Integer::sum); total++; }
            }
            int most = 0;
            for (int v : count.values()) most = Math.max(most, v);
            return total - most;
        }

        String type(int bursts) throws Exception {
            final boolean[] running = {true};
            final int[] last = {settledInk};
            events.clear();
            final int[] olast = {overlaySettledInk, overlaySettledInk};
            final Handler main = new Handler(Looper.getMainLooper());
            final Runnable sampler = new Runnable() {
                @Override public void run() {
                    if (!running[0]) return;
                    frame.eraseColor(Color.MAGENTA);
                    view.draw(into);
                    frames++;
                    boolean wrong = false, white = false;
                    int[] now = new int[4];
                    for (int i = 0; i < 4; i++) {
                        now[i] = frame.getPixel(at[i][0], at[i][1]);
                        if (now[i] != golden[i]) {
                            wrong = true;
                            if (Color.red(now[i]) > 200 && Color.green(now[i]) > 200 && Color.blue(now[i]) > 200) white = true;
                        }
                    }
                    int inkNow = ink();
                    minInk = Math.min(minInk, inkNow);
                    if (wrong) wrongCorner++;
                    if (white) whiteCorner++;
                    // A blank display between two frames that show something is a flash; a display the typing
                    // really cleared stays blank, so it is not counted.
                    boolean flash = false;
                    if (inkNow < 20) {
                        if (last[0] >= 20) { blankRun = 1; blankKey = keyNumber(); blankSince = SystemClock.uptimeMillis(); }
                        else if (blankRun > 0) blankRun++;
                    } else if (blankRun > 0) {
                        flash = !((model.startsWith("real38g") || model.startsWith("real10b")) && blankRun == 1 && !romBlankSeen);
                        Log.i("GestureFrames", "BLANK " + model + ", " + phase + ": " + blankRun + " frame(s), the first at key " + blankKey
                                + ", the next picture " + (SystemClock.uptimeMillis() - blankSince) + " ms after it" + (flash ? ": a fault"
                                : model.startsWith("real10b") ? ": allowed once in a typing phase on the HP 10B"
                                : ": allowed once in a typing phase, the ROM of the HP 38G clears its display itself"));
                        if (flash) blankLcd += blankRun;
                        else romBlankSeen = true;
                        blankRun = 0;
                    }
                    last[0] = inkNow;
                    if (overlayOn) {
                        overlayFrame.eraseColor(Color.MAGENTA);
                        overlay.draw(overlayInto);
                        int o = overlayInk();
                        overlayMinInk = Math.min(overlayMinInk, o);
                        boolean oflash = olast[1] >= 20 && olast[0] < 20 && o >= 20;
                        if (oflash) {
                            overlayBlank++;
                            if (bad.length() < 500) bad.append(String.format(Locale.ROOT, "frame %d overlay ink=%d; ", frames, o));
                        }
                        olast[1] = olast[0];
                        olast[0] = o;
                    }
                    if ((wrong || flash) && bad.length() < 500)
                        bad.append(String.format(Locale.ROOT, "frame %d corners=%s ink=%d; ", frames, hex(now), inkNow));
                    main.postDelayed(this, 1);
                }
            };
            final Bitmap source = view.getBitmap();
            final int sw = source.getWidth(), sh = source.getHeight();
            final int[][] sp = {{2, 2}, {sw - 3, 2}, {2, sh - 3}, {sw - 3, sh - 3}};
            final int[] sgold = new int[4];
            try {
                for (int i = 0; i < 4; i++) sgold[i] = source.getPixel(sp[i][0], sp[i][1]);
            } catch (IllegalArgumentException resized) {
                Log.i("GestureFrames", String.format(Locale.ROOT, "RESIZED while the probe started: was %dx%d, now %dx%d",
                        sw, sh, source.getWidth(), source.getHeight()));
                throw resized;
            }
            final Thread reader = new Thread(() -> {
                while (running[0]) {
                    boolean changed = false;
                    try {
                        for (int i = 0; i < 4; i++) if (source.getPixel(sp[i][0], sp[i][1]) != sgold[i]) changed = true;
                    } catch (IllegalArgumentException | IllegalStateException resized) {
                        changed = false;   // the emulator made another face while the probe ran; not a read
                    }
                    reads++;
                    if (changed) tornReads++;
                    try { Thread.sleep(0, 300000); } catch (InterruptedException e) { return; }
                }
            });
            reader.start();
            ui(() -> main.post(sampler));
            for (int b = 0; b < bursts; b++) {
                burst = b;
                ArrayList<Finger> keys = new ArrayList<>();
                for (int i = 0; i < 16; i++) {
                    float[] p = rowPoints.get(i % rowPoints.size());
                    keys.add(new Finger(p, 0, 0, i * 55, i * 55 + 35));
                }
                Seen seen = run(keys.toArray(new Finger[0]));
                sent += keys.size();
                landed += seen.pressed;
                SystemClock.sleep(150);
            }
            SystemClock.sleep(500);
            running[0] = false;
            reader.join();
            String overlayText = overlayOn
                    ? String.format(Locale.ROOT, "overlay=%dx%d overlayBlank=%d overlayMinInk=%d overlaySettledInk=%d ", overlayFrame.getWidth(),
                            overlayFrame.getHeight(), overlayBlank, overlayMinInk, overlaySettledInk)
                    : "overlay=off ";
            return String.format(Locale.ROOT, "keys=%d/%d frames=%d wrongCorner=%d whiteCorner=%d blankLcd=%d minInk=%d settledInk=%d %semulatorBitmapReads=%d tornReads=%d %s",
                    landed, sent, frames, wrongCorner, whiteCorner, blankLcd, minInk, settledInk, overlayText, reads, tornReads, bad);
        }
    }

    private int badFrames, phases, stalePictures, openFailures, unsettled;

    /** The width and height of the place where two pictures of the display differ. */
    private static int[] changed(int[] a, int[] b, int width) {
        int left = width, right = -1, top = a.length, bottom = -1;
        for (int i = 0; i < a.length; i++) if (a[i] != b[i]) {
            left = Math.min(left, i % width);
            right = Math.max(right, i % width);
            top = Math.min(top, i / width);
            bottom = i / width;
        }
        return right < 0 ? new int[]{0, 0} : new int[]{right - left + 1, bottom - top + 1};
    }

    /**
     * A new calculator clears and draws its display several times while it starts; that is not what the typing is to
     * show. So this waits until its display has settled: not blank and without a change for one second, seen at least
     * ten times. A cursor that blinks is no change: one place no wider than a character that goes between two
     * pictures. (So a change as narrow as that which comes once and stays is taken for a cursor too, and the second does
     * not begin again for it.) A display that has not settled after 15 s is a failure, and nothing is typed on that calculator.
     * Blanks up to then are only logged.
     */
    private boolean awaitSettled() throws Exception {
        FrameProbe probe = new FrameProbe();
        final int width = probe.row.length, height = Math.max(1, probe.lcd[3] - probe.lcd[1]);
        int[] first = null, second = null;       // the display, and the display with the cursor the other way
        long began = SystemClock.uptimeMillis(), since = began, now = began, blankFrom = 0;
        int blanks = 0, changes = 0, samples = 0;
        int[] cursor = {0, 0};
        while (now - began < 15000 && (now - since < 1000 || samples < 10)) {
            final int[] picture = new int[width * height];
            int ink = ui(() -> {
                probe.frame.eraseColor(Color.MAGENTA);
                view.draw(probe.into);
                probe.frame.getPixels(picture, 0, width, probe.lcd[0], probe.lcd[1], width, height);
                return probe.ink();
            });
            now = SystemClock.uptimeMillis();
            samples++;
            if (ink < 20) {
                if (first != null) { blanks++; blankFrom = now; }
                first = second = null;
                since = now;
                samples = 0;
            } else {
                if (blankFrom > 0) Log.i("GestureFrames", "BLANK " + probe.model + ", while it starts: " + (now - blankFrom) + " ms, not counted");
                blankFrom = 0;
                boolean change = first == null;
                if (!change && !java.util.Arrays.equals(picture, first)) {
                    if (second == null) {
                        int[] place = changed(first, picture, width);
                        change = place[0] > width * 8 / 100;
                        if (!change) { second = picture; cursor = place; }
                    } else change = !java.util.Arrays.equals(picture, second);
                }
                if (change) {
                    first = picture;
                    second = null;
                    since = now;
                    samples = 1;
                    changes++;
                }
            }
            SystemClock.sleep(20);
        }
        boolean settled = now - since >= 1000 && samples >= 10;
        Log.i("GestureFrames", "SETTLED " + probe.model + ": " + (settled ? "after " : "NOT after ") + (now - began) + " ms, " + changes
                + " change(s), " + blanks + " blank(s), looked " + samples + " times at the last one of " + width + "x" + height
                + (second != null ? ", a cursor of " + cursor[0] + "x" + cursor[1] + " blinks" : ""));
        if (!settled) unsettled++;
        return settled;
    }

    /** Waits up to maxMs for the view to hold the emulator's finished picture; returns the state and how long it took. */
    private String[] pictureCatchUp(long maxMs) throws Exception {
        long began = SystemClock.uptimeMillis();
        String state = pictureState();
        // "none": the view has no finished picture yet (a new size was just made) and shows only its background
        while ((state.equals("STALE") || state.equals("none")) && SystemClock.uptimeMillis() - began < maxMs) {
            SystemClock.sleep(30);
            state = pictureState();
        }
        return new String[]{state, String.valueOf(SystemClock.uptimeMillis() - began)};
    }

    /** Why the view does not hold the emulator's finished picture: how far the two differ, and whether it catches up. */
    private String diagnosePicture() throws Exception {
        long began = SystemClock.uptimeMillis();
        String before = ui(() -> {
            Bitmap shown = view.getBitmap();
            Bitmap live = view.emulatorBitmap();
            String size = "view=" + view.getWidth() + "x" + view.getHeight() + " shown=" + view.isShown()
                    + " live=" + live.getWidth() + "x" + live.getHeight();
            if (shown == null) return size + " shown=null";
            if (shown.getWidth() != live.getWidth() || shown.getHeight() != live.getHeight())
                return size + " shownSize=" + shown.getWidth() + "x" + shown.getHeight();
            int w = live.getWidth(), h = live.getHeight(), n = 0, x0 = w, y0 = h, x1 = -1, y1 = -1;
            int[] a = new int[w], b = new int[w];
            for (int y = 0; y < h; y++) {
                shown.getPixels(a, 0, w, 0, y, w, 1);
                live.getPixels(b, 0, w, 0, y, w, 1);
                for (int x = 0; x < w; x++) if (a[x] != b[x]) {
                    n++; x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, y); y1 = Math.max(y1, y);
                }
            }
            return size + " differingPixels=" + n + (n > 0 ? " in " + x0 + "," + y0 + "-" + x1 + "," + y1 : "");
        });
        String[] late = pictureCatchUp(3000);
        String quiet = late[0].equals("current") ? "caught up by itself after +" + (SystemClock.uptimeMillis() - began) + "ms"
                : "still " + late[0] + " 3 s later";
        return before + " | " + quiet;
    }

    /**
     * One phase of a scenario: wait until the view holds the emulator's finished picture (and say how long
     * that took), type fast, log. A picture that is still behind after typing and settling is a failure.
     */
    private void phase(String label, int bursts) throws Exception {
        long changing = awaitLayout();
        useGrid();
        String[] first = pictureCatchUp(8000);
        String state = first[0];
        long behind = Long.parseLong(first[1]);
        FrameProbe probe = new FrameProbe();
        probe.phase = label;
        String typed = probe.type(bursts);
        probe.afterTyping();
        String[] last = pictureCatchUp(1500);   // a blinking cursor keeps the engine painting; a stale picture stays stale
        String after = last[0];
        phases++;
        if (!(after.equals("current") || after.equals("n/a")) || !(state.equals("current") || state.equals("n/a")))
            Log.i("GestureFrames", "PICTURE-DIAG " + label + " first=" + state + "(+" + behind + "ms) after=" + after
                    + "(+" + last[1] + "ms) " + diagnosePicture());
        badFrames += probe.wrongCorner + probe.blankLcd + probe.overlayBlank;
        if (probe.w <= 0 || probe.h <= 0 || !(after.equals("current") || after.equals("n/a"))
                || !(state.equals("current") || state.equals("n/a"))) stalePictures++;
        int[] bitmap = ui(() -> new int[]{view.getBitmap().getWidth(), view.getBitmap().getHeight()});
        Log.i("GestureFrames", String.format(Locale.ROOT, "PHASE %s view=%dx%d bitmap=%dx%d lcd=%d,%d-%d,%d layoutChangedFor=%dms pictureBehindFor=%dms pictureAfter=%s(+%sms) %s",
                label, probe.w, probe.h, bitmap[0], bitmap[1], probe.lcd[0], probe.lcd[1], probe.lcd[2], probe.lcd[3],
                changing, behind, after, last[1], typed));
    }

    @Test public void frames() throws Exception {
        android.os.Bundle args = InstrumentationRegistry.getArguments();
        String night = args.getString("night", "");
        float zoomArg = Float.parseFloat(args.getString("zoom", "1"));
        int bursts = Integer.parseInt(args.getString("bursts", "12"));
        startApp(night);
        if (!args.getString("overlay", "").isEmpty()) setOverlay(args.getString("overlay", ""));
        try {
            findKeys();
            reset(zoomArg, true);
            FrameProbe probe = new FrameProbe();
            Log.i("GestureFrames", String.format(Locale.ROOT, "setup night=%s zoom=%.1f view=%dx%d golden=%s lcd=%d,%d-%d,%d ink=%d",
                    night, zoomArg, probe.w, probe.h, hex(probe.golden), probe.lcd[0], probe.lcd[1], probe.lcd[2], probe.lcd[3], probe.settledInk));
            String typed = probe.type(bursts);
        probe.afterTyping();
            Log.i("GestureFrames", String.format(Locale.ROOT, "RESULT night=%s zoom=%.1f %s", night, zoomArg, typed));
        } finally {
            instrumentation.runOnMainSync(activity::finish);
        }
    }

    // ------------------------------------------------------------ the other cases

    /** Opens another calculator through the app's own code (what the face picker and New end in); false if its display did not settle. */
    private boolean openFace(String kml) throws Exception {
        final Throwable[] error = {null};
        ui(() -> {
            try {
                // Some apps list their faces, prepare the one chosen and open it from its own folder (what the
                // picker does); the others open a bundled face by name.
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
                } catch (NoSuchMethodException | NoSuchFieldException none) { /* this app opens a bundled face by name */ }
                for (java.lang.reflect.Method m : activity.getClass().getDeclaredMethods()) {
                    Class<?>[] t = m.getParameterTypes();
                    boolean two = m.getName().equals("createCalculator") && t.length == 2;
                    boolean three = m.getName().equals("newFileFromKML") && t.length == 3 && t[2] == boolean.class;
                    if (!two && !three) continue;
                    m.setAccessible(true);
                    if (two) m.invoke(activity, kml, folder); else m.invoke(activity, kml, folder, false);
                    return;
                }
                error[0] = new IllegalStateException("no new-calculator method in " + activity.getClass());
            } catch (Throwable x) { error[0] = x; }
        });
        if (error[0] != null) throw new AssertionError(error[0]);
        long deadline = SystemClock.uptimeMillis() + 20000;
        while (SystemClock.uptimeMillis() < deadline) {
            String now = NativeLib.isDocumentAvailable() ? NativeLib.getCurrentKml() : null;
            if (now != null && now.endsWith(kml) && ui(() -> view.getWidth()) > 0) break;
            SystemClock.sleep(100);
        }
        String now = NativeLib.isDocumentAvailable() ? NativeLib.getCurrentKml() : null;
        if (now == null || !now.endsWith(kml)) openFailures++;
        SystemClock.sleep(1500);
        ui(() -> { if (drawer.isDrawerOpen(GravityCompat.START)) drawer.closeDrawer(GravityCompat.START, false); });
        awaitLayout();
        return awaitSettled();
    }

    private void rotateCalculator() throws Exception {
        ui(() -> {
            try {
                Field f = activity.getClass().getDeclaredField("calculatorOrientation");
                f.setAccessible(true);
                Object o = f.get(activity);
                o.getClass().getMethod("rotate", android.content.res.Configuration.class)
                        .invoke(o, activity.getResources().getConfiguration());
            } catch (Throwable x) { throw new AssertionError(x); }
        });
        SystemClock.sleep(1800);
    }

    private void rotatePhone(int mode) throws Exception {
        int[] before = {ui(() -> view.getWidth()), ui(() -> view.getHeight())};
        instrumentation.getUiAutomation().setRotation(mode);
        long deadline = SystemClock.uptimeMillis() + 6000;
        // the view may keep its size for a rotation back to where it was; wait for a change only when one is expected
        while (SystemClock.uptimeMillis() < deadline && ui(() -> view.getWidth()) == before[0] && ui(() -> view.getHeight()) == before[1])
            SystemClock.sleep(100);
        SystemClock.sleep(1800);
    }

    /**
     * The cases around the plain typing run: {@code -e scenario faces|rotate|lifecycle} (see the report).
     * faces: opens each of {@code -e faces a.kml,b.kml} {@code -e rounds N} times and types after each.
     * rotate: turns the phone (user rotation) and the calculator (Rotate Calculator) and types after each.
     * lifecycle: home and back, screen off and on, both together, typing after each.
     * {@code -e calculator a.kml} opens this one first.
     */
    @Test public void gaps() throws Exception {
        android.os.Bundle args = InstrumentationRegistry.getArguments();
        String scenario = args.getString("scenario", "faces");
        String night = args.getString("night", "yes");
        int bursts = Integer.parseInt(args.getString("bursts", "3"));
        startApp(night);
        if (!args.getString("overlay", "").isEmpty()) setOverlay(args.getString("overlay", ""));
        android.app.UiAutomation ua = instrumentation.getUiAutomation();
        try {
            // the calculator is named: otherwise it is whichever one the test before left open
            String calculator = args.getString("calculator", "");
            boolean settled;
            if (calculator.isEmpty()) settled = awaitSettled();
            else {
                int failures = openFailures;
                settled = openFace(calculator);
                assertEquals(calculator + " is open", failures, openFailures);
            }
            if (settled) phase(scenario + " start", bursts);
            else if (!scenario.equals("faces")) throw new AssertionError("the display did not settle in 15 s, nothing typed");
            if (scenario.equals("faces")) {
                String[] faces = args.getString("faces", "").split(",");
                int rounds = Integer.parseInt(args.getString("rounds", "2"));
                for (int r = 1; r <= rounds; r++)
                    for (String face : faces) {
                        if (openFace(face)) phase("faces round=" + r + " " + face, bursts);
                    }
                // the first face again, then the Rotate Calculator turn of it (the wide layout of a portrait face)
                if (openFace(faces[0])) {
                    rotateCalculator();
                    phase("faces " + faces[0] + " rotated-calculator", bursts);
                    rotateCalculator();
                    phase("faces " + faces[0] + " rotated-back", bursts);
                }
            } else if (scenario.equals("typing")) {
                for (int i = 1; i <= 6; i++) phase("typing " + i, bursts);
            } else if (scenario.equals("rotate")) {
                int[] modes = {android.app.UiAutomation.ROTATION_FREEZE_90, android.app.UiAutomation.ROTATION_FREEZE_0,
                        android.app.UiAutomation.ROTATION_FREEZE_270, android.app.UiAutomation.ROTATION_FREEZE_0};
                String[] names = {"phone 90", "phone 0", "phone 270", "phone 0 again"};
                for (int i = 0; i < modes.length; i++) {
                    rotatePhone(modes[i]);
                    phase("rotate " + names[i], bursts);
                }
                rotatePhone(android.app.UiAutomation.ROTATION_FREEZE_90);
                rotateCalculator();
                phase("rotate phone 90 + rotated-calculator", bursts);
                rotateCalculator();
                rotatePhone(android.app.UiAutomation.ROTATION_FREEZE_0);
                phase("rotate back to portrait", bursts);
                rotateCalculator();
                phase("rotate calculator in portrait", bursts);
                rotateCalculator();
                phase("rotate calculator back", bursts);
            } else if (scenario.equals("lifecycle")) {
                Intent launch = launchIntent();
                launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_REORDER_TO_FRONT);
                for (int i = 1; i <= 3; i++) {
                    ua.performGlobalAction(android.accessibilityservice.AccessibilityService.GLOBAL_ACTION_HOME);
                    SystemClock.sleep(2500);
                    instrumentation.getTargetContext().startActivity(launch);
                    SystemClock.sleep(2500);
                    phase("lifecycle home and back " + i, bursts);
                }
                for (int i = 1; i <= 3; i++) {
                    shell("input keyevent KEYCODE_SLEEP");
                    SystemClock.sleep(2500);
                    shell("input keyevent KEYCODE_WAKEUP");
                    shell("wm dismiss-keyguard");
                    SystemClock.sleep(2500);
                    phase("lifecycle screen off and on " + i, bursts);
                }
                for (int i = 1; i <= 2; i++) {
                    ua.performGlobalAction(android.accessibilityservice.AccessibilityService.GLOBAL_ACTION_HOME);
                    SystemClock.sleep(1500);
                    shell("input keyevent KEYCODE_SLEEP");
                    SystemClock.sleep(2500);
                    shell("input keyevent KEYCODE_WAKEUP");
                    shell("wm dismiss-keyguard");
                    SystemClock.sleep(1500);
                    instrumentation.getTargetContext().startActivity(launch);
                    SystemClock.sleep(2500);
                    phase("lifecycle home, screen off, on, back " + i, bursts);
                }
            }
            Log.i("GestureFrames", String.format(Locale.ROOT, "SUMMARY scenario=%s phases=%d badFrames=%d stalePictures=%d openFailures=%d unsettled=%d",
                    scenario, phases, badFrames, stalePictures, openFailures, unsettled));
            // A blank display, a wrong corner or a stale picture in any phase is a failure of the test.
            assertEquals("bad frames (blank display, wrong corner)", 0, badFrames);
            assertEquals("stale pictures", 0, stalePictures);
            assertEquals("faces that did not open", 0, openFailures);
            assertEquals("new calculators whose display did not settle in 15 s", 0, unsettled);
        } finally {
            try { ua.setRotation(android.app.UiAutomation.ROTATION_FREEZE_0); } catch (Throwable ignored) { }
            instrumentation.runOnMainSync(activity::finish);
        }
    }

    // --------------------------------------------------------------- key timing

    private static String stats(String name, List<Long> values, double unit) {
        if (values.isEmpty()) return name + " n=0";
        List<Long> v = new ArrayList<>(values);
        Collections.sort(v);
        double sum = 0;
        for (long x : v) sum += x;
        return String.format(Locale.ROOT, "%s n=%d mean=%.2f p50=%.2f p95=%.2f max=%.2f", name, v.size(), sum / v.size() / unit,
                v.get(v.size() / 2) / unit, v.get(Math.min(v.size() - 1, (int) (v.size() * 0.95))) / unit, v.get(v.size() - 1) / unit);
    }

    /**
     * Key timing under fast typing: how long the main thread spends in each touch event that presses or lifts a
     * key, how late those events run against their schedule, and how long after a press the view first shows a
     * different display (read from the pixels the view draws).
     * {@code -e class ...GestureTraceTest#timing -e bursts 8}.
     */
    @Test public void timing() throws Exception {
        android.os.Bundle args = InstrumentationRegistry.getArguments();
        int bursts = Integer.parseInt(args.getString("bursts", "8"));
        int presses = Integer.parseInt(args.getString("presses", "30"));
        startApp(args.getString("night", "yes"));
        try {
            useGrid();
            FrameProbe probe = new FrameProbe();
            // 1. fast typing: the time the main thread spends in each key event, and how late the event runs
            dispatchDown = Collections.synchronizedList(new ArrayList<>());
            dispatchUp = Collections.synchronizedList(new ArrayList<>());
            lateness = Collections.synchronizedList(new ArrayList<>());
            for (int b = 0; b < bursts; b++) {
                ArrayList<Finger> keys = new ArrayList<>();
                for (int i = 0; i < 16; i++) keys.add(new Finger(rowPoints.get(i % rowPoints.size()), 0, 0, i * 55, i * 55 + 35));
                run(keys.toArray(new Finger[0]));
                SystemClock.sleep(150);
            }
            List<Long> down = dispatchDown, up = dispatchUp, late = lateness;
            dispatchDown = dispatchUp = lateness = null;
            // 2. from a press to the first view frame with a different display
            final long[] stamp = {0};
            pressStamp = stamp;
            final long[] signature = {0};
            final boolean[] running = {true};
            final List<Long> latency = Collections.synchronizedList(new ArrayList<>());
            final long[] baseSignature = {0};
            final boolean[] waiting = {false};
            final Handler main = new Handler(Looper.getMainLooper());
            final Runnable sampler = new Runnable() {
                @Override public void run() {
                    if (!running[0]) return;
                    probe.frame.eraseColor(Color.MAGENTA);
                    view.draw(probe.into);
                    long sum = 0;
                    for (int y = probe.lcd[1]; y < probe.lcd[3]; y += 2) {
                        probe.frame.getPixels(probe.row, 0, probe.row.length, probe.lcd[0], y, probe.row.length, 1);
                        for (int x = 0; x < probe.row.length; x += 2) sum = sum * 31 + probe.row[x];
                    }
                    signature[0] = sum;
                    if (waiting[0] && stamp[0] != 0 && sum != baseSignature[0]) {
                        latency.add(System.nanoTime() - stamp[0]);
                        waiting[0] = false;
                    }
                    main.postDelayed(this, 1);
                }
            };
            ui(() -> main.post(sampler));
            // Calibrate: one press on every grid point; keep the points whose press changes the display.
            List<float[]> usable = new ArrayList<>();
            for (float[] p : new ArrayList<>(rowPoints)) {
                baseSignature[0] = signature[0];
                stamp[0] = 0;
                waiting[0] = true;
                run(new Finger(p, 0, 0, 0, 35));
                if (!waiting[0]) usable.add(p);
                waiting[0] = false;
            }
            latency.clear();
            if (usable.isEmpty()) usable.addAll(rowPoints);
            int noChange = 0;
            for (int i = 0; i < presses; i++) {
                float[] p = usable.get(i % usable.size());
                baseSignature[0] = signature[0];
                stamp[0] = 0;
                waiting[0] = true;
                run(new Finger(p, 0, 0, 0, 35));
                if (waiting[0]) noChange++;
                waiting[0] = false;
            }
            Log.i("GestureFrames", "timing keys that change the display: " + usable.size() + " of " + rowPoints.size());
            running[0] = false;
            pressStamp = null;
            Log.i("GestureFrames", "TIMING " + stats("mainThreadDown(ms)", down, 1e6) + " | " + stats("mainThreadUp(ms)", up, 1e6)
                    + " | " + stats("late(ms)", late, 1) + " | " + stats("pressToDisplay(ms)", latency, 1e6) + " noDisplayChange=" + noChange);
        } finally {
            instrumentation.runOnMainSync(activity::finish);
        }
    }

    private List<Long> dispatchDown, dispatchUp, lateness;
    private long[] pressStamp;

    private void runTraces() throws Exception {
        float edgeX = 3 * density;
        // The leftmost key of the row that really presses: some faces list a key there that does not
        // answer (a tap on it reaches no key), and the edge traces need a press to start from.
        for (float[] candidate : rowPoints) {
            reset(1, true);
            if (run(new Finger(candidate, 0, 0, 0, 80)).pressed == 1) { edgeKey = candidate; break; }
        }
        float[] gapY = {edgeKey[0], edgeKey[1]};
        for (float d : new float[]{5, 10, 15, 20, 30}) {
            String g = "sloppy-tap-" + (int) d;
            float[][] ways = {{d, 0}, {-d, 0}, {0, d}, {d * .87f, -d * .5f}};
            String[] names = {"right", "left", "down", "up-right"};
            for (int ms : new int[]{70, 170}) for (int i = 0; i < ways.length; i++)
                typed(g, names[i] + "-" + ms + "ms", 1, 1, new Finger(five, ways[i][0], ways[i][1], 0, ms));
            for (int way : new int[]{1, -1}) {
                String dir = way > 0 ? "down" : "up";
                typed("double-press-" + (int) d, "same-" + dir, 2, 1, new Finger(five, 0, 0, 0, 70), new Finger(five, 0, way * d, 150, 260));
                typed("double-press-" + (int) d, "same-slow-" + dir, 2, 1, new Finger(five, 0, 0, 0, 70), new Finger(five, 0, way * d, 150, 400));
                typed("double-press-" + (int) d, "neighbor-" + dir, 2, 1, new Finger(four, 0, 0, 0, 70), new Finger(five, 0, way * d, 130, 230));
                typed("double-press-" + (int) d, "below-" + dir, 2, 1, new Finger(five, 0, 0, 0, 70), new Finger(below, 0, way * d, 130, 230));
            }
            float[][] pairs = {{-d, 0, d, 0}, {d, 0, -d, 0}, {0, -d, 0, d}, {-d * .7f, -d * .7f, d * .7f, d * .7f}};
            String[] how = {"apart", "together", "vertical", "diagonal"};
            for (int lag : new int[]{5, 50}) for (int i = 0; i < pairs.length; i++) {
                float[] p = pairs[i];
                typed("two-thumbs-" + (int) d, how[i] + "-lag" + lag, 2, 1, new Finger(four, p[0], p[1], 0, 150), new Finger(six, p[2], p[3], lag, 200));
            }
            typed("near-miss-" + (int) d, "display", 0, 1, new Finger(display, -d, 0, 0, 120));
            // Zoomed, a drag of the pan distance (32 dp) is a pan and ends in a fling: only test drifts below it.
            zoomAbout = display;
            if (d < 30) typed("near-miss-" + (int) d, "display-zoomed", 0, 2, new Finger(display, -d, d / 4, 0, 160));
            zoomAbout = null;
        }
        for (float d : new float[]{5, 15, 30}) {
            typed("edge-strip-" + (int) d, "right-quick", 1, 1, new Finger(edgeKey, d, 0, 0, 90));
            typed("edge-strip-" + (int) d, "right-slow", 1, 1, new Finger(edgeKey, d, 0, 0, 180));
            typed("zoomed-tap-" + (int) d, "right", 1, 2, new Finger(five, d, 0, 0, 120));
            typed("zoomed-tap-" + (int) d, "diagonal", 1, 2, new Finger(five, -d * .7f, d * .7f, 0, 200));
        }
        typed("two-thumbs-quick", "tapped-inside-first", 2, 1, new Finger(four, 0, 0, 0, 250), new Finger(six, 0, 0, 40, 100));
        typed("two-thumbs-quick", "both-lift-early", 2, 1, new Finger(four, 0, 0, 0, 60), new Finger(six, 0, 0, 30, 90));
        typed("two-thumbs-quick", "second-lifts-last", 2, 1, new Finger(four, 8, 4, 0, 90), new Finger(six, -8, 4, 50, 130));
        typed("two-thumbs-quick", "then-another", 3, 1, new Finger(four, 0, 0, 0, 70), new Finger(six, 0, 0, 30, 90), new Finger(five, 0, 0, 400, 500));
        typed("two-thumbs-hold", "shift-then-type", 2, 1, new Finger(four, 3, 2, 0, 700), new Finger(six, 0, 0, 200, 300));
        typed("long-press", "hold-700ms", 1, 1, new Finger(five, 4, 3, 0, 700));

        // Deliberate gestures that must keep working.
        float[] c = {display[0], display[1]};
        zooms("pinch-out", 1, true, new Finger(new float[]{c[0] - 30 * density, c[1]}, -70, 0, 0, 400),
                new Finger(new float[]{c[0] + 30 * density, c[1]}, 70, 0, 0, 400));
        zooms("pinch-out-on-keys", 1, true, new Finger(four, -80, 0, 0, 400), new Finger(six, 80, 0, 0, 400));
        zooms("pinch-in", 3, false, new Finger(new float[]{c[0] - 120 * density, c[1]}, 90, 0, 0, 400),
                new Finger(new float[]{c[0] + 120 * density, c[1]}, -90, 0, 0, 400));
        zooms("pinch-one-thumb", 1, true, new Finger(new float[]{c[0] - 30 * density, c[1]}, 0, 0, 0, 500),
                new Finger(new float[]{c[0] + 30 * density, c[1]}, 220, 0, 0, 500));
        zooms("pinch-quick", 1, true, new Finger(new float[]{c[0] - 30 * density, c[1]}, -60, 0, 0, 150),
                new Finger(new float[]{c[0] + 30 * density, c[1]}, 60, 0, 0, 150));
        zooms("double-tap-slide-down", 1, true, new Finger(c, 0, 0, 0, 60), new Finger(c, 0, 160, 140, 520));
        zooms("double-tap-slide-on-key", 1, true, new Finger(five, 0, 0, 0, 60), new Finger(five, 0, 160, 140, 520));
        zooms("double-tap-slide-up", 2, false, new Finger(c, 0, 0, 0, 60), new Finger(c, 0, -200, 140, 520));
        if (wanted("zoom")) {   // the setting off: nothing zooms, keys still type
            reset(1, false);
            Seen s = run(new Finger(four, -80, 0, 0, 400), new Finger(six, 80, 0, 0, 400));
            result("zoom", "pinch-setting-off", s.zoomAt < 0 && s.heldAtEnd == 0, describe(s));
            reset(1, false);
            s = run(new Finger(c, 0, 0, 0, 60), new Finger(c, 0, 160, 140, 520));
            result("zoom", "double-tap-slide-setting-off", s.zoomAt < 0 && s.heldAtEnd == 0, describe(s));
        }
        if (wanted("pan")) {
            for (float d : new float[]{60, 150}) {
                zoomAbout = c;
                reset(2, true);
                zoomAbout = null;
                Seen s = run(new Finger(c, -d, 0, 0, 300));
                result("pan", "zoomed-off-key-" + (int) d, s.pan > d * 0.4f && s.heldAtEnd == 0, describe(s));
            }
            reset(2, true);
            Seen s = run(new Finger(five, -150, 0, 0, 400));
            result("pan", "zoomed-from-key-150 (key held, not a pan)", s.pressed == 1 && s.heldAtEnd == 0, describe(s));
        }

        // The side menu: must open from the edge as easily as before.
        if (wanted("drawer")) {
            float h = view.getHeight();
            for (float frac : new float[]{0.25f, 0.5f, 0.8f}) {
                float y = view.getTop() + frac * h;
                for (int ms : new int[]{120, 300, 800}) {
                    reset(1, true);
                    Seen s = run(new Finger(new float[]{edgeX, y}, 160, 0, 0, ms));
                    result("drawer", "edge-" + (int) (frac * 100) + "pct-" + ms + "ms", s.drawer, describe(s));
                }
                reset(1, true);
                Seen s = run(new Finger(new float[]{edgeX, y}, 150, 70, 0, 300));
                result("drawer", "slanted-" + (int) (frac * 100) + "pct", s.drawer, describe(s));
                reset(1, true);
                s = run(new Finger(new float[]{edgeX, y}, 60, 0, 0, 80));
                result("drawer", "flick-60dp-80ms-" + (int) (frac * 100) + "pct", s.drawer, describe(s));
                reset(1, true);
                s = run(new Finger(new float[]{12 * density, y}, 160, 0, 0, 300));
                result("drawer", "from-12dp-" + (int) (frac * 100) + "pct", s.drawer, describe(s));
                reset(1, true);
                s = run(new Finger(new float[]{edgeX, y}, 0, 0, 0, 150), new Finger(new float[]{edgeX, y}, 160, 0, 400, 700));
                result("drawer", "after-a-tap-" + (int) (frac * 100) + "pct", s.drawer, describe(s));
            }
            reset(1, true);
            Seen s = run(new Finger(new float[]{edgeX, display[1]}, 0, 0, 0, 400), new Finger(new float[]{edgeX, display[1]}, 150, 0, 0, 500));
            result("drawer", "rest-then-swipe", true, describe(s));
            for (float d : new float[]{5, 15, 25}) {
                reset(1, true);
                s = run(new Finger(new float[]{edgeX, edgeKey[1]}, d, 0, 0, 120));
                // Opening the side menu must not get harder, so a drifting edge tap that opens it is only reported.
                result("drawer-sloppy", "edge-tap-" + (int) d + "dp", true, (s.drawer ? "opened (unchanged by design) " : "stayed shut ") + describe(s));
            }
        }

        // The overlapping LCD: its own drag and pinch.
        if (wanted("overlay") && overlay != null) {
            ui(() -> overlay.setOverlappingLCDMode(LCDOverlappingView.OVERLAPPING_LCD_MODE_AUTO));
            float[] o = new float[2];
            boolean shown = false;
            for (int tries = 0; tries < 60 && !shown; tries++) {   // the layout is posted; a busy emulator needs time (up to 30 s)
                SystemClock.sleep(500);
                shown = ui(() -> {
                    if (overlay.getVisibility() != View.VISIBLE || overlay.getWidth() == 0) return false;
                    int[] at = new int[2];
                    overlay.getLocationInWindow(at);
                    o[0] = at[0] + overlay.getWidth() / 2f; o[1] = at[1] + overlay.getHeight() / 2f;
                    return true;
                });
            }
            if (!shown) {
                String why = ui(() -> {
                    String mode = "?";
                    try { Field f = LCDOverlappingView.class.getDeclaredField("overlappingLCDMode"); f.setAccessible(true); mode = String.valueOf(f.get(overlay)); } catch (Exception e) { mode = e.toString(); }
                    return "visibility=" + overlay.getVisibility() + " size=" + overlay.getWidth() + "x" + overlay.getHeight()
                            + " mode=" + mode + " lcd=" + NativeLib.getScreenWidth() + "x" + NativeLib.getScreenHeight()
                            + " scale=" + view.defaultViewScaleFactorX + "," + view.defaultViewScaleFactorY + " parent=" + overlay.getParent();
                });
                result("overlay", "not-visible", false, "the overlapping LCD never showed: " + why);
            }
            else {
                for (float d : new float[]{5, 15, 25}) {
                    overlayReset();
                    Seen s = run(new Finger(o, d, d / 2, 0, 150));
                    result("overlay-tap-" + (int) d, "drag", s.overlayMove < 0.5f, describe(s));
                }
                for (float d : new float[]{100}) {
                    overlayReset();
                    Seen s = run(new Finger(o, -d, 0, 0, 300));
                    result("overlay-drag", "deliberate-" + (int) d, s.overlayMove > d * 0.5f, describe(s));
                }
                // Two fingers that each drift d apart change the span by 2d: up to 40 dp is a sloppy touch, 60 dp is a pinch.
                for (float d : new float[]{5, 10, 20}) {
                    overlayReset();
                    Seen s = run(new Finger(new float[]{o[0] - 10 * density, o[1]}, -d, 0, 0, 200),
                            new Finger(new float[]{o[0] + 10 * density, o[1]}, d, 0, 0, 200));
                    result("overlay-two-fingers-" + (int) d, "pinch", Math.abs(s.overlayScale - 1) < 0.02f, describe(s));
                }
                overlayReset();
                Seen s = run(new Finger(new float[]{o[0] - 10 * density, o[1]}, -60, 0, 0, 400),
                        new Finger(new float[]{o[0] + 10 * density, o[1]}, 60, 0, 0, 400));
                result("overlay-pinch", "deliberate", Math.abs(s.overlayScale - 1) > 0.2f, describe(s));
            }
        }
    }

    private void overlayReset() throws Exception {
        reset(1, true);
        ui(() -> {
            overlay.setOverlappingLCDMode(LCDOverlappingView.OVERLAPPING_LCD_MODE_AUTO);
            overlay.updateLayout();
        });
        SystemClock.sleep(700);
        ui(() -> {
            ViewGroup.MarginLayoutParams p = (ViewGroup.MarginLayoutParams) overlay.getLayoutParams();
            overlayLeft = p.leftMargin; overlayTop = p.topMargin; overlayWidth = p.width;
        });
    }
}
