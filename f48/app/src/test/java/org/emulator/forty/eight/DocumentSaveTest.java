package org.emulator.forty.eight;

import org.junit.Test;
import static org.junit.Assert.*;

public class DocumentSaveTest {
    @Test public void failedSaveKeepsTheCurrentDocumentOpen() {
        StringBuilder events = new StringBuilder();
        MainActivity.Saved finish = () -> { events.append("settings "); return true; };
        Runnable close = () -> events.append("close");

        assertFalse(MainActivity.finishSave(0, finish, close));
        assertFalse(MainActivity.finishSave(-1, finish, close));
        assertEquals("", events.toString());
        assertTrue(MainActivity.finishSave(1, () -> false, close));
        assertEquals("card write failure must block Close", "", events.toString());
        assertTrue(MainActivity.finishSave(1, finish, close));
        assertEquals("settings close", events.toString());

        events.setLength(0);
        assertTrue(MainActivity.finishSave(1, finish, null));
        assertEquals("settings ", events.toString());
    }
}
