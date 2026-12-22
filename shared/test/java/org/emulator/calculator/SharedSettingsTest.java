package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import android.content.SharedPreferences;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

import java.io.File;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Collections;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

/** The side panel settings are one value for every calculator of the app, each of which has its own settings file. */
public class SharedSettingsTest {
    @Rule public final TemporaryFolder folder = new TemporaryFolder();

    /** A settings file in memory. */
    private static final class Memory implements SharedPreferences {
        final Map<String, Object> values = new HashMap<>();
        Memory with(String key, Object value) { values.put(key, value); return this; }
        @Override public Map<String, ?> getAll() { return new HashMap<>(values); }
        @Override public String getString(String key, String def) { return values.containsKey(key) ? (String) values.get(key) : def; }
        @Override public Set<String> getStringSet(String key, Set<String> def) { return def; }
        @Override public int getInt(String key, int def) { return values.containsKey(key) ? (Integer) values.get(key) : def; }
        @Override public long getLong(String key, long def) { return def; }
        @Override public float getFloat(String key, float def) { return def; }
        @Override public boolean getBoolean(String key, boolean def) { return values.containsKey(key) ? (Boolean) values.get(key) : def; }
        @Override public boolean contains(String key) { return values.containsKey(key); }
        @Override public Editor edit() { throw new UnsupportedOperationException(); }
        @Override public void registerOnSharedPreferenceChangeListener(OnSharedPreferenceChangeListener l) { }
        @Override public void unregisterOnSharedPreferenceChangeListener(OnSharedPreferenceChangeListener l) { }
    }

    private Settings family(File shared, Memory own, Memory... others) {
        return new Settings(own, shared, new ArrayList<SharedPreferences>(Arrays.asList(others)));
    }

    @Test public void aValueSetInOneCalculatorIsSeenInAnother() throws Exception {
        File shared = new File(folder.getRoot(), "app-settings");
        Settings f28 = family(shared, new Memory());
        Settings f42 = family(shared, new Memory());
        assertFalse(f42.getBoolean("settings_side_panel", false));
        f28.putBoolean("settings_side_panel", true);
        assertTrue("the other calculator reads it when it asks", f42.getBoolean("settings_side_panel", false));
        assertTrue("and one that starts later", family(shared, new Memory()).getBoolean("settings_side_panel", false));
        f42.putBoolean("settings_side_panel_left", true);
        assertTrue(f28.getBoolean("settings_side_panel_left", false));
        assertTrue("the first value is still there", f28.getBoolean("settings_side_panel", false));
        f28.putBoolean("settings_side_panel", false);
        assertFalse(f42.getBoolean("settings_side_panel", true));
        assertTrue(f42.hasValue("settings_side_panel"));
    }

    @Test public void otherApplicationKeysStayWithTheirCalculator() throws Exception {
        File shared = new File(folder.getRoot(), "app-settings");
        Settings f28 = family(shared, new Memory());
        Settings f42 = family(shared, new Memory());
        f28.putString("lastDocument", "a state file");
        assertEquals("nothing", f42.getString("lastDocument", "nothing"));
    }

    @Test public void anExistingChoiceIsKept() throws Exception {
        File shared = new File(folder.getRoot(), "app-settings");
        // before, the side panel was on for the Emu42+ only, and its side was set for the Emu48+ only
        Memory f28 = new Memory(), f42 = new Memory().with("settings_side_panel", true);
        Memory f48 = new Memory().with("settings_side_panel_left", true).with("settings_side_panel", false), f71 = new Memory();
        Settings first = family(shared, f28, f42, f48, f71);
        assertTrue("on in any one: on", first.getBoolean("settings_side_panel", false));
        assertTrue(first.getBoolean("settings_side_panel_left", false));
        // every other calculator, whichever starts next, has the same
        assertTrue(family(shared, f48, f28, f42, f71).getBoolean("settings_side_panel", false));
        assertTrue(family(shared, f71, f28, f42, f48).getBoolean("settings_side_panel_left", false));
        // the choice is now made once: the old values are not read again
        f42.with("settings_side_panel", false);
        first.putBoolean("settings_side_panel", false);
        assertFalse(family(shared, f42, f28, f48, f71).getBoolean("settings_side_panel", true));
    }

    @Test public void offEverywhereStaysOff() throws Exception {
        File shared = new File(folder.getRoot(), "app-settings");
        Settings settings = family(shared, new Memory(), new Memory().with("settings_side_panel", false), new Memory());
        assertFalse(settings.getBoolean("settings_side_panel", false));
        assertFalse(settings.hasValue("settings_side_panel_left"));
        assertTrue("the default is kept for a key nobody set", settings.getBoolean("settings_side_panel_left", true));
    }

    @Test public void withoutAFileTheyAreOrdinaryApplicationKeys() {
        Settings alone = new Settings(new Memory(), null, Collections.<SharedPreferences>emptyList());
        alone.putBoolean("settings_side_panel", true);
        assertTrue(alone.getBoolean("settings_side_panel", false));
    }

    @Test public void theFileHoldsOnlyTheSharedKeys() throws Exception {
        File shared = new File(folder.getRoot(), "app-settings");
        Settings settings = family(shared, new Memory());
        settings.putBoolean("settings_side_panel", true);
        settings.putBoolean("settings_side_panel_left", true);
        List<String> lines = java.nio.file.Files.readAllLines(shared.toPath());
        assertEquals(Arrays.asList("settings_side_panel=true", "settings_side_panel_left=true"), lines);
        assertFalse("no half-written file is left", new File(folder.getRoot(), "app-settings.new").exists());
    }

    @Test public void theBarsAndTheMenuButtonAreOneChoiceForAllCalculators() throws Exception {
        File shared = new File(folder.getRoot(), "app-settings");
        Settings f28 = family(shared, new Memory()), f48 = family(shared, new Memory());
        f48.setIsDefaultSettings(false);                       // a calculator is open
        for (String key : new String[]{"settings_hide_bar_status", "settings_hide_bar_nav", "settings_hide_button_menu"}) {
            f48.putBoolean(key, true);
            assertTrue(key, f28.getBoolean(key, false));
            assertFalse(key, new String(f48.stateFileTail(), java.nio.charset.StandardCharsets.UTF_8).contains(key));
        }
    }

    /** The settings screen of every family shows each setting in the part where it is stored. */
    @Test public void theSettingsScreenHasEachKeyWhereItIsStored() throws Exception {
        for (String family : new String[]{"f28", "f42", "f48", "f71"}) {
            org.w3c.dom.Document screen = javax.xml.parsers.DocumentBuilderFactory.newInstance().newDocumentBuilder()
                    .parse(new File("../" + family + "/app/src/main/res/xml/" + family + "_pref_general.xml"));
            org.w3c.dom.NodeList all = screen.getElementsByTagName("*");
            int app = 0, state = 0;
            for (int i = 0; i < all.getLength(); i++) {
                org.w3c.dom.Element e = (org.w3c.dom.Element) all.item(i);
                String key = e.getAttribute("android:key");
                if (key.isEmpty() || key.startsWith("settings_part_")) continue;
                org.w3c.dom.Element part = e;
                while (!part.getAttribute("android:key").startsWith("settings_part_")) part = (org.w3c.dom.Element) part.getParentNode();
                boolean forAll = part.getAttribute("android:key").equals("settings_part_app");
                assertEquals(family + " " + key, Settings.SHARED_KEYS.contains(key), forAll);
                if (forAll) app++; else state++;
            }
            assertEquals(family, family.equals("f71") ? 3 : 5, app);
            assertTrue(family, state > 10);
        }
    }
}
