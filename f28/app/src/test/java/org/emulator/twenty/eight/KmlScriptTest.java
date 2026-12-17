package org.emulator.twenty.eight;

import java.io.StringReader;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;
import org.junit.Test;
import static org.junit.Assert.*;

public class KmlScriptTest {
    @Test public void onlyUsableModelsReachThePicker() throws Exception {
        for (String body : List.of("", "Model \"\"", "Model \"X\"", "Model \"P\"\nInclude \"bad.kml\"")) {
            // The last case includes itself. A cycle must not hang the picker.
            assertNull(body, KmlScript.read("bad.kml", "folder",
                    name -> new StringReader("Global\n" + body + "\nEnd\n")));
        }
        assertNull(KmlScript.read("truncated.kml", "folder",
                name -> new StringReader("Global\n Model \"P\"\n")));
        KmlScript script = KmlScript.read("18.kml", "folder",
                name -> new StringReader("Global\n  Model \"C\"\nEnd\n"));
        assertEquals("18.kml", script.title);
    }

    @Test public void adaptiveMetadataComesFromGlobalWithoutReadingTheBody() throws Exception {
        Path assets = Path.of("src/main/assets/calculators");
        for (String name : List.of(BundledSkins.DEFAULT, "real28c-adaptive-compact.kml")) {
            List<String> opened = new ArrayList<>();
            KmlScript script = KmlScript.read(name, "folder", file -> {
                opened.add(file);
                return Files.newBufferedReader(assets.resolve(file));
            });
            assertNotNull(name, script);
            assertEquals("P", script.model);
            assertNotEquals(name, script.title);
            assertEquals(List.of(name, "real28c-adaptive-global.kmi"), opened);
        }
    }

    @Test public void failedScriptsAreTriedOncePerFolderPerOpen() {
        KmlScript custom = new KmlScript("face.kml", "folder", "Custom", "P");
        KmlScript bundled = new KmlScript("face.kml", null, "Bundled", "P");
        List<KmlScript> scripts = List.of(new KmlScript("18.kml", "folder", "18C", "C"),
                custom, custom, bundled);
        KmlScript.Fallback choices = new KmlScript.Fallback(scripts, "missing.kml", "folder");
        assertSame(custom, choices.next('P'));
        assertSame(bundled, choices.next('P'));
        assertNull(choices.next('P'));

        // The embedded script already failed before the core asked for alternatives.
        choices = new KmlScript.Fallback(scripts, "face.kml", "folder");
        assertSame(bundled, choices.next('P'));
        assertNull(choices.next('P'));
    }
}
