package org.emulator.forty.two;

import java.io.ByteArrayInputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import org.junit.Test;

import static org.junit.Assert.*;

public class KmlMetadataTest {
    @Test public void customScriptMatchesTheInstalledCatalog() throws IOException {
        Path assets = Path.of("src/main/assets");
        String name = "real42s-adaptive.kml";
        KMLScriptItem script = KMLScriptItem.read(name, "custom",
                file -> Files.newInputStream(assets.resolve("calculators").resolve(file)));
        assertTrue(Files.readAllLines(assets.resolve("catalog.tsv")).contains(
                name + "\t" + script.model + "\t" + script.title));
    }

    @Test public void untitledScriptAndCyclicIncludes() throws IOException {
        KMLScriptItem script = KMLScriptItem.read("test.kml", "custom", file -> {
            String text = file.equals("test.kml") ? "Global\n Include \"part.kmi\"\nEnd\nTitle \"Outside Global\"\n"
                    : " Include \"test.kml\"\n Model \"L\"\n";
            return new ByteArrayInputStream(text.getBytes(StandardCharsets.UTF_8));
        });
        assertEquals("test.kml", script.title);
        assertEquals("L", script.model);
    }
}
