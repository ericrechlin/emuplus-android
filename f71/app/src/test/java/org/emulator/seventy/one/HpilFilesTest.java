package org.emulator.seventy.one;

import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;

import org.junit.Rule;
import org.junit.Test;
import org.junit.rules.TemporaryFolder;

import static org.junit.Assert.*;

public class HpilFilesTest {
    @Rule public final TemporaryFolder tmp = new TemporaryFolder();

    @Test public void sameNameDoesNotReplaceAMountedDisk() throws IOException {
        File root = tmp.newFolder();
        File disk = HpilFiles.stage(root, "disk.lif", new ByteArrayInputStream(new byte[]{1}));
        File program = HpilFiles.stage(root, "disk.lif", new ByteArrayInputStream(new byte[]{2}));
        assertEquals("disk.lif", program.getName());
        assertArrayEquals(new byte[]{1}, Files.readAllBytes(disk.toPath()));
        assertArrayEquals(new byte[]{2}, Files.readAllBytes(program.toPath()));
        HpilFiles.discard(root, program, "", disk.getAbsolutePath());
        HpilFiles.discard(root, disk, "", disk.getAbsolutePath());
        assertFalse(program.getParentFile().exists());
        assertTrue(disk.exists());
        HpilFiles.discard(root, disk, "", "");
        assertFalse(disk.getParentFile().exists());
    }

    @Test public void imagesNoDriveUsesAreListed() throws IOException {
        File root = tmp.newFolder();
        File created = new File(root, "hdrive1-1.dat");
        Files.write(created.toPath(), new byte[]{1});
        Files.write(new File(root, "hdrive1-1.dat.journal").toPath(), new byte[]{1});
        Files.write(new File(root, "hdrive1-1.dat.journal.old").toPath(), new byte[]{1});
        Files.write(new File(root, "hdrive1-1.dat.journal.old2").toPath(), new byte[]{1});
        File copied = HpilFiles.stage(root, "disk.lif", new ByteArrayInputStream(new byte[]{2}));
        assertTrue(created.setLastModified(1000000) && copied.setLastModified(2000000));
        assertEquals(java.util.Arrays.asList(copied, created), HpilFiles.kept(root, "", ""));
        assertEquals(java.util.Collections.singletonList(created), HpilFiles.kept(root, copied.getAbsolutePath(), ""));
        assertTrue(HpilFiles.kept(new File(root, "missing"), "", "").isEmpty());
    }

    @Test public void exportNeedsAnAttachedDriveAfterThePickerReturns() throws IOException {
        assertThrows(IOException.class, () -> HpilFiles.exportImage(new String[6]));
        assertThrows(IOException.class, () -> HpilFiles.exportImage(new String[]{"0", "0", ""}));
        File disk = tmp.newFile();
        assertEquals(disk, HpilFiles.exportImage(new String[]{"1", "1", disk.getAbsolutePath()}));
    }

    @Test public void failedCopyLeavesThePreviousImageIntact() throws IOException {
        File root = tmp.newFolder();
        File disk = HpilFiles.stage(root, "disk.lif", new ByteArrayInputStream(new byte[]{7}));
        assertThrows(IOException.class, () -> HpilFiles.stage(root, "disk.lif", new InputStream() {
            @Override public int read() throws IOException { throw new IOException("provider failed"); }
        }));
        assertArrayEquals(new byte[]{7}, Files.readAllBytes(disk.toPath()));
        assertEquals(1, root.list().length);
    }
}
