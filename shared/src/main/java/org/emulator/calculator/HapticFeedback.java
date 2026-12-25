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

/** How long the phone vibrates for a key, in ms: the setting and its default. */
public final class HapticFeedback {
    private HapticFeedback() {}

    public static final String KEY = "settings_haptic_feedback_duration";
    public static final int DEFAULT_MS = 30;
}
