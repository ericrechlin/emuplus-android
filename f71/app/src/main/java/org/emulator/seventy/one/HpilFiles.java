package org.emulator.seventy.one;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.UUID;

/** Private copies of picker documents. The HP-71 loader uses the original basename. */
final class HpilFiles {
    private HpilFiles() {}

    static File stage(File folder, String name, InputStream input) throws IOException {
        File directory = new File(folder, UUID.randomUUID().toString());
        File target = new File(directory, name);
        boolean created = false;
        try (InputStream in = input) {
            if (in == null || !name.equals(target.getName()) || name.equals(".") || name.equals(".."))
                throw new IOException("Invalid program file");
            created = directory.mkdir();
            if (!created) throw new IOException("Cannot stage program");
            try (OutputStream out = new FileOutputStream(target)) {
                copy(in, out);
            }
        } catch (IOException | SecurityException e) {
            if (created) discard(folder, target);
            throw e;
        }
        return target;
    }

    /** The disk images inside the app that no drive uses now, the newest first. */
    static java.util.List<File> kept(File folder, String... mounted) {
        java.util.List<File> images = new java.util.ArrayList<>();
        File[] files = folder.listFiles();
        if (files == null) return images;
        for (File file : files) {
            File[] inside = file.isDirectory() ? file.listFiles() : new File[] {file};
            if (inside == null) continue;
            for (File image : inside)
                if (image.isFile() && !image.getName().matches(".*\\.journal(\\.old\\d*)?")   // nor one put aside
                        && !java.util.Arrays.asList(mounted).contains(image.getAbsolutePath())) images.add(image);
        }
        java.util.Collections.sort(images, (a, b) -> Long.compare(b.lastModified(), a.lastModified()));
        return images;
    }

    static File exportImage(String[] status) throws IOException {
        if (status == null || status.length < 3 || !"1".equals(status[0]) ||
                status[2] == null || status[2].isEmpty())
            throw new IOException("No mounted image to export");
        return new File(status[2]);
    }

    static void copy(InputStream in, OutputStream out) throws IOException {
        byte[] buffer = new byte[64 * 1024];
        int n;
        while ((n = in.read(buffer)) != -1) out.write(buffer, 0, n);
    }

    // Only remove our own temporary copies. A mounted LIF and its journal must stay together.
    static void discard(File folder, File file, String... mounted) {
        File directory = file.getParentFile();
        if (directory == null || !folder.equals(directory.getParentFile())) return;
        for (String path : mounted)
            if (file.getAbsolutePath().equals(path)) return;
        if (new File(file.getPath() + ".journal").exists()) return;
        if (!file.exists() || file.delete()) directory.delete();
    }
}
