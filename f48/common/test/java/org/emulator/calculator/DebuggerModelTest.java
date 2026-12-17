package org.emulator.calculator;

import org.junit.Test;

import java.util.List;

import static org.junit.Assert.*;

public class DebuggerModelTest {

    @Test
    public void parsesStrictTwentyBitHexAddressesAndNibbles() {
        assertEquals(0, DebuggerModel.parseAddress("0"));
        assertEquals(0xFFFFF, DebuggerModel.parseAddress("fFfFf"));
        assertEquals(0x12345, DebuggerModel.parseAddress("12345"));
        for (String bad : new String[]{null, "", "100000", "-1", "+1", "0x12", " 12", "12\n", "GG", "\uFF11\uFF12"}) {
            assertEquals("Expected invalid: " + bad, -1, DebuggerModel.parseAddress(bad));
        }
        assertTrue(DebuggerModel.isHexNibbles("0123456789abcdefABCDEF"));
        assertTrue(DebuggerModel.isHexNibbles("F".repeat(1024)));
        for (String bad : new String[]{null, "", "12G4", " 1234", "F".repeat(1025)})
            assertFalse(DebuggerModel.isHexNibbles(bad));
    }

    @Test
    public void formatsRegistersMsbFirstWithAccurateChangeSpans() {
        int[] r = new int[DebuggerNative.REGS_COUNT];
        r[DebuggerNative.REG_PC] = 0x01234;
        r[DebuggerNative.REG_MODE_DEC] = 1;
        r[DebuggerNative.REG_HST] = DebuggerModel.HST_MP | DebuggerModel.HST_XM;
        r[DebuggerNative.REG_CYCLES_LO] = 42;
        r[DebuggerNative.REG_CYCLES_HI] = 1;
        r[DebuggerNative.REG_BANK_FF] = 0x2A;
        // Put nibble 0 = 5, nibble 4 = 1, nibble 15 = F -> MSB first: F000000000010005
        r[DebuggerNative.REG_A + 0] = 0x5;
        r[DebuggerNative.REG_A + 4] = 0x1;
        r[DebuggerNative.REG_A + 15] = 0xF;
        // ST[0]=4, ST[3]=A -> MSB first: A004
        r[DebuggerNative.REG_ST + 0] = 0x4;
        r[DebuggerNative.REG_ST + 3] = 0xA;
        // Return stack pointer = 2 -> top is slot 1, second is slot 0
        r[DebuggerNative.REG_RSTKP] = 2;
        r[DebuggerNative.REG_RSTK + 1] = 0xABCDE;
        r[DebuggerNative.REG_RSTK + 0] = 0x00111;
        r[DebuggerNative.REG_CHANGED] = DebuggerNative.CHG_A | DebuggerNative.CHG_PC | DebuggerNative.CHG_RSTK;

        DebuggerModel.RegisterText formatted = DebuggerModel.registers(r);
        assertTrue(formatted.text.contains("ST=A004"));
        assertTrue(formatted.text.contains("MP=1 SR=0 SB=0 XM=1"));
        assertTrue(formatted.text.contains("Mode=Dec"));
        assertTrue(formatted.text.contains("Bank=2A"));
        assertTrue(formatted.text.contains("Cycles=" + ((1L << 32) | 42L)));

        // Verify changed spans slice out the exact changed fields
        assertEquals(3, formatted.changed.size());
        assertEquals("A=F000000000010005",
                formatted.text.substring(formatted.changed.get(0).start, formatted.changed.get(0).end));
        assertEquals("PC=01234",
                formatted.text.substring(formatted.changed.get(1).start, formatted.changed.get(1).end));
        assertTrue(formatted.text.substring(formatted.changed.get(2).start, formatted.changed.get(2).end)
                .startsWith("RSTK: 1:ABCDE 2:00111"));
    }

    @Test
    public void formatsMemoryAndParsesDisassemblyBreakpointsAndMemoryMaps() {
        // ASCII "HP48" = 0x48, 0x50, 0x34, 0x38 -> LSN first: 84 05 43 83
        // followed by 0x00, 0x7F, 0x20, 0x7E -> 00 F7 02 E7 -> ".. ~"
        String dump = DebuggerModel.memory(0xFFFF8, 0xFFFFF, "8405438300F702E784");
        String[] rows = dump.split("\n");
        assertEquals("FFFF8  84054383 00F702E7  HP48.. ~", rows[0]);
        assertTrue(rows[1].startsWith("00008  84")); // wrap at the 20-bit address boundary
        DebuggerModel.CodeLine line = DebuggerModel.codeLine("0012A\tGOSBVL  =01234");
        assertNotNull(line);
        assertEquals(0x0012A, line.addr);
        assertEquals("GOSBVL  =01234", line.mnemonic);
        assertNull(DebuggerModel.codeLine("bad"));

        List<DebuggerModel.Breakpoint> bps = DebuggerModel.breakpoints(new int[]{
                1, DebuggerNative.BP_EXEC, 0x01000,
                0, DebuggerNative.BP_WRITE, 0x80010
        });
        assertEquals(2, bps.size());
        assertTrue(bps.get(0).enabled);
        assertEquals("Code  01000", bps.get(0).label());
        assertFalse(bps.get(1).enabled);
        assertEquals("Write 80010", bps.get(1).label());

        List<DebuggerModel.MemoryMap> maps = DebuggerModel.memoryMaps(new String[]{
                "0:MMU:1048576:1",
                "1:NCE1:524288:1",
                "3:CE1:0:0"
        });
        assertEquals(2, maps.size());
        assertEquals("512 KB", maps.get(0).sizeLabel());
        assertEquals(0x7FFFF, maps.get(1).mask());
    }
}
