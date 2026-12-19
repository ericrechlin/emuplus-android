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

import static org.junit.Assert.*;

import org.junit.Test;

public class FrameRingTest {
    /** A picture is just its size here. */
    private static final class Pic {
        final int w, h;
        Pic(int w, int h) { this.w = w; this.h = h; }
    }

    private static final class Fake implements FrameRing.Pictures<Pic> {
        int answer = 1;
        int created;
        @Override public int width(Pic p) { return p.w; }
        @Override public int height(Pic p) { return p.h; }
        @Override public Pic create(int w, int h) { created++; return new Pic(w, h); }
        // like the native copy: refuses pictures of different sizes
        @Override public int copy(Pic from, Pic to) {
            if (from.w != to.w || from.h != to.h) return -2;
            return answer;
        }
    }

    @Test
    public void aCopyIsShownWhenTheEmulatorIsNotPainting() {
        FrameRing<Pic> ring = new FrameRing<>();
        Fake f = new Fake();
        assertTrue(ring.publish(new Pic(100, 200), f));
        assertEquals(100, ring.shown().w);
    }

    @Test
    public void whilePaintingNothingIsShownAndTheNextTryWorks() {
        FrameRing<Pic> ring = new FrameRing<>();
        Fake f = new Fake();
        f.answer = 0;
        assertFalse(ring.publish(new Pic(100, 200), f));
        assertNull(ring.shown());
        f.answer = 1;
        assertTrue(ring.publish(new Pic(100, 200), f));
        assertNotNull(ring.shown());
    }

    @Test
    public void aResizeDropsTheOldCopies() {
        FrameRing<Pic> ring = new FrameRing<>();
        Fake f = new Fake();
        assertTrue(ring.publish(new Pic(100, 200), f));
        assertTrue(ring.publish(new Pic(200, 100), f));
        assertEquals(200, ring.shown().w);
        assertEquals(100, ring.shown().h);
    }

    /** The bug: resized twice before a copy could be taken, the ring kept the first new size for good. */
    @Test
    public void resizedTwiceBeforeTheFirstCopyStillGetsAPicture() {
        FrameRing<Pic> ring = new FrameRing<>();
        Fake f = new Fake();
        assertTrue(ring.publish(new Pic(100, 200), f));      // shown
        f.answer = 0;
        assertFalse(ring.publish(new Pic(200, 100), f));     // resized, emulator painting: nothing shown
        assertNull(ring.shown());
        f.answer = 1;
        assertTrue(ring.publish(new Pic(300, 150), f));      // resized again
        assertEquals(300, ring.shown().w);
        for (int i = 0; i < 5; i++) assertTrue(ring.publish(new Pic(300, 150), f));
    }

    @Test
    public void everyCopyOfTheRingIsOfTheNewSizeAfterAResize() {
        FrameRing<Pic> ring = new FrameRing<>();
        Fake f = new Fake();
        for (int i = 0; i < 4; i++) assertTrue(ring.publish(new Pic(100, 200), f));
        for (int i = 0; i < 4; i++) {
            assertTrue(ring.publish(new Pic(50, 60), f));
            assertEquals(50, ring.shown().w);
        }
    }
}
