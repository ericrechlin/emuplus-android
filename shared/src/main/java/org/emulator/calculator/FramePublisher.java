// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.

package org.emulator.calculator;

import android.graphics.Bitmap;

/**
 * Keeps what the screen shows apart from what the emulator is drawing.
 *
 * <p>The emulator paints the calculator into a bitmap in steps: the face first, then the display, then the
 * held keys. Drawn in the middle of that, the picture is half finished (a blank display, corners that are
 * not yet transparent). So there are four bitmaps of the calculator's size: the emulator paints one, and when
 * it has finished a repaint (it lets go of its drawing lock) that bitmap becomes the latest picture and
 * another one becomes the one it paints, with what it painted meanwhile copied into it (only those
 * rectangles, not the whole picture). The view asks for the latest picture and draws it; the two bitmaps it
 * drew last are not painted over, because the renderer may still read them. The roles change under a small
 * lock of their own (picture-swap.c). The view never takes, nor waits for, the emulator's drawing lock, so a
 * long repaint cannot keep it from showing the newest finished picture.
 */
public final class FramePublisher {
    /** How many bitmaps the emulator and the view share (see PICTURE_COUNT in picture-swap.h). */
    public static final int BUFFERS = 4;

    private Bitmap[] buffers;

    /** Gives the native layer the bitmaps for a new size; the emulator paints the first one. */
    public synchronized void setBuffers(Bitmap[] bitmaps) {
        buffers = bitmaps;
        nativeSetBuffers(bitmaps);
    }

    /** The latest finished picture, or null if the emulator did not finish one yet. */
    public synchronized Bitmap acquire() {
        if (buffers == null) return null;
        int i = nativeAcquire();
        return i < 0 || i >= buffers.length ? null : buffers[i];
    }

    /** The bitmap the emulator paints now (for the tests: it is behind the latest picture only while it paints). */
    public synchronized Bitmap emulatorBitmap() {
        if (buffers == null) return null;
        int i = nativeBack();
        return i < 0 || i >= buffers.length ? null : buffers[i];
    }

    private static native void nativeSetBuffers(Bitmap[] bitmaps);

    private static native int nativeAcquire();

    private static native int nativeBack();
}
