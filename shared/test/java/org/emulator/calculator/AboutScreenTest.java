package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.List;

import org.junit.Test;

/** The About screen: one text for the app, the same in every calculator. */
public class AboutScreenTest {
    private static final List<String> COMPONENTS = Arrays.asList(
            "# name\tversion\tsource",
            "Emu28+\t1.40.0.0-preview5\tcore a5b44537b",
            "Emu48+\t1.68.1.0-preview7\tcore e68e18e68");
    private static final String[] CREDITS = {"Emu28+ for Android\nCredits 28", null, "Emu48+ for Android\r\nCredits 48", "Emu71+ for Android\nCredits 71"};

    @Test
    public void namesTheAppAndEveryComponent() {
        String text = AboutText.build("0.2", COMPONENTS, CREDITS, "");
        assertTrue(text.startsWith("Emu+ version 0.2\n"));
        assertTrue(text.contains("  Emu28+  1.40.0.0-preview5  (core a5b44537b)\n"));
        assertTrue(text.contains("  Emu48+  1.68.1.0-preview7  (core e68e18e68)\n"));
        assertTrue("a comment line is not a component", !text.contains("# name"));
    }

    @Test
    public void everyCalculatorKeepsItsCredits() {
        String text = AboutText.build("0.2", COMPONENTS, CREDITS, "f48");
        for (String credit : new String[]{"Credits 28", "Credits 48", "Credits 71"}) assertTrue(credit, text.contains(credit));
        assertTrue("a missing credits file is skipped, the rest stays", !text.contains("Emu42+ for Android"));
        assertTrue("line breaks are unified", !text.contains("\r"));
    }

    @Test
    public void theOpenCalculatorComesFirst() {
        String text = AboutText.build("0.2", COMPONENTS, CREDITS, "f48");
        assertTrue(text.indexOf("Credits 48") < text.indexOf("Credits 28"));
        assertTrue(text.indexOf("Credits 28") < text.indexOf("Credits 71"));
        String none = AboutText.build("0.2", COMPONENTS, CREDITS, "");
        assertTrue(none.indexOf("Credits 28") < none.indexOf("Credits 48"));
    }

    @Test
    public void everyFamilyHasItsCreditsFileAndItNamesItself() throws IOException {
        // Gradle runs JVM unit tests with the module directory (shared/) as working directory.
        for (String[] calculator : AboutText.CALCULATORS) {
            File file = new File("../" + calculator[0] + "/app/src/main/assets/" + AboutText.creditsAsset(calculator[0]));
            String text = new String(Files.readAllBytes(file.toPath()), StandardCharsets.UTF_8);
            assertTrue(file.getPath(), text.lines().findFirst().orElse("").equals(calculator[1] + " for Android"));
        }
        assertEquals("about-f48.txt", AboutText.creditsAsset("f48"));
    }

    @Test
    public void theComponentsFileNamesTheFourCores() throws IOException {
        String text = new String(Files.readAllBytes(new File("../app/src/main/assets/components.tsv").toPath()), StandardCharsets.UTF_8);
        for (String[] calculator : AboutText.CALCULATORS) assertTrue(calculator[1], text.contains(calculator[1] + "\t"));
        assertTrue(text.contains("Face renderer\tNonpareil+ "));
    }
}
