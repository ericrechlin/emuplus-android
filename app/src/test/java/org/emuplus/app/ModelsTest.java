package org.emuplus.app;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import java.io.BufferedReader;
import java.io.File;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.StringReader;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

import org.junit.Test;

/** The model list: one entry per calculator, on the first start and in New; the other versions are faceplates. */
public class ModelsTest {
    private static List<Models.Model> bundled() throws IOException {
        // Gradle runs JVM unit tests with the module directory (app/) as working directory.
        return Models.parse(new BufferedReader(new InputStreamReader(
                Files.newInputStream(new File("src/main/assets/models.tsv").toPath()), StandardCharsets.UTF_8)));
    }

    @Test
    public void theFirstStartListsTheMainVersionOfEachCalculator() throws IOException {
        List<Models.Model> all = bundled();
        List<Models.Model> main = Models.mainVersions(all);
        assertEquals(37, all.size());
        assertEquals(27, main.size());
        for (Models.Model m : main)
            assertFalse(m.name, m.name.matches(".* (New Style|50th Anniversary|Recessed Bezel|International)"));
        Set<String> names = new HashSet<>();
        for (Models.Model m : main) names.add(m.name);
        assertTrue(names.contains("HP-10B"));
        assertTrue(names.contains("HP 39G"));
        assertTrue(names.contains("HP 50g"));
        assertTrue(names.contains("HP-71B"));
        assertFalse(names.contains("HP-10B New Style"));
    }

    @Test
    public void everyVersionStaysInTheFullListOfNew() throws IOException {
        List<Models.Model> all = bundled();
        int variants = 0;
        Set<String> names = new HashSet<>();
        for (Models.Model m : all) {
            names.add(m.name);
            if (m.variant) variants++;
        }
        assertEquals(10, variants);
        for (String version : new String[]{"HP-10B New Style", "HP-14B 50th Anniversary", "HP 19BII International",
                "HP-22S Recessed Bezel", "HP-32S Recessed Bezel", "HP-42S Recessed Bezel"})
            assertTrue(version, names.contains(version));
    }

    @Test
    public void theHp28sAreTheFirstGraphingCalculators() throws IOException {
        List<String> graphing = new java.util.ArrayList<>();
        Set<String> closed = new HashSet<>();
        String group = null;
        for (Models.Model m : bundled()) {
            if (!m.group.equals(group)) {
                assertTrue("one heading for " + m.group, closed.add(m.group));
                group = m.group;
            }
            if (group.equals("Graphing")) graphing.add(m.name);
        }
        assertEquals(java.util.Arrays.asList("HP-28C", "HP-28S", "HP 38G"), graphing.subList(0, 3));
    }

    @Test
    public void everyVersionHasItsMainVersionInTheSameGroupAndFamily() throws IOException {
        List<Models.Model> all = bundled();
        for (Models.Model v : all) {
            if (!v.variant) continue;
            String base = v.name.replaceAll(" (New Style|50th Anniversary|Recessed Bezel|International)$", "");
            boolean found = false;
            for (Models.Model m : all) if (!m.variant && m.name.equals(base) && m.group.equals(v.group) && m.family == v.family) found = true;
            assertTrue(v.name + " needs " + base, found);
        }
    }

    @Test
    public void everyModelNamesItsLogicAndProgrammability() throws IOException {
        for (Models.Model m : bundled()) {
            assertFalse(m.name, m.description.isEmpty());
            assertFalse(m.name, m.description.matches(".*(Graphing|Scientific|Business|Financial).*"));
            assertFalse(m.name, m.name.matches(".*(Graphing|Scientific|Business).*"));
            assertTrue(m.name + ": " + m.description,
                    m.description.matches("(Algebraic|RPN/Algebraic|RPN|RPL|BASIC)( Programmable)?"));
        }
    }

    @Test
    public void theDescriptionsFollowHpsOwnLogicOfEachModel() throws IOException {
        java.util.Map<String, String> byName = new java.util.HashMap<>();
        for (Models.Model m : bundled()) byName.put(m.name, m.description);
        assertEquals("Algebraic", byName.get("HP-10B"));
        assertEquals("RPN/Algebraic", byName.get("HP 17BII"));
        assertEquals("Algebraic Programmable", byName.get("HP-20S"));
        assertEquals("RPN Programmable", byName.get("HP-42S"));
        assertEquals("RPL Programmable", byName.get("HP 50g"));
        assertEquals("BASIC Programmable", byName.get("HP-71B"));
        // a version of a calculator is described like the calculator
        assertEquals(byName.get("HP-42S"), byName.get("HP-42S Recessed Bezel"));
    }

    @Test
    public void theDescriptionComesBeforeTheVariantMarker() throws IOException {
        List<Models.Model> models = Models.parse(new BufferedReader(new StringReader(
                "Scientific\tHP-42S\tf42\ta.kml\tRPN Programmable\nScientific\tHP-42S Recessed Bezel\tf42\tb.kml\tRPN Programmable\tvariant\n")));
        assertEquals("RPN Programmable", models.get(0).description);
        assertFalse(models.get(0).variant);
        assertEquals("RPN Programmable", models.get(1).description);
        assertTrue(models.get(1).variant);
    }

    @Test
    public void aLineWithoutTheMarkerIsAMainVersion() throws IOException {
        List<Models.Model> models = Models.parse(new BufferedReader(new StringReader(
                "# comment\nFinancial\tHP-10B\tf42\ta.kml\nFinancial\tHP-10B New Style\tf42\tb.kml\tvariant\n\nbad\tline\n")));
        assertEquals(2, models.size());
        assertFalse(models.get(0).variant);
        assertTrue(models.get(1).variant);
        assertEquals(1, Models.mainVersions(models).size());
    }
}
