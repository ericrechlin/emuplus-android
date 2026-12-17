package org.emulator.seventy.one;

import static org.junit.Assert.*;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.StringReader;

import org.junit.Test;

public class KMLScriptItemTest {
    private KMLScriptItem read(String text, String group) throws IOException {
        return KMLScriptItem.read(new BufferedReader(new StringReader(text)), "custom.kml",
                group == null ? "folder" : null, group);
    }

    @Test public void incompleteScriptsCannotBreakTheChooser() throws IOException {
        assertNull(read("Global\nTitle \"Name\"\nEnd", null));
        assertNull(read("Global\nModel \"\"\nEnd", null));
        assertNull(read("Global\nModel \"T\"\n", null));
        KMLScriptItem item = read("Global\n  Model \"T\" # Titan\nEnd", null);
        assertEquals("custom.kml", item.title);
        assertEquals("folder", item.folder);
        assertEquals('T', item.model);
    }

    @Test public void bundledFacesKeepTheirGroupAndModel() throws IOException {
        KMLScriptItem item = read("Global\n  Title \"Name\"\n  Include \"global.kmi\"\nEnd", "Adaptive");
        assertEquals("Adaptive · Name", item.title);
        assertEquals('T', item.model);
        assertNull(item.folder);
    }
}
