package org.emulator.forty.eight;

import java.io.ByteArrayInputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import org.junit.Test;
import static org.junit.Assert.*;

public class KmlMetadataTest {
    @Test public void customFolderReadsTheSameGlobalIncludesAsBundledSkins() throws Exception {
        Path root = Path.of("src/main/assets/calculators");
        KmlMetadata data = KmlMetadata.read("real50g-adaptive.kml",
                name -> Files.newInputStream(root.resolve(name)));
        assertEquals("Eric's Real HP 50g, Adaptive", data.title);
        assertEquals("Q", data.model);
        assertEquals("rom.49g", data.rom);
    }

    @Test public void incompleteOrCyclicScriptsDoNotEnterThePicker() throws Exception {
        String fields = "Title \"HP 50g\"\nModel \"Q\"\n";
        for (String script : new String[]{"Title \"Untitled\"\nEnd", "Model \"Q\"\nEnd",
                fields, fields + "Include \"face.kml\"\nEnd", fields + "Include \"missing.kmi\"\nEnd"}) {
            byte[] bytes = ("Global\n" + script).getBytes(StandardCharsets.UTF_8);
            assertNull(script, KmlMetadata.read("face.kml",
                    name -> name.equals("face.kml") ? new ByteArrayInputStream(bytes) : null));
        }
    }
}
