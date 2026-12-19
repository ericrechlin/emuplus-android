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

import static org.junit.Assert.assertEquals;

import org.junit.Test;

public class HapticFeedbackTest {
    @Test
    public void theDefaultIs30() {
        assertEquals(30, HapticFeedback.DEFAULT_MS);
    }

    @Test
    public void nothingStoredStaysUnstoredAndGets30AsTheDefault() {
        assertEquals(-1, HapticFeedback.migrated(false, HapticFeedback.DEFAULT_MS, false));
    }

    @Test
    public void theOldDefaultBecomes30Once() {
        assertEquals(30, HapticFeedback.migrated(true, 80, false));
        assertEquals(-1, HapticFeedback.migrated(true, 80, true));    // chosen again after the migration: it stays
    }

    @Test
    public void aValueTheUserChoseStays() {
        for (int ms : new int[]{0, 10, 25, 30, 79, 81, 120, 200})
            assertEquals("" + ms, -1, HapticFeedback.migrated(true, ms, false));
    }
}
