package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import android.content.res.AssetManager;

import androidx.test.platform.app.InstrumentationRegistry;

import java.io.InputStream;
import java.util.Arrays;
import java.util.List;

import org.junit.Test;

/** The APK under test carries the bundled HP-71B ROMs and skins (no device state needed). */
public class BundledAssetsTest {

    private static int length(AssetManager assets, String name) throws Exception {
        try (InputStream in = assets.open(BundledModuleRoms.ASSET_FOLDER + "/" + name)) {
            byte[] buffer = new byte[8192];
            int total = 0, n;
            while ((n = in.read(buffer)) > 0) total += n;
            return total;
        }
    }

    @Test
    public void bundledRomsAndSkinsArePresent() throws Exception {
        AssetManager assets = InstrumentationRegistry.getInstrumentation().getTargetContext().getAssets();
        List<String> names = Arrays.asList(assets.list(BundledModuleRoms.ASSET_FOLDER));
        assertTrue(names.containsAll(Arrays.asList("HP71B.ROM", "real71b-adaptive.kml", "real71b-adaptive-portrait.kml", "Keyb71b.kmi", "kbd-us.kmi")));
        List<String> modules = BundledModuleRoms.moduleNames(names.toArray(new String[0]));
        assertEquals(21, modules.size());          // the files of the 19 included modules
        assertEquals(19, BundledModules.available(modules).size());
        assertTrue(modules.containsAll(Arrays.asList("FORTHROM.BIN", "Hpilrom.bin", "HRDFORTH.BIN", "MATHROM.BIN",
                "JPCF05.BIN", "SYMBOLIX.BIN", "PIRATE.BIN", "HP-82490A_HP-41-TRANSLATOR_HRD.BIN")));
        assertEquals(65536, length(assets, "HP71B.ROM"));
        assertEquals(32768, length(assets, "MATHROM.BIN"));
        assertEquals(16384, length(assets, "Hpilrom.bin"));
    }
}
