// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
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
 * <p>The emulator thread paints the calculator into one bitmap, a piece at a time: the face first, then
 * the display, then the held keys. If the view draws that bitmap while the thread is in the middle of a
 * repaint, it shows a half-finished picture (a blank display, corners that are not yet transparent).
 * The view therefore draws copies instead. A copy is taken on the UI thread, between two repaints:
 * native code takes the emulator's drawing lock for the copy and gives up at once if the emulator is
 * painting, and the view tries again on the next frame. The copies rotate through three bitmaps so a
 * picture the renderer still reads is never written over.
 */
public final class FramePublisher {
    private final FrameRing<Bitmap> ring = new FrameRing<>();

    /** What the last copy said, and how often each answer came (read by the device tests). */
    static volatile int lastCopy = 99;
    static final java.util.concurrent.atomic.AtomicIntegerArray answers = new java.util.concurrent.atomic.AtomicIntegerArray(8);

    /** 1 when {@code to} now holds a finished copy of {@code from}, 0 when the emulator was painting, below 0 when it cannot be copied. */
    private static native int copy(Bitmap from, Bitmap to);

    /**
     * Takes a new finished copy of {@code source} if the emulator is not painting.
     *
     * @return true if the copy was taken, false if the emulator was painting (try again on the next frame)
     */
    public boolean publish(Bitmap source) {
        if (source == null || source.isRecycled()) return false;
        boolean taken = ring.publish(source, BITMAPS);
        lastCopy = ring.lastAnswer;
        answers.incrementAndGet(Math.max(0, Math.min(7, lastCopy < 0 ? 1 - lastCopy : lastCopy)));
        return taken;
    }

    private static final FrameRing.Pictures<Bitmap> BITMAPS = new FrameRing.Pictures<Bitmap>() {
        @Override public int width(Bitmap b) { return b.getWidth(); }
        @Override public int height(Bitmap b) { return b.getHeight(); }
        @Override public Bitmap create(int w, int h) { return Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888); }
        @Override public int copy(Bitmap from, Bitmap to) { return FramePublisher.copy(from, to); }
    };

    /** The last finished picture, or null if none was taken yet. */
    public Bitmap shown() {
        return ring.shown();
    }
}
