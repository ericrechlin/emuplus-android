package org.emulator.twenty.eight;

import org.junit.Test;
import static org.junit.Assert.*;

public class DocumentSaveTest {
    private int saves;
    private int closes;
    private int pickers;

    @Test public void directSaveOnlyContinuesOnSuccess() {
        for (boolean success : new boolean[] {false, true}) {
            saves = closes = 0;
            DocumentSave save = new DocumentSave(() -> { saves++; return success; }, () -> pickers++);
            save.save(true, () -> closes++);
            assertEquals(1, saves);
            assertEquals(success ? 1 : 0, closes);
            assertEquals(0, pickers);
        }
    }

    @Test public void saveAsConsumesThePendingCloseExactlyOnce() {
        DocumentSave save = new DocumentSave(() -> { throw new AssertionError(); }, () -> pickers++);
        save.save(false, () -> closes++);
        assertEquals(1, pickers);
        assertEquals(0, closes);
        save.finishSaveAs(false);
        save.finishSaveAs(true);
        assertEquals(0, closes);

        save.save(false, () -> closes++);
        assertEquals(2, pickers);
        save.finishSaveAs(true);
        assertEquals(1, closes);
        save.finishSaveAs(true);
        assertEquals(1, closes);
    }
}
