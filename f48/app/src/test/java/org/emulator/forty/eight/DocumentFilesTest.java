package org.emulator.forty.eight;

import org.junit.Test;
import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import static org.junit.Assert.*;

public class DocumentFilesTest {
    @Test public void unavailableDescriptorIsNeverPassedToNativeAsStdin() {
        DocumentFiles files = new DocumentFiles();
        assertEquals(-1, files.open(3, mode -> {
            assertEquals("rw", mode);
            return null;
        }));
        assertEquals(-1, files.close(0));
        assertEquals(-2, files.open(1, mode -> {
            assertEquals("r", mode);
            throw new SecurityException();
        }));
        assertEquals(-1, files.open(2, mode -> {
            assertEquals("w", mode);
            throw new IOException();
        }));
    }

    private enum Failure { OPEN, READ, CLOSE }

    @Test public void failedCopiesCloseEveryOpenedStream() {
        for (Failure failure : Failure.values()) {
            StringBuilder events = new StringBuilder();
            var rom = new ByteArrayInputStream(new byte[]{1}) {
                @Override public int read(byte[] bytes) throws IOException {
                    if (failure == Failure.READ) throw new IOException();
                    return super.read(bytes);
                }
                @Override public void close() { events.append("in"); }
            };
            var flash = new ByteArrayOutputStream() {
                @Override public void close() throws IOException {
                    events.append("out");
                    if (failure == Failure.CLOSE) throw new IOException();
                }
            };
            assertThrows(failure.name(), IOException.class, () ->
                    DocumentFiles.copyRom(rom, () -> failure == Failure.OPEN ? null : flash));
            assertEquals(failure.name(), failure == Failure.OPEN ? "in" : "outin", events.toString());
        }
    }

    @Test public void flashCopyIncludesTheLastPartialBuffer() throws Exception {
        byte[] bytes = new byte[65537];
        bytes[bytes.length - 1] = 42;
        var flash = new ByteArrayOutputStream();
        DocumentFiles.copyRom(new ByteArrayInputStream(bytes), () -> flash);
        assertArrayEquals(bytes, flash.toByteArray());
    }
}
