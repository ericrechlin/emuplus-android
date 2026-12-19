package org.emulator.calculator;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

import org.junit.Test;

/** The About text (assets/about-f71.txt) and the notices shipped with it. */
public class AboutTextTest {
    // Gradle runs JVM unit tests with the module directory as working directory.
    private static final File ASSETS = new File("src/main/assets");

    private static String read(String name) throws IOException {
        return new String(Files.readAllBytes(new File(ASSETS, name).toPath()), StandardCharsets.UTF_8);
    }

    @Test
    public void licenseAndNoticesAreShipped() throws IOException {
        String about = read("about-f71.txt");
        assertTrue(about.contains("GNU General\r\nPublic License, version 2"));
        assertArrayEquals(Files.readAllBytes(new File("../COPYING.TXT").toPath()),
                Files.readAllBytes(new File(ASSETS, "COPYING.txt").toPath()));
        // The ROM provenance is in ROMS-NOTICE.txt, which the About text names.
        assertTrue(about.contains("ROMS-NOTICE.txt"));
        assertTrue(read("ROMS-NOTICE.txt").contains("The ROM images are copyright by HP, and HP has allowed their distribution"));
        for (String name : new String[]{"COPYING.txt", "ROMS-NOTICE.txt",
                "calculators/README-TeX-Gyre-Heros.txt", "calculators/GUST-FONT-LICENSE.txt",
                "calculators/LPPL-1.3c.txt", "calculators/OFL-Inconsolata.txt",
                "calculators/OFL-JetBrainsMono.txt", "calculators/OFL-Cascadia.txt",
                "calculators/OFL-Terminus.txt", "calculators/LICENSE-Spleen.txt"})
            assertTrue("missing asset " + name, new File(ASSETS, name).isFile());
    }
}
