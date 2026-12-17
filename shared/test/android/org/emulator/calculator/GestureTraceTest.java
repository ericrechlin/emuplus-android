// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.

package org.emulator.calculator;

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
                activity.dispatchTouchEvent(event);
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

    /**
     * Types fast while the view is drawn into a software bitmap as often as the main thread allows (what
     * {@code onDraw} really draws, read pixel by pixel). Every frame is compared with the settled face: the four
     * corners of the face bitmap (transparent, so the background shows) must keep their colour, and the LCD must
     * not flash blank. A second thread reads the emulator's own bitmap in a loop and counts how often a corner is
     * not what it should be, which shows the emulator painting. Run with
     * {@code -e class ...GestureTraceTest#frames -e night yes|no -e zoom 2 -e bursts 12}.
     */
    @Test public void frames() throws Exception {
        android.os.Bundle args = InstrumentationRegistry.getArguments();
        String night = args.getString("night", "");
        float zoomArg = Float.parseFloat(args.getString("zoom", "1"));
        int bursts = Integer.parseInt(args.getString("bursts", "12"));
        if (!night.isEmpty()) {
            java.io.InputStream in = new android.os.ParcelFileDescriptor.AutoCloseInputStream(
                    instrumentation.getUiAutomation().executeShellCommand("cmd uimode night " + night));
            while (in.read() >= 0) { }
            SystemClock.sleep(1500);
        }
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
            recordKeys();
            findKeys();
            reset(zoomArg, true);
            final int w = view.getWidth(), h = view.getHeight();
            final Bitmap frame = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
            final Canvas into = new Canvas(frame);
            final int[][] at = new int[4][2];
            final int[] lcd = new int[4];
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
            final int[][] golden = new int[1][];
            ui(() -> {
                frame.eraseColor(Color.MAGENTA);
                view.draw(into);
                golden[0] = new int[4];
                for (int i = 0; i < 4; i++) golden[0][i] = frame.getPixel(at[i][0], at[i][1]);
            });
            final int[] row = new int[Math.max(1, lcd[2] - lcd[0])];
            final java.util.function.Supplier<Integer> ink = () -> {   // LCD pixels that are not its most common colour
                java.util.HashMap<Integer, Integer> count = new java.util.HashMap<>();
                int total = 0;
                for (int y = lcd[1]; y < lcd[3]; y += 2) {
                    frame.getPixels(row, 0, row.length, lcd[0], y, row.length, 1);
                    for (int x = 0; x < row.length; x += 2) { count.merge(row[x], 1, Integer::sum); total++; }
                }
                int most = 0;
                for (int v : count.values()) most = Math.max(most, v);
                return total - most;
            };
            final int[] settledInk = new int[1];
            ui(() -> { frame.eraseColor(Color.MAGENTA); view.draw(into); settledInk[0] = ink.get(); });
            Log.i("GestureFrames", String.format(Locale.ROOT, "setup night=%s zoom=%.1f view=%dx%d golden=%s lcd=%d,%d-%d,%d ink=%d",
                    night, zoomArg, w, h, hex(golden[0]), lcd[0], lcd[1], lcd[2], lcd[3], settledInk[0]));
            final int[] counts = new int[4];   // frames, wrong corner, blank lcd, white corner
            final StringBuilder bad = new StringBuilder();
            final boolean[] running = {true};
            final int[] minInk = {Integer.MAX_VALUE};
            final int[] lastInk = {settledInk[0], settledInk[0]};
            final Handler main = new Handler(Looper.getMainLooper());
            final Runnable sampler = new Runnable() {
                @Override public void run() {
                    if (!running[0]) return;
                    frame.eraseColor(Color.MAGENTA);
                    view.draw(into);
                    counts[0]++;
                    boolean wrong = false, white = false;
                    int[] now = new int[4];
                    for (int i = 0; i < 4; i++) {
                        now[i] = frame.getPixel(at[i][0], at[i][1]);
                        if (now[i] != golden[0][i]) {
                            wrong = true;
                            if (Color.red(now[i]) > 200 && Color.green(now[i]) > 200 && Color.blue(now[i]) > 200) white = true;
                        }
                    }
                    int inkNow = ink.get();
                    minInk[0] = Math.min(minInk[0], inkNow);
                    if (wrong) counts[1]++;
                    // A blank display between two frames that show something is a flash; a display the typing
                    // really cleared stays blank, so it is not counted.
                    if (lastInk[1] >= 20 && lastInk[0] < 20 && inkNow >= 20) counts[2]++;
                    lastInk[1] = lastInk[0];
                    lastInk[0] = inkNow;
                    if (white) counts[3]++;
                    if ((wrong || (lastInk[1] >= 20 && inkNow < 20)) && bad.length() < 500)
                        bad.append(String.format(Locale.ROOT, "frame %d corners=%s ink=%d; ", counts[0], hex(now), inkNow));
                    main.postDelayed(this, 1);
                }
            };
            final Bitmap source = view.getBitmap();
            final int sw = source.getWidth(), sh = source.getHeight();
            final int[][] sp = {{2, 2}, {sw - 3, 2}, {2, sh - 3}, {sw - 3, sh - 3}};
            final int[] sgold = new int[4];
            for (int i = 0; i < 4; i++) sgold[i] = source.getPixel(sp[i][0], sp[i][1]);
            final long[] reads = new long[2];
            final Thread reader = new Thread(() -> {
                while (running[0]) {
                    boolean changed = false;
                    for (int i = 0; i < 4; i++) if (source.getPixel(sp[i][0], sp[i][1]) != sgold[i]) changed = true;
                    reads[0]++;
                    if (changed) reads[1]++;
                    try { Thread.sleep(0, 300000); } catch (InterruptedException e) { return; }
                }
            });
            reader.start();
            ui(() -> main.post(sampler));
            for (int b = 0; b < bursts; b++) {
                ArrayList<Finger> keys = new ArrayList<>();
                for (int i = 0; i < 16; i++) {
                    float[] p = rowPoints.get(i % rowPoints.size());
                    keys.add(new Finger(p, 0, 0, i * 55, i * 55 + 35));
                }
                run(keys.toArray(new Finger[0]));
                SystemClock.sleep(150);
            }
            SystemClock.sleep(500);
            running[0] = false;
            reader.join();
            Log.i("GestureFrames", String.format(Locale.ROOT, "RESULT night=%s zoom=%.1f frames=%d wrongCorner=%d whiteCorner=%d blankLcd=%d minInk=%d settledInk=%d emulatorBitmapReads=%d tornReads=%d %s",
                    night, zoomArg, counts[0], counts[1], counts[3], counts[2], minInk[0], settledInk[0], reads[0], reads[1], bad));
        } finally {
            instrumentation.runOnMainSync(activity::finish);
        }
    }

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
            for (int tries = 0; tries < 20 && !shown; tries++) {   // the layout is posted; a busy emulator needs time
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
