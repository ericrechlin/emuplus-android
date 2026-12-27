package org.emulator.forty.eight;

import android.content.Context;
import android.net.Uri;
import android.os.ParcelFileDescriptor;

import androidx.documentfile.provider.DocumentFile;

import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.HashMap;
import java.util.Map;

/** Activity-owned Storage Access Framework files. JNI borrows each descriptor until close. */
final class DocumentFiles {
    private static final int GENERIC_READ = 1, GENERIC_WRITE = 2;
    private final Map<Integer, ParcelFileDescriptor> descriptors = new HashMap<>();
    private String cachedFolder;
    private Map<String, DocumentFile> children;

    synchronized void clearFolder() {
        cachedFolder = null;
        children = null;
    }

    synchronized Map<String, DocumentFile> children(Context context, String folder) {
        if (folder.equals(cachedFolder)) return children;
        DocumentFile tree = DocumentFile.fromTreeUri(context, Uri.parse(folder));
        Map<String, DocumentFile> files = new HashMap<>();
        if (tree != null) {
            for (DocumentFile child : tree.listFiles()) {
                String name = child.getName();
                if (name != null) files.put(name, child);
            }
        }
        cachedFolder = folder;
        children = files;
        return files;
    }

    interface Opener {
        ParcelFileDescriptor open(String mode) throws IOException;
    }

    int open(int access, Opener opener) {
        String mode = (access & GENERIC_READ) != 0 ? "r" : "";
        if ((access & GENERIC_WRITE) != 0) mode += "w";
        try {
            ParcelFileDescriptor descriptor = opener.open(mode);
            if (descriptor == null) return -1;
            int fd = descriptor.getFd();
            synchronized (descriptors) {
                descriptors.put(fd, descriptor);
            }
            return fd;
        } catch (SecurityException denied) {
            return -2;
        } catch (IOException | RuntimeException unavailable) {
            return -1;
        }
    }

    int close(int fd) {
        ParcelFileDescriptor descriptor;
        synchronized (descriptors) {
            descriptor = descriptors.remove(fd);
        }
        if (descriptor == null) return -1;
        try {
            descriptor.close();
            return 0;
        } catch (IOException failure) {
            return -1;
        }
    }

    interface Destination {
        OutputStream open() throws IOException;
    }

    static void copyRom(InputStream source, Destination destination) throws IOException {
        try (InputStream in = source) {
            if (in == null) throw new IOException("Missing ROM");
            try (OutputStream out = destination.open()) {
                if (out == null) throw new IOException("Missing flash destination");
                byte[] buffer = new byte[65536];
                int count;
                while ((count = in.read(buffer)) != -1) out.write(buffer, 0, count);
            }
        }
    }

    /** Closes both. */
    static boolean same(InputStream one, InputStream two) throws IOException {
        try (InputStream a = new java.io.BufferedInputStream(one, 65536)) {
            if (two == null) return false;
            try (InputStream b = new java.io.BufferedInputStream(two, 65536)) {
                for (int value; (value = a.read()) != -1; ) if (value != b.read()) return false;
                return b.read() == -1;
            }
        }
    }
}
