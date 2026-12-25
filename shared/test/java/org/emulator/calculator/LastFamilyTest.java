// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

/** The name of the calculator the icon opens: there is always a whole one. */
public class LastFamilyTest {
    @Rule public final TemporaryFolder folder = new TemporaryFolder();

    private File file() { return new File(folder.getRoot(), "last-family"); }

    private String name() throws IOException {
        return new String(Files.readAllBytes(file().toPath()), StandardCharsets.UTF_8);
    }

    @Test public void isWrittenAndReplaced() throws IOException {
        LastFamily.note(file(), "f28");
        assertEquals("f28", name());
        LastFamily.note(file(), "f48");
        assertEquals("f48", name());
        assertEquals("nothing else is left", 1, folder.getRoot().list().length);
    }

    @Test public void anEmptyFileOfAnEarlierVersionIsFilled() throws IOException {
        assertTrue(file().createNewFile());
        LastFamily.note(file(), "f42");
        assertEquals("f42", name());
    }

    @Test public void theOldNameStaysWhenTheNewOneCannotBeWritten() throws IOException {
        LastFamily.note(file(), "f28");
        File inTheWay = new File(folder.getRoot(), "last-family.f48");
        assertTrue(inTheWay.mkdir() && new File(inTheWay, "x").createNewFile());
        LastFamily.note(file(), "f48");
        assertEquals("f28", name());
    }
}
