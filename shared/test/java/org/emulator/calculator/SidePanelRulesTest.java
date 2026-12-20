package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import org.junit.Test;

/** Which calculator the side panel offers what, and how wide it is. */
public class SidePanelRulesTest {
    @Test public void printerOnTheCalculatorsWithAnInfraredPort() {
        assertTrue(SidePanel.hasPrinter("f28", 'P', "HP-28C"));
        for (char model : "TUYMO".toCharArray()) assertTrue("" + model, SidePanel.hasPrinter("f42", model, ""));
        assertFalse("HP-10B", SidePanel.hasPrinter("f42", 'E', "HP-10B"));
        for (char model : "6SG2Q".toCharArray()) assertTrue("" + model, SidePanel.hasPrinter("f48", model, ""));
        assertTrue(SidePanel.hasPrinter("f48", 'E', "Eric's Real HP 39G"));
        assertFalse(SidePanel.hasPrinter("f48", 'E', "Eric's Real HP 40G"));
        assertFalse("HP-71B", SidePanel.hasPrinter("f71", 'T', ""));
    }

    @Test public void registersOnEmu42ButNotTheHp28S() {
        assertTrue(SidePanel.hasRegisters("f42", 'E'));
        assertTrue(SidePanel.hasRegisters("f42", 'T'));
        assertFalse(SidePanel.hasRegisters("f42", 'O'));
        assertFalse(SidePanel.hasRegisters("f48", 'G'));
        assertFalse(SidePanel.hasRegisters("f28", 'P'));
    }

    @Test public void widthLeavesBothSidesUsable() {
        assertEquals(400, SidePanel.width(1010, 400, 10, 180, 240));
        assertEquals(180, SidePanel.width(1010, 0, 10, 180, 240));
        assertEquals(760, SidePanel.width(1010, 5000, 10, 180, 240));
        // a window too narrow for both minimum widths is divided, not overfilled
        int narrow = SidePanel.width(310, 5000, 10, 180, 240);
        assertTrue("" + narrow, narrow >= 90 && narrow <= 300 - 150);
        assertEquals(0, SidePanel.width(0, 100, 10, 180, 240));
    }
}
