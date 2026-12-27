// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import android.content.SharedPreferences;

import org.junit.Test;

import java.util.HashMap;
import java.util.Map;
import java.util.Set;

/** A setting that was taken away stays away when the app starts again. */
public class SettingsResetTest {

    /** A settings file in memory, with the part of the editor the settings use. */
    private static final class Memory implements SharedPreferences {
        final Map<String, Object> values = new HashMap<>();
        @Override public Map<String, ?> getAll() { return new HashMap<>(values); }
        @Override public String getString(String key, String def) { return values.containsKey(key) ? (String) values.get(key) : def; }
        @Override public Set<String> getStringSet(String key, Set<String> def) { return def; }
        @Override public int getInt(String key, int def) { return values.containsKey(key) ? (Integer) values.get(key) : def; }
        @Override public long getLong(String key, long def) { return def; }
        @Override public float getFloat(String key, float def) { return def; }
        @Override public boolean getBoolean(String key, boolean def) { return values.containsKey(key) ? (Boolean) values.get(key) : def; }
        @Override public boolean contains(String key) { return values.containsKey(key); }
        @Override public void registerOnSharedPreferenceChangeListener(OnSharedPreferenceChangeListener l) { }
        @Override public void unregisterOnSharedPreferenceChangeListener(OnSharedPreferenceChangeListener l) { }
        @Override public Editor edit() {
            return new Editor() {
                private Editor put(String key, Object value) {
                    if (value == null) values.remove(key); else values.put(key, value);
                    return this;
                }
                @Override public Editor putString(String key, String value) { return put(key, value); }
                @Override public Editor putStringSet(String key, Set<String> value) { return put(key, value); }
                @Override public Editor putInt(String key, int value) { return put(key, value); }
                @Override public Editor putLong(String key, long value) { return put(key, value); }
                @Override public Editor putFloat(String key, float value) { return put(key, value); }
                @Override public Editor putBoolean(String key, boolean value) { return put(key, value); }
                @Override public Editor remove(String key) { return put(key, null); }
                @Override public Editor clear() { values.clear(); return this; }
                @Override public boolean commit() { return true; }
                @Override public void apply() { }
            };
        }
    }

    @Test public void lcdBordersDefaultOffAndRespectSavedChoices() {
        String key = "settings_lcd_pixel_borders";
        Memory file = new Memory();
        Settings settings = new Settings(file);
        assertFalse(settings.showLcdPixelBorders());
        assertFalse(settings.hasValue(key));

        settings.putBoolean(key, true);
        settings.saveApplicationSettings();
        Settings next = new Settings(file);
        next.setIsDefaultSettings(false);
        assertTrue("use a saved common choice", next.showLcdPixelBorders());
        next.putBoolean(key, false);
        assertFalse("a document can override it", next.showLcdPixelBorders());
        next.clearEmbeddedStateSettings();
        assertTrue(next.showLcdPixelBorders());

        next.clearCommonDefaultSettings();
        assertFalse(next.showLcdPixelBorders());
        next.putBoolean(key, true);
        byte[] tail = next.stateFileTail();
        String json = Settings.embeddedJson(tail, tail.length);
        assertEquals(Boolean.TRUE, Settings.fromJSON(json).get(key));
        assertTrue("an explicit on survives the default", next.showLcdPixelBorders());
    }

    @Test public void resetToDefaultHoldsAfterTheNextStart() {
        Memory file = new Memory();
        Settings settings = new Settings(file);
        settings.putBoolean("settings_sound", false);
        settings.putInt("settings_haptic_feedback_duration", 80);
        settings.putString("lastDocument", "a state file");
        settings.saveApplicationSettings();
        assertFalse(new Settings(file).getBoolean("settings_sound", true));

        settings.clearCommonDefaultSettings();       // Settings, Reset to default
        settings.saveApplicationSettings();
        Settings next = new Settings(file);
        assertTrue("the default again", next.getBoolean("settings_sound", true));
        assertEquals(30, next.getInt("settings_haptic_feedback_duration", 30));
        assertEquals("what belongs to the app stays", "a state file", next.getString("lastDocument", null));
    }

    @Test public void aRemovedValueStaysRemoved() {
        Memory file = new Memory();
        Settings settings = new Settings(file);
        settings.putString("settings_orientation", "landscape");
        settings.putBoolean("settings_sound", false);
        settings.saveApplicationSettings();
        settings.removeValue("settings_orientation");
        settings.saveApplicationSettings();
        Settings next = new Settings(file);
        assertEquals("none", next.getString("settings_orientation", "none"));
        assertFalse("the others stay", next.getBoolean("settings_sound", true));
    }
}
