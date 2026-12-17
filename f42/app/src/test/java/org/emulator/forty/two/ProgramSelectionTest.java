package org.emulator.forty.two;

import org.junit.Test;

import static org.junit.Assert.*;

public class ProgramSelectionTest {
    @Test public void busyIsDifferentFromAnEmptyProgramList() {
        assertNull(MainActivity.programSelection(null));
        assertArrayEquals(new boolean[0], MainActivity.programSelection(new String[0]));
        assertArrayEquals(new boolean[2], MainActivity.programSelection(new String[]{"A", "B"}));
    }
}
