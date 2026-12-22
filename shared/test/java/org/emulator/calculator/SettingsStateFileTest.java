package org.emulator.calculator;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;

import org.junit.Test;

/**
 * The settings block appended to a state file: [JSON][len_hi][len_lo]["MYHP"].
 * It must round-trip, and a damaged or truncated tail is untrusted input that
 * must be ignored without throwing, because loadFromStateFile() runs in the
 * middle of opening a document.
 */
public class SettingsStateFileTest {
    private static final String MAGIC = "MYHP";
    private static final int CHUNK = 64 * 1024;
    private static final int MAX_JSON = CHUNK - 2 - MAGIC.length();

    /** The last 64 KB of a file, right-aligned in the buffer, as Settings.loadFromStateFile reads it. */
    private static byte[] tail(byte[] file) {
        byte[] buffer = new byte[CHUNK];
        int length = Math.min(file.length, CHUNK);
        System.arraycopy(file, file.length - length, buffer, CHUNK - length, length);
        return buffer;
    }

    /** A file of prefix, then the JSON, its two-byte length (which may lie) and the magic. */
    private static byte[] file(int prefix, String json, int declaredLength) {
        byte[] text = json.getBytes(StandardCharsets.UTF_8);
        byte[] file = new byte[prefix + text.length + 6];
        System.arraycopy(text, 0, file, prefix, text.length);
        file[prefix + text.length] = (byte) (declaredLength >> 8);
        file[prefix + text.length + 1] = (byte) declaredLength;
        System.arraycopy(MAGIC.getBytes(StandardCharsets.US_ASCII), 0, file, prefix + text.length + 2, 4);
        return file;
    }

    private static String read(byte[] file) {
        return Settings.extractStateFileJson(tail(file), Math.min(file.length, CHUNK), MAGIC);
    }

    @Test
    public void tailRoundTripsAtTheEndOfAFile() {
        String json = "{\"settings_kml_folder_embedded\":\"content://x/Café\"}";
        byte[] built = Settings.buildStateFileTail(json, MAGIC);
        assertArrayEquals(file(0, json, json.getBytes(StandardCharsets.UTF_8).length), built);
        byte[] state = new byte[200_000 + built.length];
        System.arraycopy(built, 0, state, 200_000, built.length);
        assertEquals(json, read(state));
        assertEquals("{}", read(Settings.buildStateFileTail("{}", MAGIC)));
    }

    @Test
    public void frameLimitCountsUtf8Bytes() {
        String largest = "x".repeat(MAX_JSON);
        byte[] frame = Settings.buildStateFileTail(largest, MAGIC);
        assertEquals(CHUNK, frame.length);
        assertEquals(largest, read(frame));
        assertNull(Settings.buildStateFileTail(largest + "x", MAGIC));
        assertNull(Settings.buildStateFileTail("é".repeat(MAX_JSON / 2 + 1), MAGIC));
    }

    @Test
    public void damagedTailsAreIgnoredNotThrown() {
        assertNull(read(file(200_000, "{}", 0xFFFF)));   // length beyond the buffer
        assertNull(read(file(10, "{}", 500)));           // length beyond the file
        byte[] noMagic = file(100, "{}", 2);
        noMagic[noMagic.length - 1] = 'X';
        assertNull(read(noMagic));
        assertNull(read(MAGIC.getBytes(StandardCharsets.US_ASCII)));   // too short for the trailer
        assertNull(Settings.extractStateFileJson(new byte[0], 0, MAGIC));
        assertNull(Settings.extractStateFileJson(null, 10, MAGIC));
    }

    @Test
    public void jsonCodecRoundTripsAndEscapes() {
        Map<String, Object> map = new HashMap<>();
        map.put("int", 42L);
        map.put("bool", Boolean.TRUE);
        map.put("float", 0.5d);
        map.put("path", "a\"b\\c");
        map.put("set", new HashSet<>(Arrays.asList("a", "b")));
        assertEquals(map, Settings.fromJSON(Settings.toJSON(map)));
    }

    @Test
    public void embeddedSettingsCannotOverrideApplicationKeys() {
        Map<String, Object> parsed = Settings.fromJSON(
                "{\"MRU\":[\"old\"],\"lastDocument\":\"old\",\"settings_kml_default\":\"old\","
                + "\"settings_kml_folder\":\"old\",\"settings_kml_folder_embedded\":\"chosen\"}");
        assertEquals(1, parsed.size());
        assertEquals("chosen", parsed.get("settings_kml_folder_embedded"));
    }

    @Test
    public void theSideOfTheSidePanelIsNotSavedWithACalculator() {
        // the side panel and its side are a layout of the window: one choice for every calculator
        Map<String, Object> parsed = Settings.fromJSON(
                "{\"settings_side_panel\":true,\"settings_side_panel_left\":true,\"settings_lcd_gaps\":true}");
        assertEquals(1, parsed.size());
        assertEquals(Boolean.TRUE, parsed.get("settings_lcd_gaps"));
    }

    @Test
    public void theBarsAndTheMenuButtonAreNotSavedWithACalculator() {
        // an older state file has them: its values are ignored
        Map<String, Object> parsed = Settings.fromJSON("{\"settings_hide_bar_status\":true,"
                + "\"settings_hide_bar_nav\":true,\"settings_hide_button_menu\":true,\"settings_lcd_gaps\":true}");
        assertEquals(1, parsed.size());
        assertEquals(Boolean.TRUE, parsed.get("settings_lcd_gaps"));
    }

    @Test
    public void invalidJsonYieldsEmptySettings() {
        assertTrue(Settings.fromJSON("{not json at all").isEmpty());
        // The old broken array format (["a":,"b":]) must not throw either.
        assertNotNull(Settings.fromJSON("[\"a\":,\"b\":]"));
    }
}
