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

import java.util.regex.Pattern;

/**
 * Which faceplate scripts View > Change KML Script offers: those of the calculator that is open. A script
 * of another calculator is for another ROM or another keyboard and cannot be switched to; that is what New
 * is for. The versions of one calculator (New Style, Recessed Bezel, 50th Anniversary, International) and its
 * layouts (Adaptive, Landscape, Compact, Photo) belong together.
 *
 * <p>The core already refuses a script of another model letter; several calculators share a letter (the
 * HP 39G, 39g+, 39gs, 40G and 40gs; the 49g+ and 50g), so the calculator is read from the script's title.
 */
public final class KmlChoice {
    private KmlChoice() {}

    private static final Pattern VERSION = Pattern.compile(" (New Style|50th Anniversary|Recessed Bezel|International)$");
    private static final Pattern PHOTO = Pattern.compile(" Photo.*$");

    /**
     * The calculator a script title names: "Eric's Real HP-10B New Style, Adaptive Landscape" and the picker's
     * "Adaptive · HP-10B, Adaptive (Compact)" or "Photo · HP-28C (XL)" are all the calculator "HP-10B" or "HP-28C".
     */
    public static String calculatorOf(String title) {
        if (title == null) return "";
        String name = title.trim();
        int group = name.indexOf(" · ");            // the picker puts the kind of faceplate in front
        if (group >= 0) name = name.substring(group + 3).trim();
        if (name.startsWith("Eric's Real ")) name = name.substring("Eric's Real ".length());
        else if (name.startsWith("Real ")) name = name.substring("Real ".length());
        int comma = name.indexOf(',');
        if (comma >= 0) name = name.substring(0, comma);
        int layout = name.indexOf(" (");            // "(Compact)", "(XL)"
        if (layout >= 0) name = name.substring(0, layout);
        name = PHOTO.matcher(name.trim()).replaceFirst("");
        return VERSION.matcher(name).replaceFirst("").trim();
    }

    /**
     * Whether a script can be offered for the open calculator.
     *
     * @param currentTitle the title of the script of the open calculator; null or empty when it is not known
     *                     (a script from a folder of the user's own), where the model letter alone decides
     */
    public static boolean sameCalculator(String currentTitle, String title) {
        if (currentTitle == null || currentTitle.isEmpty()) return true;
        return calculatorOf(currentTitle).equals(calculatorOf(title));
    }

    /** The file name of a script path or URL ("content://.../real10b-adaptive.kml" gives "real10b-adaptive.kml"). */
    public static String fileName(String path) {
        if (path == null) return "";
        int slash = Math.max(path.lastIndexOf('/'), path.lastIndexOf('\\'));
        return slash >= 0 ? path.substring(slash + 1) : path;
    }
}
