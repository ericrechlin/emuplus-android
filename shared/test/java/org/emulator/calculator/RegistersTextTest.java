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

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNull;

import org.junit.Test;

public class RegistersTextTest {
    @Test
    public void lineBreaksOfTheCoreBecomeLineFeeds() {
        assertEquals("T:  0\nZ:  0\nY:  0\nX:  1", RegistersText.lines("HP-42S\r\n\r\nT:  0\r\nZ:  0\r\nY:  0\r\nX:  1\r\n"));
    }

    @Test
    public void noBlankLinesAtTheEnd() {
        assertEquals("X:  1", RegistersText.lines("X:  1\r\n\r\n"));
        assertEquals("", RegistersText.lines("\r\n"));
    }

    @Test
    public void noTextStaysNoText() {
        assertNull(RegistersText.lines(null));
    }

    @Test
    public void theNameOfTheCalculatorIsLeftOut() {
        assertEquals("RPN mode\nT:  0", RegistersText.lines("HP-17B\r\n\r\nRPN mode\r\nT:  0\r\n"));
    }

    @Test
    public void aMessageKeepsItsWords() {
        assertEquals("No stack or registers for this calculator.", RegistersText.lines("No stack or registers for this calculator."));
        assertEquals("This ROM revision has not been checked,\nso its registers are not shown.",
                RegistersText.lines("HP-42S\r\n\r\nThis ROM revision has not been checked,\r\nso its registers are not shown."));
    }

    private static final String HP42S = "HP-42S\r\n\r\nT:  1\r\nZ:  2\r\nY:  3\r\nX:  4\r\nLAST X:  5\r\n\r\nR00:  10\r\nR01:   20\r\n\r\nA:  hello\r\n";

    @Test
    public void theStackIsTheFirstBlockOfLevelsAndTheRestAreRegisters() {
        RegistersText.Parsed p = RegistersText.parse(RegistersText.lines(HP42S));
        assertEquals(5, p.stack.size());
        assertEquals("T", p.stack.get(0)[0]);
        assertEquals("4", p.stack.get(3)[1]);
        assertEquals("LAST X", p.stack.get(4)[0]);
        assertEquals(3, p.registers.size());
        assertEquals("R01", p.registers.get(1)[0]);
        assertEquals("20", p.registers.get(1)[1]);   // the padding after the colon is not part of the value
        assertEquals("", p.note);
    }

    @Test
    public void aRegisterCalledXAfterTheStackIsARegisterNotAStackLevel() {
        RegistersText.Parsed p = RegistersText.parse("X:  1\n\nX:  2");
        assertEquals(1, p.stack.size());
        assertEquals(1, p.registers.size());
    }

    @Test
    public void linesWithoutAPairAreNotes() {
        RegistersText.Parsed p = RegistersText.parse(RegistersText.lines("HP-17B\r\n\r\nALG mode: only X\r\nX:  7\r\nLAST X:  6\r\n"));
        assertEquals(2, p.stack.size());
        assertEquals("ALG mode: only X", p.note);
        p = RegistersText.parse("This ROM revision has not been checked,\nso its registers are not shown.");
        assertEquals(0, p.stack.size());
        assertEquals("This ROM revision has not been checked, so its registers are not shown.", p.note);
    }

    @Test
    public void copyGivesOneLinePerValue() {
        assertEquals("T: 1\nZ: 2\nY: 3\nX: 4\nLAST X: 5\nR00: 10\nR01: 20\nA: hello\n",
                RegistersText.copyText(RegistersText.lines(HP42S)));
        assertEquals("", RegistersText.copyText(null));
    }
}
