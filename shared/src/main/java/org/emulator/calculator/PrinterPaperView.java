// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.RectF;
import android.os.SystemClock;
import android.util.Log;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewConfiguration;

import androidx.core.view.ViewCompat;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;

/**
 * The HP 82240B at work, as emu-web shows it: the head crosses the paper and the paper feeds as the
 * calculator prints. The power switch and the paper advance button work; a drag on the paper scrolls back.
 * Two fingers zoom the picture as they zoom the calculator, when the same setting allows it; a drag then moves it.
 */
public class PrinterPaperView extends View {

    /** The page this view is on the printer screen. */
    static final class Page implements PrinterSimulatorFragment.PageFactory {
        @Override
        public CharSequence title(Context context) {
            return context.getString(R.string.tab_printer_animated);
        }

        @Override
        public View create(Context context, PrinterSimulator printer) {
            return new PrinterPaperView(context, printer);
        }
    }

    // the drawing's own units (PrinterGeometry.h) and the places of its controls on it
    private static final int WIDTH = 800, HEIGHT = 1644, PAPER_UNITS = 512, PAPER_DOTS = 178;
    static final RectF SWITCH = new RectF(64, 1017, 64 + 157, 1017 + 85);
    static final RectF ADVANCE = new RectF(622, 1027, 622 + 108, 1027 + 70);
    private static final RectF PAPER = new RectF(151, 0, 151 + PAPER_UNITS, 742);
    private static final double SLIDE_MS = 150;
    /** Zoomed, the picture is painted up to this wide (five pixels for a printed dot) and enlarged from there. */
    private static final int SHARP_WIDTH = 1391;

    private final PrinterSimulator printer;
    private long renderer;
    private Bitmap picture;
    private int normalWidth;                            // of the picture that fits the view
    private final PrinterZoom place = new PrinterZoom();
    private final ZoomGesture zoomGesture;
    private final Paint smooth = new Paint(Paint.FILTER_BITMAP_FLAG);
    private int row = -1, column, paper, rows, scroll;
    private boolean moving, dirty = true, running, powered, repaint;
    private long lastTick, switchedAt;
    private double switchFrom;
    private float dragX, dragY, dragScroll;
    private boolean dragging, touched;                  // a finger moves the paper; a finger is down
    private RectF pressed;                              // the control under the finger
    private int[] paperBounds = {0, 0};

    private final Runnable frame = new Runnable() {
        @Override
        public void run() {
            if (!running || getWindowVisibility() != VISIBLE) return;
            step();
            postOnAnimationDelayed(this, 0);
        }
    };

    PrinterPaperView(Context context, PrinterSimulator printer) {
        super(context);
        this.printer = printer;
        powered = printer.isPowered();
        switchFrom = powered ? 1 : 0;
        zoomGesture = new ZoomGesture(ViewConfiguration.get(context), getResources().getDisplayMetrics().density, true,
                new ZoomGesture.Listener() {
                    @Override
                    public boolean onKey(int pointerId) {
                        return false;
                    }

                    @Override
                    public void zoomStarted() {
                        dragging = false;               // the fingers are the zoom's until they lift
                        pressed = null;
                    }

                    @Override
                    public void zoom(float factor, float x, float y) {
                        place.zoom(factor, x, y);
                        invalidate();
                    }
                });
        setContentDescription(context.getString(R.string.tab_printer_animated));
        ViewCompat.addAccessibilityAction(this, context.getString(R.string.printer_paper_advance),
                (v, a) -> { advance(); return true; });
        ViewCompat.addAccessibilityAction(this, context.getString(R.string.printer_power),
                (v, a) -> { togglePower(); return true; });
    }

    private static byte[] asset(Context context, String name) throws IOException {
        try (InputStream in = context.getAssets().open(name); ByteArrayOutputStream out = new ByteArrayOutputStream()) {
            byte[] buffer = new byte[4096];
            for (int n; (n = in.read(buffer)) > 0; ) out.write(buffer, 0, n);
            return out.toByteArray();
        }
    }

    @Override
    protected void onAttachedToWindow() {
        super.onAttachedToWindow();
        try {
            renderer = PrinterRenderer.create(asset(getContext(), "printer/82240.face"),
                    asset(getContext(), "printer/head.face"));
        } catch (IOException e) {
            Log.e("printer", "the printer artwork could not be read", e);
        }
        row = -1;                                       // take all the paper again
        running = renderer != 0;
        removeCallbacks(frame);
        if (running) post(frame);
    }

