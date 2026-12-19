package org.emuplus.app;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import org.emulator.calculator.KmlChoice;
import org.junit.Test;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.Paths;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * The versions of a calculator (New Style, 50th Anniversary, Recessed Bezel, International) are not in the model
 * list; they must be reachable from the open calculator with View > Change KML Script. The picker offers a
 * script when the core accepts its model letter (the second column of catalog.tsv) and KmlChoice accepts its title.
 */
public class VariantsTest {
    private static final String CATALOG = "../f42/app/src/main/assets/catalog.tsv";

    private static Path find(String relative) {
        // gradle runs the tests in the module folder; the project folder is the one above it
        Path p = Paths.get(relative);
        return Files.exists(p) ? p : Paths.get("app").resolve(relative);
    }

    private static Map<String, String[]> catalog() throws IOException {
        Map<String, String[]> byFile = new HashMap<>();
        for (String line : Files.readAllLines(find(CATALOG), StandardCharsets.UTF_8)) {
            String[] f = line.split("\t");
            if (f.length >= 3 && !line.startsWith("#")) byFile.put(f[0], f);
        }
        return byFile;
    }

    @Test
    public void everyVersionIsOfferedByChangeKmlOfItsBaseCalculator() throws IOException {
        List<Models.Model> all = Models.parse(Files.newBufferedReader(
                Paths.get("src/main/assets/models.tsv"), StandardCharsets.UTF_8));
        Map<String, String[]> catalog = catalog();
        int checked = 0;
        for (Models.Model variant : all) {
            if (!variant.variant) continue;
            Models.Model base = null;
            for (Models.Model m : all)
                if (!m.variant && variant.name.startsWith(m.name + " ") && m.family == variant.family
                        && (base == null || m.name.length() > base.name.length())) base = m;
            assertTrue(variant.name + " has a base calculator", base != null);
            String[] v = catalog.get(variant.script), b = catalog.get(base.script);
            assertTrue(variant.script + " is in the catalog", v != null);
            assertTrue(base.script + " is in the catalog", b != null);
            assertEquals(variant.name + ": the core takes the model letter of " + base.name, b[1], v[1]);
            assertTrue(variant.name + " is offered on " + base.name, KmlChoice.sameCalculator(b[2], v[2]));
            assertTrue(base.name + " is offered on " + variant.name, KmlChoice.sameCalculator(v[2], b[2]));
            checked++;
        }
        assertEquals(10, checked);
    }

    @Test
    public void aCalculatorDoesNotOfferAnotherOnes() throws IOException {
        Map<String, String[]> catalog = catalog();
        String[] a = catalog.get("real10b-adaptive.kml"), b = catalog.get("real14b-adaptive.kml");
        assertTrue(!KmlChoice.sameCalculator(a[2], b[2]));
    }
}
