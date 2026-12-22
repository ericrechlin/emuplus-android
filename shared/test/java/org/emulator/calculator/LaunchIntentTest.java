package org.emulator.calculator;

import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

/** A request to open a file or to make a new calculator is carried out once, not each time Android creates the activity again. */
public class LaunchIntentTest {
    private static final int LAUNCHED_FROM_HISTORY = 0x00100000, NEW_TASK = 0x10000000, CLEAR_TOP = 0x04000000;

    @Test public void theFirstStartCarriesOutItsRequest() {
        assertFalse(LaunchIntent.carriedOut(false, 0));
        assertFalse(LaunchIntent.carriedOut(false, NEW_TASK | CLEAR_TOP));
    }

    @Test public void anActivityCreatedAgainDoesNotRepeatIt() {
        // dark theme switched on, a keyboard connected, or the process stopped in the background
        assertTrue(LaunchIntent.carriedOut(true, 0));
        assertTrue(LaunchIntent.carriedOut(true, NEW_TASK | CLEAR_TOP));
    }

    @Test public void aStartFromTheRecentAppsDoesNotRepeatIt() {
        assertTrue(LaunchIntent.carriedOut(false, NEW_TASK | LAUNCHED_FROM_HISTORY));
    }
}
