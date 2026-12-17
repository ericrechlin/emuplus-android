package org.emulator.seventy.one;

import static org.junit.Assert.assertEquals;

import org.junit.Test;

/** HP-IL TCP/IP port fields in Port Configuration accept only 1-65535. */
public class HpilPortNumberTest {
    @Test
    public void acceptsOnlyPorts1To65535() {
        for (int port : new int[]{1, 2, 80, 60000, 65534, 65535})
            assertEquals(port, HpilPortNumber.parse(Integer.toString(port)));
        assertEquals(1, HpilPortNumber.parse("00001"));
        for (String invalid : new String[]{null, "", "0", "00000", "65536", "99999",
                "100000", "2147483647", "4294967297", "-1", "+1", " 1", "1 ",
                "1\n", "1.0", "0x10", "１２", "١", "1\u0000"})
            assertEquals("accepted: " + invalid, -1, HpilPortNumber.parse(invalid));
    }
}
