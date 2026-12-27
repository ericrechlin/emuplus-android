// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.calculator;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;

/** An optional LCD layer on the view. Neither the published frame nor a screen copy is modified. */
final class LcdGrid {
    private final Paint nearest = new Paint(0);
    private final Rect matrix = new Rect(), rendered = new Rect();
    private final Canvas sampler = new Canvas();
    private Bitmap samples, picture;
    private int[] dots;

    LcdGrid() {
        nearest.setFilterBitmap(false);
    }

    // Canvas translates by pan and then scales. Keep the final copy one-to-one
    // on device pixels, or a fractional edge can drop a column of the LCD.
    static float snap(float edge, float scale, float pan) {
        return scale > 0 ? (Math.round(edge * scale + pan) - pan) / scale : edge;
    }

    boolean draw(Canvas canvas, Bitmap source, Rect lcd, RectF target, float scaleX, float scaleY,
                 boolean gaps) {
        if (!NativeLib.isDocumentAvailable()) return false;
        int cols = NativeLib.getScreenWidthNative();
        if (cols <= 0) return false;
        int rows = NativeLib.getScreenHeightNative();
        int w = Math.round(target.width() * scaleX), h = Math.round(target.height() * scaleY);
        if (rows <= 0 || cols > 137 || rows > 80 || w < cols || h < rows || w > 8192 || h > 8192
                || w * h > 4194304 || !MainScreenView.lcdFits(source.getWidth(), source.getHeight(),
                        lcd.left, lcd.top, lcd.width(), lcd.height())) return false;

        // Keep the original copy at whole pitches. Emu42+ also does its own
        // area averaging when it draws directly at the size of the view.
        if (!gaps && ((w % cols == 0 && h % rows == 0) ||
                (Family.is42() && w == lcd.width() && h == lcd.height()))) return false;

        // A software canvas samples one pixel at each dot centre. Read only
        // those pixels, never the whole phone-sized bitmap or a live LCD.
        if (matrix.width() != cols || matrix.height() != rows) {
            matrix.set(0, 0, cols, rows);
            samples = Bitmap.createBitmap(cols, rows, Bitmap.Config.ARGB_8888);
            sampler.setBitmap(samples);
            dots = new int[cols * rows];
        }
        if (source.hasAlpha()) samples.eraseColor(0);
        sampler.drawBitmap(source, lcd, matrix, nearest);
        samples.getPixels(dots, 0, cols, 0, 0, cols, rows);
        // Reuse the same surface during a pinch. Leave room to zoom in.
        if (picture == null || picture.getWidth() < w || picture.getHeight() < h) {
            boolean room = w * h <= 2600000;
            picture = Bitmap.createBitmap(w + (room ? w / 4 : 0), h + (room ? h / 4 : 0), Bitmap.Config.ARGB_8888);
        }
        if (!NativeLib.renderLcdGrid(picture, w, h, dots, cols, rows, NativeLib.getLCDBackgroundColor(), gaps))
            return false;
        rendered.set(0, 0, w, h);
        canvas.drawBitmap(picture, rendered, target, nearest);
        return true;
    }
}
