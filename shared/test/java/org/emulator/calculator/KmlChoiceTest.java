package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Map;
import java.util.TreeMap;
import java.util.TreeSet;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

import org.junit.Assume;
import org.junit.Test;

/** View > Change KML Script lists the scripts of the open calculator and no others. */
public class KmlChoiceTest {
    /** The two tests that read the bundled scripts belong to the app that holds the four families (f28 to f71); an app of one family has none of them. */
    private static void needTheFamilies() {
        Assume.assumeTrue(new File("../f28/app/src/main/assets/calculators").isDirectory());
    }

    /** The calculators of a family and the scripts of each, read from the titles of the bundled KML files. */
    private static Map<String, Integer> calculators(String family) throws IOException {
        Map<String, Integer> found = new TreeMap<>();
        // Gradle runs JVM unit tests with the module directory (shared/) as working directory.
        File[] files = new File("../" + family + "/app/src/main/assets/calculators").listFiles((d, n) -> n.endsWith(".kml"));
        assertTrue(family, files != null && files.length > 0);
        Pattern title = Pattern.compile("^\\s*Title\\s+\"([^\"]*)\"", Pattern.MULTILINE);
        for (File file : files) {
            Matcher m = title.matcher(new String(Files.readAllBytes(file.toPath()), StandardCharsets.UTF_8));
            if (m.find()) found.merge(KmlChoice.calculatorOf(m.group(1)), 1, Integer::sum);
        }
        return found;
    }

    @Test
    public void aCalculatorAndItsVersionsAndLayoutsBelongTogether() {
        String base = "Eric's Real HP-10B, Adaptive";
        assertTrue(KmlChoice.sameCalculator(base, "Eric's Real HP-10B, Adaptive Landscape (Compact)"));
        assertTrue(KmlChoice.sameCalculator(base, "Eric's Real HP-10B New Style, Adaptive"));
        assertTrue(KmlChoice.sameCalculator("Eric's Real HP-32S 50th Anniversary, Adaptive", "Eric's Real HP-32S Recessed Bezel, Adaptive"));
        assertTrue(KmlChoice.sameCalculator("Eric's Real HP 19BII, Adaptive", "Eric's Real HP 19BII International, Adaptive"));
        assertTrue(KmlChoice.sameCalculator(base, "Eric's Real HP-10B Photo"));
    }

    @Test
    public void theTitlesOfThePickerAreReadTheSameWay() {
        assertEquals("HP-28C", KmlChoice.calculatorOf("Adaptive · HP-28C (Compact)"));
        assertEquals("HP-28C", KmlChoice.calculatorOf("Photo · HP-28C (XL)"));
        assertEquals("HP 38G", KmlChoice.calculatorOf("Adaptive · HP 38G, Adaptive (Compact)"));
        assertEquals("HP-10B", KmlChoice.calculatorOf("Adaptive · Eric's Real HP-10B New Style, Adaptive Landscape (Compact)"));
        assertEquals("HP-71B", KmlChoice.calculatorOf("Photo · Eric's Real HP-71B, Photo"));
        assertTrue(KmlChoice.sameCalculator("Adaptive · HP-28C", "Adaptive · HP-28C (Compact)"));
        assertFalse(KmlChoice.sameCalculator("Adaptive · HP 39G, Adaptive", "Adaptive · HP 40G, Adaptive"));
    }

    @Test
    public void anotherCalculatorIsNotOffered() {
        // the HP 39G, 39g+, 39gs, 40G and 40gs share a model letter, as do the 49g+ and the 50g
        assertFalse(KmlChoice.sameCalculator("Eric's Real HP 39G, Adaptive", "Eric's Real HP 40G, Adaptive"));
        assertFalse(KmlChoice.sameCalculator("Eric's Real HP 39G, Adaptive", "Eric's Real HP 39g+, Adaptive"));
        assertFalse(KmlChoice.sameCalculator("Eric's Real HP 49g+, Adaptive", "Eric's Real HP 50g, Adaptive"));
        assertFalse(KmlChoice.sameCalculator("Eric's Real HP-10B, Adaptive", "Eric's Real HP-14B, Adaptive"));
    }

    @Test
    public void aScriptWhoseCalculatorIsUnknownFallsBackToTheModelLetter() {
        assertTrue(KmlChoice.sameCalculator(null, "Eric's Real HP-14B, Adaptive"));
        assertTrue(KmlChoice.sameCalculator("", "anything"));
    }

    @Test
    public void everyBundledCalculatorIsTold() throws IOException {
        needTheFamilies();
        assertEquals("{HP-28C=2}", calculators("f28").toString());
        assertEquals(13, calculators("f42").size());
        assertEquals("[HP 38G, HP 39G, HP 39g+, HP 39gs, HP 40G, HP 40gs, HP 48GX, HP 48SX, HP 48gII, HP 49G, HP 49g+, HP 50g]",
                calculators("f48").keySet().toString());
        assertEquals("{HP-71B=9}", calculators("f71").toString());
    }

    @Test
    public void everyCalculatorOfTheFirstStartListHasScripts() throws IOException {
        needTheFamilies();
        // models.tsv: group, name, family, script, logic, "variant" for a version of another model
        String tsv = new String(Files.readAllBytes(new File("../app/src/main/assets/models.tsv").toPath()), StandardCharsets.UTF_8);
        TreeSet<String> main = new TreeSet<>();
        for (String line : tsv.split("\n")) {
            if (line.isEmpty() || line.startsWith("#")) continue;
            String[] f = line.split("\t");
            boolean variant = f.length >= 5 && f[f.length - 1].equals("variant");
            String calculator = KmlChoice.calculatorOf(f[1]);
            assertTrue(f[1], calculators(f[2]).containsKey(calculator));
            if (!variant) assertTrue("one main version per calculator: " + f[1], main.add(calculator));
        }
        for (String family : new String[]{"f28", "f42", "f48", "f71"})
            for (String calculator : calculators(family).keySet())
                assertTrue(calculator + " has a main version", main.contains(calculator));
    }
}
