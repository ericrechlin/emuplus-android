package org.emulator.forty.two;

import org.junit.Test;

import static org.junit.Assert.*;

public class DocumentFilesTest {
    @Test public void nullProviderResultIsNotFileDescriptorZero() {
        DocumentFiles files = new DocumentFiles(null);
        assertEquals(-1, files.register(null));
        assertEquals(-1, files.close(0));
    }

    @Test public void nativeAccessBitsSelectProviderMode() {
        assertEquals("r", DocumentFiles.mode(1));
        assertEquals("w", DocumentFiles.mode(2));
        assertEquals("rw", DocumentFiles.mode(3));
    }
}
