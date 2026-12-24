package org.emulator.calculator;

import org.junit.Test;

import static org.junit.Assert.*;

public class StateSaveTest {
    @Test public void failedSavesKeepTheDocumentOpen() {
        Runnable close = () -> fail("Closed a calculator after a failed save");
        assertEquals(StateSave.STATE_FAILED, StateSave.finish(0, true, close));
        assertEquals(StateSave.STATE_FAILED, StateSave.finish(0, false, close));
        assertEquals(StateSave.SETTINGS_FAILED, StateSave.finish(1, false, close));
    }

    @Test public void continueOnceAfterTheSave() {
        int[] calls = {0};
        assertEquals(StateSave.SAVED, StateSave.finish(1, true, () -> calls[0]++));
        assertEquals(1, calls[0]);
    }
}
