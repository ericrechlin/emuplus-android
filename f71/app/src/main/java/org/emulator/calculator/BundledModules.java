// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.

package org.emulator.calculator;

import java.util.Arrays;
import java.util.Collections;
import java.util.List;

/**
 * HP-71B plug-in modules known by name, with where each image comes from.
 * Port Settings offers those whose files are in assets/calculators
 * (tools/bundled-assets.json, doc/bundled-roms.md); one choice adds every part of a module
 * to the port, set up as the Emu71 manual (9.1.2.7-9.1.2.11) says.
 * The names and the list are those of emu-web's Ports dialog.
 */
public final class BundledModules {
    // Port configuration module types (PORTCFG.C)
    public static final int TYPE_ROM = 2;
    public static final int TYPE_HRD = 3;
    public static final int TYPE_HPIL = 4;

    public static final String ROM71 = "hpcalc.org (rom71.zip)";
    public static final String COMPENDIUM = "Sylvain Côté's HP-71 Compendium";
    public static final String JF_GARNIER = "J-F Garnier's site (jeffcalc.hp41.eu)";

    /** One part of a module: a file with its type, number of chips and base address. */
    public static final class Part {
        public final int type;
        public final String file;
        public final int chips;
        public final int base;

        Part(int type, String file, int chips, int base) {
            this.type = type;
            this.file = file;
            this.chips = chips;
            this.base = base;
        }
    }

    /** Editor operations on the tail of a single port. A failed append leaves no pending part. */
    public interface Port {
        boolean append(Part part);
        void removeLast();
    }

    /** A module: its name, its source and its parts, in the order they go into the port. */
    public static final class Module {
        public final String name;
        public final String source;
        public final List<Part> parts;

        Module(String name, String source, Part... parts) {
            this.name = name;
            this.source = source;
            this.parts = Collections.unmodifiableList(Arrays.asList(parts));
        }

        public boolean install(Port port) {
            for (int i = 0; i < parts.size(); i++) {
                if (!port.append(parts.get(i))) {
                    for (int added = 0; added < i; added++) port.removeLast();
                    return false;
                }
            }
            return true;
        }
    }

    private static Part rom(String file, int chips) { return new Part(TYPE_ROM, file, chips, 0x00000); }
    private static Part hrd(String file, int chips) { return new Part(TYPE_HRD, file, chips, 0xE0000); }

    /** Sorted as in emu-web: HP modules by part number, then the third-party ones. */
    public static final List<Module> ALL = Collections.unmodifiableList(Arrays.asList(
            // A hard-wired replacement of the system ROM, in Port 1 only (MOPS.C):
            // it shows HP's SELECT TEST menu; with Port 1 emptied, ON brings the HP-71B back.
            new Module("HP 5061-7246 Diagnostic ROM", COMPENDIUM,
                    new Part(TYPE_HRD, "HP-5061-7246_DIAGNOSTIC_ROM.BIN", 4, 0x00000)),
            new Module("HP 5953-5622 Demonstration ROM", COMPENDIUM, rom("HP-5953-5622_DEMONSTRATION_ROM.BIN", 1)),
            new Module("HP 82401A HP-IL Interface", ROM71, new Part(TYPE_HPIL, "Hpilrom.bin", 1, 0x00000)),
            new Module("HP 82441A FORTH/Assembler ROM", ROM71, rom("FORTHROM.BIN", 1), hrd("HRDFORTH.BIN", 2)),
            new Module("HP 82479A Data Acquisition Pac", COMPENDIUM, rom("HP-82479A_DATA-ACQUISITION_ROM.BIN", 4)),
            new Module("HP 82480A Math Pac", ROM71, rom("MATHROM.BIN", 2)),
            new Module("HP 82481A Circuit Analysis Pac", COMPENDIUM, rom("HP-82481A_AC-CIRCUIT_ROM.BIN", 1)),
            new Module("HP 82482A Finance Pac", COMPENDIUM, rom("HP-82482A_FINANCE_ROM.BIN", 1)),
            new Module("HP 82483A Surveying Pac", COMPENDIUM, rom("HP-82483A_SURVEYING_ROM.BIN", 1)),
            new Module("HP 82484A Curve Fitting Pac", COMPENDIUM, rom("HP-82484A_CURVE-FITTING_ROM.BIN", 2)),
            new Module("HP 82485A Text Editor", COMPENDIUM, rom("HP-82485A_TEXT-EDITOR_ROM.BIN", 1)),
            new Module("HP 82488A Data Communications Pac", COMPENDIUM, rom("HP-82488A_DATA-COMMUNICATIONS_ROM.BIN", 1)),
            new Module("HP 82489A AMPI Statistics Library", COMPENDIUM, rom("HP-82489A_AMPI-STATISTICS_ROM.BIN", 2)),
            new Module("HP 82490A HP-41 Translator Pac", COMPENDIUM,
                    rom("HP-82490A_HP-41-TRANSLATOR_ROM.BIN", 1), hrd("HP-82490A_HP-41-TRANSLATOR_HRD.BIN", 2)),
            new Module("CMT Tools", COMPENDIUM, rom("CMT_CMTTOOLS_ROM.BIN", 2)),
            new Module("Zengrange Zenwand", COMPENDIUM, rom("ZENGRANGE_ZENWAND-71_ROM.BIN", 1)),
            new Module("JPC ROM Version F", JF_GARNIER, rom("JPCF05.BIN", 2)),
            new Module("Joe Horn's Symbolix ROM", JF_GARNIER, rom("SYMBOLIX.BIN", 2)),
            new Module("Scott Adams's Pirate Adventure ROM", JF_GARNIER, rom("PIRATE.BIN", 2))));

    private BundledModules() {}

    /** The one port a module works in, or -1 for any port. */
    public static int onlyPort(Module module) {
        Part first = module.parts.get(0);
        return first.type == TYPE_HRD && first.base == 0x00000 ? 1 : -1;
    }

    /** The name of the bundled module a file (a bundled asset name) belongs to, or null. */
    public static String nameOfFile(String assetName) {
        if (assetName == null)
            return null;
        for (Module module : ALL)
            for (Part part : module.parts)
                if (part.file.equals(assetName))
                    return module.name;
        return null;
    }

    /** The modules whose every part is among the bundled asset names. */
    public static List<Module> available(List<String> assetNames) {
        java.util.ArrayList<Module> modules = new java.util.ArrayList<>();
        for (Module module : ALL) {
            boolean all = true;
            for (Part part : module.parts)
                all &= assetNames != null && assetNames.contains(part.file);
            if (all)
                modules.add(module);
        }
        return modules;
    }
}
