package org.emulator.twenty.eight;

import java.io.FileNotFoundException;
import org.junit.Test;
import static org.junit.Assert.*;

public class NativeFilesTest {
    @Test public void providerFailuresReachNativeCodeAsNegativeDescriptors() {
        NativeFiles files = new NativeFiles((name, folder, mode) -> {
            if (folder == null) {
                assertEquals("rw", mode);
                return null; // A crashed provider can return no descriptor.
            }
            if (name.equals("output")) {
                assertEquals("w", mode);
                throw new IllegalStateException();
            }
            assertEquals("r", mode);
            if (name.equals("rom")) throw new SecurityException();
            throw new FileNotFoundException();
        });
        assertEquals(-1, files.open("content://provider/state", null, 3));
        assertEquals(-1, files.close(0));
        assertEquals(-1, files.open("output", "folder", 2));
        assertEquals(-2, files.open("rom", "folder", 1));
        assertEquals(-1, files.open("missing", "folder", 1));
    }
}
