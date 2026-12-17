package org.emulator.calculator;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import org.junit.Test;

import static org.junit.Assert.*;

public class StateSaveTest {
    private final byte[] tail = {1, 2, 3};

    @Test public void failedSavesKeepTheDocumentOpen() {
        Runnable close = () -> fail("Closed a calculator after a failed save");
        StateSave.Destination noAppend = () -> {
            throw new AssertionError("Opened an incomplete save for append");
        };
        assertEquals(StateSave.STATE_FAILED, StateSave.finish(0, tail, noAppend, close));
        assertEquals(StateSave.SETTINGS_FAILED, StateSave.finish(1, null, noAppend, close));
        assertEquals(StateSave.SETTINGS_FAILED, StateSave.finish(1, tail, () -> null, close));
        assertEquals(StateSave.SETTINGS_FAILED, StateSave.finish(1, tail,
                () -> { throw new SecurityException("permission revoked"); }, close));
        assertEquals(StateSave.SETTINGS_FAILED, StateSave.finish(1, tail,
                () -> new ByteArrayOutputStream() {
                    @Override public void close() throws IOException { throw new IOException("full"); }
                }, close));
    }

    @Test public void continueOnceAfterWritingTheSettings() {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        int[] calls = {0};
        assertEquals(StateSave.SAVED, StateSave.finish(1, tail, () -> out, () -> {
            assertArrayEquals(tail, out.toByteArray());
            calls[0]++;
        }));
        assertEquals(1, calls[0]);
    }
}
