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
        assertEquals("T:  0\nZ:  0\nY:  0\nX:  1", RegistersText.lines("T:  0\r\nZ:  0\r\nY:  0\r\nX:  1\r\n"));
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
}
