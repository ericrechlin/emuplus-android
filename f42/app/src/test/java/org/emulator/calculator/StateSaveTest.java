package org.emulator.calculator;

import org.junit.Test;

import static org.junit.Assert.*;

public class StateSaveTest {
    private final StringBuilder calls = new StringBuilder();

    private StateSave finish(int result, boolean withSettings) {
        return StateSave.finish(result, withSettings, () -> calls.append("noted "), () -> calls.append("saved "));
    }

    @Test public void failedSaveChangesNothing() {
        assertEquals(StateSave.STATE_FAILED, finish(0, true));
        assertEquals(StateSave.STATE_FAILED, finish(0, false));
        assertEquals("", calls.toString());
    }

    /** The document holds the calculator, so the next start must open it; but New or Open does not go on. */
    @Test public void saveWithoutSettingsIsNoted() {
        assertEquals(StateSave.SETTINGS_FAILED, finish(1, false));
        assertEquals("noted ", calls.toString());
    }

    @Test public void continueOnceAfterTheSave() {
        assertEquals(StateSave.SAVED, finish(1, true));
        assertEquals("noted saved ", calls.toString());
    }
}
