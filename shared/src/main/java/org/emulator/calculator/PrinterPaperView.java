// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.RectF;
import android.os.SystemClock;
import android.util.Log;
import android.view.MotionEvent;
import android.view.View;

import androidx.core.view.ViewCompat;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;

/**
 * The HP 82240B at work, as emu-web shows it: the head crosses the paper and the paper feeds as the
 * calculator prints. The power switch and the paper advance button work; a drag on the paper scrolls back.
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

    private final PrinterSimulator printer;
    private long renderer;
    private Bitmap picture;
    private float left, top;                            // of the picture in the view
    private int row = -1, column, paper, rows, scroll;
    private boolean moving, dirty = true, running, powered, repaint;
    private long lastTick, switchedAt;
    private double switchFrom;
    private float dragY;
    private int dragScroll;
    private boolean dragging;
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
        int height = Math.round(width * (float) HEIGHT / WIDTH);
        picture = width >= 2 && height >= 4 ? Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888) : null;
        left = (w - width) / 2;
        top = 0;
        dirty = true;
        repaint = picture != null;
    }

    /**
     * Where the picture is in the view: centered like the calculator, which is centered in the window, so the
     * two line up whatever tabs and bars the panel has above the printer. Where the picture fills the height
     * of the view, or the calculator's center is out of reach, it is as near as it can get.
     */
    private float pictureTop() {
        if (picture == null) return 0;
        float room = getHeight() - picture.getHeight();
        if (room <= 0) return 0;
        float wanted = room / 2;
        View calculator = getRootView().findViewById(R.id.main_screen_view);
        if (calculator != null && calculator.isShown() && calculator != this) {
            int[] there = new int[2], here = new int[2];
            calculator.getLocationInWindow(there);
            getLocationInWindow(here);
            wanted = there[1] + calculator.getHeight() / 2f - here[1] - picture.getHeight() / 2f;
        }
        return Math.max(0, Math.min(room, wanted));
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
        top = pictureTop();
        canvas.drawBitmap(picture, left, top, null);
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

    @Override
    public boolean onTouchEvent(MotionEvent event) {
        if (picture == null) return false;
        float unit = picture.getWidth() / (float) WIDTH;
        float x = (event.getX() - left) / unit, y = (event.getY() - top) / unit;
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                if (SWITCH.contains(x, y)) togglePower();
                else if (ADVANCE.contains(x, y)) advance();
                else if (PAPER.contains(x, y)) {
                    dragging = true;
                    dragY = event.getY();
                    dragScroll = scroll;
                    getParent().requestDisallowInterceptTouchEvent(true);
                }
                return true;
            case MotionEvent.ACTION_MOVE:
                if (dragging) {
                    // one dot row in view pixels; the paper follows the finger
                    float dot = unit * PAPER_UNITS / PAPER_DOTS;
                    int capacity = (int) (PAPER.bottom * unit / dot);
                    int most = Math.max(0, rows + 8 - capacity);
                    scroll = Math.max(0, Math.min(most, dragScroll + Math.round((event.getY() - dragY) / dot)));
                    dirty = true;
                }
                return true;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                dragging = false;
                return true;
            default:
                return true;
        }
    }

    // for the tests of this package
    int[] paperBoundsForTest() {
        return paperBounds;
    }

    /** The picture in the view: left, top, width, height; for the tests. */
    float[] pictureForTest() {
        return picture == null ? null : new float[]{left, top, picture.getWidth(), picture.getHeight()};
    }

    boolean movingForTest() {
        return moving;
    }
}
