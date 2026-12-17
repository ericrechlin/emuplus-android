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
    private static final int COPIES = 3;

    private final Bitmap[] ring = new Bitmap[COPIES];
    private int at = -1;
    private Bitmap shown;

    /** 1 when {@code to} now holds a finished copy of {@code from}, 0 when the emulator was painting, -1 on a mismatch. */
    private static native int copy(Bitmap from, Bitmap to);

    /**
     * Takes a new finished copy of {@code source} if the emulator is not painting.
     *
     * @return true if the copy was taken, false if the emulator was painting (try again on the next frame)
     */
    public boolean publish(Bitmap source) {
        if (source == null || source.isRecycled()) return false;
        if (shown != null && (shown.getWidth() != source.getWidth() || shown.getHeight() != source.getHeight())) {
            for (int i = 0; i < COPIES; i++) ring[i] = null;
            shown = null;
            at = -1;
        }
        int next = (at + 1) % COPIES;
        if (ring[next] == null) ring[next] = Bitmap.createBitmap(source.getWidth(), source.getHeight(), Bitmap.Config.ARGB_8888);
        if (copy(source, ring[next]) != 1) return false;
        at = next;
        shown = ring[next];
        return true;
    }

    /** The last finished picture, or null if none was taken yet. */
    public Bitmap shown() {
        return shown;
    }
}
