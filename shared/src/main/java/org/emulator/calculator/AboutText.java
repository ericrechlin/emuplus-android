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

import java.util.List;

/**
 * The text of the About screen, the same for all four calculators: the version of the app, the version of
 * each component it is built from, then the credits of every calculator (the one that is open first).
 */
public final class AboutText {
    private AboutText() {}

    /** The calculators in the order the app lists them, with the id of their family. */
    public static final String[][] CALCULATORS = {
            {"f28", "Emu28+"}, {"f42", "Emu42+"}, {"f48", "Emu48+"}, {"f71", "Emu71+"}};

    /** The name of the asset with the credits of a family. */
    public static String creditsAsset(String family) {
        return "about-" + family + ".txt";
    }

    /**
     * @param appVersion the app's version name
     * @param components the lines of components.tsv: name, version and source, separated by tabs; '#' starts a comment
     * @param credits    the credits of each calculator, in the order of {@link #CALCULATORS}; null where missing
     * @param current    the family of the open calculator, or "" when none is
     */
    public static String build(String appVersion, List<String> components, String[] credits, String current) {
        StringBuilder text = new StringBuilder("Emu+ version ").append(appVersion).append("\n\nBuilt from\n");
        for (String line : components) {
            if (line.isEmpty() || line.startsWith("#")) continue;
            String[] f = line.split("\t");
            text.append("  ").append(f[0]);
            if (f.length > 1) text.append("  ").append(f[1]);
            if (f.length > 2) text.append("  (").append(f[2]).append(')');
            text.append('\n');
        }
        // The open calculator first, then the others in their usual order.
        for (int pass = 0; pass < 2; pass++) {
            for (int i = 0; i < CALCULATORS.length; i++) {
                boolean isCurrent = CALCULATORS[i][0].equals(current);
                if ((pass == 0) != isCurrent || credits[i] == null) continue;
                text.append("\n\n").append(credits[i].replace("\r\n", "\n").trim()).append('\n');
            }
        }
        return text.toString();
    }
}