    // No frames while the app is in the background: the loop ran at the display's rate for as long as
    // the printer was open, also when nobody could see it.
    @Override
    protected void onWindowVisibilityChanged(int visibility) {
        super.onWindowVisibilityChanged(visibility);
        removeCallbacks(frame);
        lastTick = 0;
        if (running && visibility == VISIBLE) post(frame);
    }

    @Override
    protected void onDetachedFromWindow() {
        running = false;
        removeCallbacks(frame);
        if (renderer != 0) PrinterRenderer.destroy(renderer);
        renderer = 0;
        super.onDetachedFromWindow();
    }

    @Override
    protected void onSizeChanged(int w, int h, int oldWidth, int oldHeight) {
        int width = Math.min(3986, Math.min(w, h * WIDTH / HEIGHT));
        picture = newPicture(width);
        normalWidth = width;
        place.reset(w, h, width, picture == null ? 0 : picture.getHeight());
        dirty = true;
        repaint = picture != null;
    }

    private static Bitmap newPicture(int width) {
        int height = Math.round(width * (float) HEIGHT / WIDTH);
        return width >= 2 && height >= 4 ? Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888) : null;
    }

    /**
     * The height in the view for the middle of the picture: centered like the calculator, which is centered in
     * the window, so the two line up whatever tabs and bars the panel has above the printer.
     */
    private float center() {
        View calculator = getRootView().findViewById(R.id.main_screen_view);
        if (calculator == null || !calculator.isShown() || calculator == this) return getHeight() / 2f;
        int[] there = new int[2], here = new int[2];
        calculator.getLocationInWindow(there);
        getLocationInWindow(here);
        // not where the keyboard of the phone has moved the calculator: the printer stays
        return there[1] - calculator.getTranslationY() + calculator.getHeight() / 2f - here[1];
    }

    private static boolean zoomAllowed() {
        return EmuApplication.getSettings().getBoolean("settings_allow_pinch_zoom", true);
    }

    /** After a zoom the picture is painted again at its new size, as far as that stays cheap enough to print in. */
    private void sharpen() {
        int width = place.isZoomed() ? Math.max(normalWidth, Math.min(SHARP_WIDTH, Math.round(place.getWidth()))) : normalWidth;
        if (width == picture.getWidth()) return;
        picture = newPicture(width);
        repaint = true;
        invalidate();
    }

    private double switchPosition(long now) {
        double t = Math.min(1, (now - switchedAt) / SLIDE_MS);
        double to = powered ? 1 : 0;
        return switchFrom + (to - switchFrom) * t;
    }

    private void step() {
        if (picture == null || !isShown()) {
            lastTick = 0;
            return;
        }
        if (place.isZoomed() && !zoomAllowed()) {       // the setting was switched off: there is no other way back
            place.normal();
            invalidate();
        }
        if (!touched) sharpen();
        long now = SystemClock.uptimeMillis();
        int[] at = printer.getPosition();
        boolean reset = row < 0 || at[2] != paper || at[0] < row;
        if (reset || at[0] != row || at[1] != column) {
            int total = at[0] + (at[1] > 0 ? 8 : 0);
            PrinterRenderer.ink(renderer, printer.getImage(), reset ? 0 : Math.max(0, rows - 8), total);
            row = at[0];
            column = at[1];
            paper = at[2];
            rows = total;
            if (!dragging) scroll = 0;
            moving = PrinterRenderer.tick(renderer, 0, row, column, reset);
            if (!reset) moving = true;
            dirty = true;
        } else if (moving) {
            moving = PrinterRenderer.tick(renderer, lastTick == 0 ? 0 : now - lastTick, row, column, false);
            dirty = true;
        }
        lastTick = now;
        boolean sliding = now - switchedAt <= SLIDE_MS + 50;
        if (!dirty && !sliding) return;
        dirty = false;
        int[] bounds = PrinterRenderer.paint(renderer, picture, powered, switchPosition(now), scroll);
        if (bounds != null) paperBounds = bounds;
        invalidate();
    }

    @Override
    protected void onDraw(Canvas canvas) {
        if (picture == null) return;
        if (repaint && renderer != 0) {
            // A new size has a new, empty picture: paint it now, not at the next step, which would show
            // it blank for a frame (the printer flickered while the splitter was dragged).
            repaint = false;
            int[] bounds = PrinterRenderer.paint(renderer, picture, powered, switchPosition(SystemClock.uptimeMillis()), scroll);
            if (bounds != null) paperBounds = bounds;
        }
        place.setCenter(center());
        if (place.isZoomed() || picture.getWidth() != normalWidth)
            canvas.drawBitmap(picture, null, new RectF(place.getLeft(), place.getTop(),
                    place.getLeft() + place.getWidth(), place.getTop() + place.getHeight()), smooth);
        else
            canvas.drawBitmap(picture, place.getLeft(), place.getTop(), null);
    }

    private void togglePower() {
        long now = SystemClock.uptimeMillis();
        switchFrom = switchPosition(now);
        switchedAt = now;
        powered = !powered;
        printer.setPowered(powered);
        dirty = true;
    }

    private void advance() {
        printer.paperAdvance();
    }

    /** The finger, or the point between the fingers, moved by this much. */
    private void drag(float dx, float dy, boolean one) {
        // One dot row in view pixels. The paper follows the finger. In a zoomed picture the paper is one strip:
        // down goes to the picture's top edge and then back through the paper, up the same way.
        float dot = place.getWidth() / WIDTH * PAPER_UNITS / PAPER_DOTS;
        int most = Math.max(0, rows + 8 - (int) (PAPER.bottom * PAPER_DOTS / PAPER_UNITS));
        boolean paper = dragging && (one || !zoomAllowed());
        float back = Math.max(0, Math.min(most, dragScroll));
        if (paper && dy < 0 && back > 0 && place.isZoomed()) {
            float used = Math.max(dy, -back * dot);
            dragScroll = back + used / dot;
            dy -= used;
        }
        if (place.isZoomed()) {
            dy = place.pan(dx, dy);
            if (dy < 0) dy = 0;
            else if (dy > 0) dragScroll = back;
            invalidate();
        }
        if (!paper) return;
        dragScroll += dy / dot;
        int to = Math.max(0, Math.min(most, Math.round(dragScroll)));
        if (to != scroll) {
            scroll = to;
            dirty = true;
        }
    }

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        if (picture == null) return false;
        int action = event.getActionMasked(), lifted = action == MotionEvent.ACTION_POINTER_UP ? event.getActionIndex() : -1;
        float focusX = 0, focusY = 0;
        int fingers = event.getPointerCount() - (lifted < 0 ? 0 : 1);
        for (int i = 0; i < event.getPointerCount(); i++) {
            if (i == lifted) continue;
            focusX += event.getX(i) / fingers;
            focusY += event.getY(i) / fingers;
        }
        float unit = place.getWidth() / WIDTH;
        float x = (event.getX() - place.getLeft()) / unit, y = (event.getY() - place.getTop()) / unit;
        if (action == MotionEvent.ACTION_DOWN) {
            touched = true;
            pressed = SWITCH.contains(x, y) ? SWITCH : ADVANCE.contains(x, y) ? ADVANCE : null;
            dragging = pressed == null && PAPER.contains(x, y);
            dragScroll = scroll;
            getParent().requestDisallowInterceptTouchEvent(true);
        }
        // The move first, then the zoom about the point the fingers are at now.
        if (action == MotionEvent.ACTION_MOVE) {
            if (pressed != null && !pressed.contains(x, y)) pressed = null;
            // a second tap that may still become the one-finger zoom moves nothing
            boolean sliding = zoomAllowed() && (zoomGesture.isSliding() || zoomGesture.isSlideCandidate());
            if (pressed == null && !sliding) drag(focusX - dragX, focusY - dragY, fingers == 1);
        } else if (action == MotionEvent.ACTION_POINTER_DOWN) {
            pressed = null;
        }
        dragX = focusX;
        dragY = focusY;
        if (zoomAllowed()) zoomGesture.onTouchEvent(event);
        if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
            // A control works when the finger lifts from it: a finger that went down there may be the first of two.
            if (action == MotionEvent.ACTION_UP && pressed == SWITCH) togglePower();
            else if (action == MotionEvent.ACTION_UP && pressed == ADVANCE) advance();
            pressed = null;
            dragging = touched = false;
        }
        return true;
    }

    // for the tests of this package
    int[] paperBoundsForTest() {
        return paperBounds;
    }

    /** The picture in the view: left, top, width, height; for the tests. */
    float[] pictureForTest() {
        return picture == null ? null : new float[]{place.getLeft(), place.getTop(), place.getWidth(), place.getHeight()};
    }

    /** The scrolled-back dot rows, and the width the picture is painted at; for the tests. */
    int[] scrollAndSharpnessForTest() {
        return new int[]{scroll, picture == null ? 0 : picture.getWidth()};
    }

    boolean movingForTest() {
        return moving;
    }
}
