package org.emulator.forty.eight;

import org.junit.Test;
import static org.junit.Assert.*;

public class SdCardImportTest {
    @Test public void anotherCalculatorUsingTheSameFaceDoesNotReceiveTheImport() {
        String face = "real50g-adaptive.kml";
        var request = new MainActivity.SdCardImport(1, face);
        assertTrue(request.matches(1, face));
        assertFalse(request.matches(1, "real49gp-adaptive.kml"));
        assertFalse(request.matches(2, face));
    }
}
