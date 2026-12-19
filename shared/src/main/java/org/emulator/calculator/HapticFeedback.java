// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.

package org.emulator.calculator;

/**
 * How long the phone vibrates for a key. The setting is {@code settings_haptic_feedback_duration}, in ms.
 *
 * <p>The default is 30 ms. It was 80 ms on the settings screen (and 25 ms for a calculator that had never
 * shown it), which is a long buzz for each key. A calculator that stored exactly 80 ms got it by opening the
 * settings screen, which stores the default it shows; nobody chooses it on purpose, so it becomes 30 ms once.
 * Any other value was chosen and stays.
 */
public final class HapticFeedback {
    private HapticFeedback() {}

    public static final String KEY = "settings_haptic_feedback_duration";
    public static final int DEFAULT_MS = 30;
    public static final int OLD_DEFAULT_MS = 80;
    private static final String MIGRATED = "settings_haptic_default_30";

    /** The value to store, or -1 when the stored value stays (none stored, chosen, or already migrated). */
    static int migrated(boolean hasValue, int value, boolean alreadyDone) {
        return !alreadyDone && hasValue && value == OLD_DEFAULT_MS ? DEFAULT_MS : -1;
    }

    /** Once per calculator's settings: the old default becomes the new one. */
    public static void migrate(Settings settings) {
        int value = migrated(settings.hasValue(KEY), settings.getInt(KEY, DEFAULT_MS), settings.getBoolean(MIGRATED, false));
        if (value >= 0) settings.putInt(KEY, value);
        settings.putBoolean(MIGRATED, true);
    }
}
