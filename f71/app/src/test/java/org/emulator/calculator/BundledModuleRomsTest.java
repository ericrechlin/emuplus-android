package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;
import static org.junit.Assert.fail;

import java.util.Arrays;

import org.junit.Test;

/** Port Settings' choice of the module ROMs bundled in assets/calculators. */
public class BundledModuleRomsTest {

    // The actual installed asset names (tools/bundled-assets.json).
    private static final String[] BUNDLED = {
            "FORTHROM.BIN", "HP71B.ROM", "HRDFORTH.BIN", "Hpilrom.bin", "Keyb71b.kmi", "MATHROM.BIN",
            "REAL71BL.BMP", "REAL71BL.KML", "REAL71BM.BMP", "REAL71BM.KML",
            "kbd-fr.kmi", "kbd-gr.kmi", "kbd-uk.kmi", "kbd-us.kmi" };

    @Test
    public void offersExactlyTheFourModuleRoms() {
        assertEquals(Arrays.asList("FORTHROM.BIN", "Hpilrom.bin", "HRDFORTH.BIN", "MATHROM.BIN"),
                BundledModuleRoms.moduleNames(BUNDLED));
        assertTrue(BundledModuleRoms.moduleNames(new String[] { "HP71B.ROM", "REAL71BL.KML", "x/A.BIN", null }).isEmpty());
        assertTrue(BundledModuleRoms.moduleNames(null).isEmpty());
    }

    @Test
    public void pathsUseTheAssetFormAndRejectEverythingElse() {
        // win32-layer.c CreateFile(): an "assets/" prefix opens from the APK,
        // independent of the current KML folder.
        assertEquals("assets/calculators/MATHROM.BIN", BundledModuleRoms.pathFor("MATHROM.BIN"));
        assertEquals("MATHROM.BIN", BundledModuleRoms.bundledName("assets/calculators/MATHROM.BIN"));
        assertNull(BundledModuleRoms.bundledName("content://com.android.externalstorage.documents/document/primary%3AMATHROM.BIN"));
        assertNull(BundledModuleRoms.bundledName("MATHROM.BIN"));
        assertNull(BundledModuleRoms.bundledName("assets/calculators/sub/MATHROM.BIN"));
        assertNull(BundledModuleRoms.bundledName(null));
        try {
            BundledModuleRoms.pathFor("../MATHROM.BIN");
            fail("a path was accepted as a module name");
        } catch (IllegalArgumentException expected) {
        }
    }
}
