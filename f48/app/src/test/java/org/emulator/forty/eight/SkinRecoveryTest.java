package org.emulator.forty.eight;

import java.util.Arrays;
import org.junit.Test;
import static org.junit.Assert.*;

public class SkinRecoveryTest {
    private static MainActivity.KMLScriptItem skin(String name, String folder, String model) {
        MainActivity.KMLScriptItem item = new MainActivity.KMLScriptItem();
        item.filename = name;
        item.folder = folder;
        item.model = model;
        return item;
    }

    @Test public void changedFolderStillSelectsTheSavedFirmware() {
        var hp49 = skin("real49gp-adaptive.kml", "49/", "Q");
        var hp50 = skin("real50g-adaptive.kml", "50/", "Q");
        hp49.firmware = "rom-215.49g";
        hp50.firmware = "rom-210.49g";
        var recovery = new BundledSkins.Recovery();
        var items = Arrays.asList(hp49, hp50);
        // A failed custom candidate changes the current filename before the bundled lookup.
        var custom = skin("other.kml", "custom/", "Q");
        assertSame(custom, recovery.next(Arrays.asList(custom), 'Q', hp50.filename));
        assertSame(hp50, recovery.next(items, 'Q', custom.filename));
        assertNull(recovery.next(items, 'Q', hp50.filename));
        assertNull(new BundledSkins.Recovery().next(items, 'Q', "unknown.kml"));
    }

    @Test public void failedCandidatesAreExhaustedWithinOneOpen() {
        var first = skin("first.kml", "custom/", "G");
        var second = skin("second.kml", "custom/", "G");
        var items = Arrays.asList(skin("missing.kml", "custom/", "S"), first, second);
        var recovery = new BundledSkins.Recovery();
        assertSame(first, recovery.next(items, 'G', "missing.kml"));
        assertSame(second, recovery.next(items, 'G', first.filename));
        assertNull(recovery.next(items, 'G', second.filename));
        assertSame(first, new BundledSkins.Recovery().next(items, 'G', "missing.kml"));
    }
}
