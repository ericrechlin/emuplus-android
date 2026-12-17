package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

import org.junit.Test;

/** The included HP-71B modules of Port Settings: names, sources and parts. */
public class BundledModulesTest {

    @Test
    public void namesAreEricRechlinsInEmuWebOrderAndSourcesAreCredited() {
        List<String> names = new ArrayList<>();
        for (BundledModules.Module module : BundledModules.ALL)
            names.add(module.name);
        assertEquals(Arrays.asList(
                "HP 5061-7246 Diagnostic ROM", "HP 5953-5622 Demonstration ROM", "HP 82401A HP-IL Interface", "HP 82441A FORTH/Assembler ROM",
                "HP 82479A Data Acquisition Pac", "HP 82480A Math Pac", "HP 82481A Circuit Analysis Pac",
                "HP 82482A Finance Pac", "HP 82483A Surveying Pac", "HP 82484A Curve Fitting Pac",
                "HP 82485A Text Editor", "HP 82488A Data Communications Pac", "HP 82489A AMPI Statistics Library",
                "HP 82490A HP-41 Translator Pac", "CMT Tools", "Zengrange Zenwand", "JPC ROM Version F",
                "Joe Horn's Symbolix ROM", "Scott Adams's Pirate Adventure ROM"), names);
        // Each module credits its source.
        for (BundledModules.Module module : BundledModules.ALL) {
            String file = module.parts.get(0).file;
            String want = file.equals("JPCF05.BIN") || file.equals("SYMBOLIX.BIN") || file.equals("PIRATE.BIN")
                    ? BundledModules.JF_GARNIER
                    : Arrays.asList("FORTHROM.BIN", "Hpilrom.bin", "MATHROM.BIN").contains(file)
                    ? BundledModules.ROM71 : BundledModules.COMPENDIUM;
            assertEquals(module.name, want, module.source);
        }
        assertEquals("Sylvain Côté's HP-71 Compendium", BundledModules.COMPENDIUM);
    }

    @Test
    public void failedSecondPartLeavesExistingModulesAlone() {
        List<String> installed = new ArrayList<>(Arrays.asList("MATHROM.BIN"));
        BundledModules.Module forth = BundledModules.ALL.get(3);
        BundledModules.Port port = new BundledModules.Port() {
            @Override public boolean append(BundledModules.Part part) {
                return !part.file.equals("HRDFORTH.BIN") && installed.add(part.file);
            }
            @Override public void removeLast() { installed.remove(installed.size() - 1); }
        };
        org.junit.Assert.assertFalse(forth.install(port));
        assertEquals(Arrays.asList("MATHROM.BIN"), installed);
        assertTrue(BundledModules.ALL.get(13).install(port));
        assertEquals(3, installed.size());
    }

    @Test
    public void partsFollowTheEmu71ManualAndFilesNameTheirModule() {
        BundledModules.Module forth = BundledModules.ALL.get(3);
        assertEquals(2, forth.parts.size());
        assertEquals(BundledModules.TYPE_ROM, forth.parts.get(0).type);
        assertEquals(1, forth.parts.get(0).chips);
        assertEquals(BundledModules.TYPE_HRD, forth.parts.get(1).type);
        assertEquals("HRDFORTH.BIN", forth.parts.get(1).file);
        assertEquals(2, forth.parts.get(1).chips);
        assertEquals(0xE0000, forth.parts.get(1).base);
        BundledModules.Module hpil = BundledModules.ALL.get(2);
        assertEquals(BundledModules.TYPE_HPIL, hpil.parts.get(0).type);
        BundledModules.Module translator = BundledModules.ALL.get(13);
        assertEquals("HP-82490A_HP-41-TRANSLATOR_HRD.BIN", translator.parts.get(1).file);
        assertEquals(0xE0000, translator.parts.get(1).base);
        assertEquals(4, BundledModules.ALL.get(4).parts.get(0).chips);   // 64K Data Acquisition: 4 chips
        BundledModules.Module diagnostic = BundledModules.ALL.get(0);
        assertEquals(BundledModules.TYPE_HRD, diagnostic.parts.get(0).type);
        assertEquals(0x00000, diagnostic.parts.get(0).base);
        assertEquals(4, diagnostic.parts.get(0).chips);
        assertEquals(1, BundledModules.onlyPort(diagnostic));
        assertEquals(-1, BundledModules.onlyPort(forth));
        // Files name their module, and only a module with every part is available.
        assertEquals("HP 82480A Math Pac", BundledModules.nameOfFile("MATHROM.BIN"));
        assertEquals("HP 82441A FORTH/Assembler ROM", BundledModules.nameOfFile("HRDFORTH.BIN"));
        assertEquals("Scott Adams's Pirate Adventure ROM", BundledModules.nameOfFile("PIRATE.BIN"));
        assertNull(BundledModules.nameOfFile("HP71B.ROM"));
        assertNull(BundledModules.nameOfFile(null));
        List<BundledModules.Module> some = BundledModules.available(Arrays.asList("MATHROM.BIN", "FORTHROM.BIN"));
        assertEquals(1, some.size());                      // Forth lacks HRDFORTH.BIN
        assertEquals("HP 82480A Math Pac", some.get(0).name);
        assertTrue(BundledModules.available(null).isEmpty());
    }
}
