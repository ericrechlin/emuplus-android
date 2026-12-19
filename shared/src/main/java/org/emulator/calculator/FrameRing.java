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

/**
 * The three copies FramePublisher rotates through, without anything of Android in it so a host test can
 * run it. A copy that has not the size of the calculator's picture is never kept: when the calculator is
 * resized, whatever the ring holds is dropped, also when no copy was shown yet (it was resized twice
 * before the first copy could be taken, which left the view without a picture for good).
 */
final class FrameRing<T> {
    static final int COPIES = 3;

    interface Pictures<T> {
        int width(T picture);
        int height(T picture);
        T create(int width, int height);
        /** 1 when {@code to} now holds a finished copy of {@code from}; anything else: no copy was taken. */
        int copy(T from, T to);
    }

    private final Object[] ring = new Object[COPIES];
    private int at = -1;
    private T shown;
    int lastAnswer = 99;

    @SuppressWarnings("unchecked")
    boolean publish(T source, Pictures<T> pictures) {
        int w = pictures.width(source), h = pictures.height(source);
        for (int i = 0; i < COPIES; i++) {
            T copy = (T) ring[i];
            if (copy != null && (pictures.width(copy) != w || pictures.height(copy) != h)) {
                for (int j = 0; j < COPIES; j++) ring[j] = null;
                shown = null;
                at = -1;
                break;
            }
        }
        int next = (at + 1) % COPIES;
        if (ring[next] == null) ring[next] = pictures.create(w, h);
        lastAnswer = pictures.copy(source, (T) ring[next]);
        if (lastAnswer != 1) return false;
        at = next;
        shown = (T) ring[next];
        return true;
    }

    T shown() {
        return shown;
    }
}
