// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.

package org.emulator.calculator;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.Locale;

/**
 * Module ROM images bundled in the APK next to the KML skins
 * (assets/calculators, see doc/bundled-roms.md). Port Settings stores a
 * bundled module as "assets/calculators/NAME"; the native win32 layer opens
 * names with the "assets/" prefix from the APK, whatever the current folder.
 */
public final class BundledModuleRoms {
    public static final String ASSET_FOLDER = "calculators";
    public static final String PATH_PREFIX = "assets/" + ASSET_FOLDER + "/";

    private BundledModuleRoms() {}

    /** Module ROMs among the bundled asset names: the *.bin files, sorted. */
    public static List<String> moduleNames(String[] assetNames) {
        List<String> names = new ArrayList<>();
        if (assetNames == null)
            return names;
        for (String name : assetNames)
            if (name != null && !name.contains("/") && name.toLowerCase(Locale.US).endsWith(".bin"))
                names.add(name);
        String[] sorted = names.toArray(new String[0]);
        Arrays.sort(sorted, String.CASE_INSENSITIVE_ORDER);
        return Arrays.asList(sorted);
    }

    /** The port configuration file name for a bundled module. */
    public static String pathFor(String moduleName) {
        if (moduleName == null || moduleName.isEmpty() || moduleName.contains("/"))
            throw new IllegalArgumentException("not a bundled module name: " + moduleName);
        return PATH_PREFIX + moduleName;
    }

    /** The module name if filename refers to a bundled module, else null. */
    public static String bundledName(String filename) {
        if (filename == null || !filename.startsWith(PATH_PREFIX))
            return null;
        String name = filename.substring(PATH_PREFIX.length());
        return name.isEmpty() || name.contains("/") ? null : name;
    }
}
