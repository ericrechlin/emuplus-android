// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.forty.eight;

import android.os.Bundle;
import androidx.preference.PreferenceDataStore;
import org.emulator.calculator.Settings;
import java.util.HashSet;

/** These five values travel together. Home must save the mounted cards while the user
 * is picking a file, editing the switches or considering the restart warning. */
final class CardSettings extends PreferenceDataStore {
    static final String FILE = "settings_port2load";
    private static final String[] SWITCHES = {
            "settings_port1en", "settings_port1wr", "settings_port2en", "settings_port2wr"
    };
    private final Bundle values = new Bundle();
    private final HashSet<String> local = new HashSet<>();

    CardSettings(Settings settings) {
        for (String key : SWITCHES) {
            values.putBoolean(key, settings.getBoolean(key, false));
            if (settings.hasValue(key)) local.add(key);
        }
        values.putString(FILE, settings.getString(FILE, ""));
        if (settings.hasValue(FILE)) local.add(FILE);
    }

    @Override public boolean getBoolean(String key, boolean fallback) {
        return values.getBoolean(key, fallback);
    }

    @Override public void putBoolean(String key, boolean value) {
        values.putBoolean(key, value);
        local.add(key);
    }

    String file() { return values.getString(FILE, ""); }

    void choose(String file) {
        values.putString(FILE, file);
        local.add(FILE);
    }

    // -1 leaves this port alone. Bit 0 means plugged, bit 1 means writable.
    int change(Settings settings, int port) {
        String enabled = "settings_port" + port + "en", write = "settings_port" + port + "wr";
        boolean en = values.getBoolean(enabled), wr = values.getBoolean(write);
        if (en == settings.getBoolean(enabled, false) && wr == settings.getBoolean(write, false)
                && (port == 1 || file().equals(settings.getString(FILE, "")))) return -1;
        return (en ? 1 : 0) | (wr ? 2 : 0);
    }

    void store(Settings settings) {
        for (String key : SWITCHES) {
            if (local.contains(key)) settings.putBoolean(key, values.getBoolean(key));
            else settings.removeValue(key);
        }
        if (local.contains(FILE)) settings.putString(FILE, file());
        else settings.removeValue(FILE);
    }
}
