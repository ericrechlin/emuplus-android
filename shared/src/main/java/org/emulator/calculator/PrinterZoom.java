// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

/**
 * Where the picture of the printer is in its view, and how large: the pan and zoom of {@link PrinterPaperView}.
 * The limits are the calculator's (PanAndScaleView): from the size that fits the view to eight times that size,
 * and no edge of a picture larger than the view comes inside the view.
 */
final class PrinterZoom {
    static final float MAX = 8;

    private float viewWidth, viewHeight, width, height;     // the view, and the picture at its normal size
    private float center;                                   // where the picture's middle belongs while it is lower than the view
    private float zoom = 1, left, top;

    /** A new view or a new picture: normal size again, as for the calculator. */
    void reset(float viewWidth, float viewHeight, float width, float height) {
        this.viewWidth = viewWidth;
        this.viewHeight = viewHeight;
        this.width = width;
        this.height = height;
        center = viewHeight / 2;
        normal();
    }

    void normal() {
        zoom = 1;
        constrain();
    }

    /** The height in the view at which the middle of the picture belongs, as far as the picture's height leaves a choice. */
    void setCenter(float center) {
        this.center = center;
        constrain();
    }

    /** Larger or smaller by this factor; the point of the picture at (x, y) stays there. */
    void zoom(float factor, float x, float y) {
        float before = zoom;
        zoom = Math.max(1, Math.min(MAX, zoom * factor));
        left = x - (x - left) * zoom / before;
        top = y - (y - top) * zoom / before;
        constrain();
    }

    /** Moves the picture; returns how much of dy the limits left over. */
    float pan(float dx, float dy) {
        float from = top;
        left += dx;
        top += dy;
        constrain();
        return dy - (top - from);
    }

    private void constrain() {
        float roomX = viewWidth - getWidth(), roomY = viewHeight - getHeight();
        left = roomX >= 0 ? (float) Math.floor(roomX / 2) : Math.max(roomX, Math.min(0, left));
        top = roomY >= 0 ? Math.max(0, Math.min(roomY, center - getHeight() / 2)) : Math.max(roomY, Math.min(0, top));
    }

    boolean isZoomed() {
        return zoom > 1;
    }

    float getZoom() {
        return zoom;
    }

    float getLeft() {
        return left;
    }

    float getTop() {
        return top;
    }

    float getWidth() {
        return width * zoom;
    }

    float getHeight() {
        return height * zoom;
    }
}
