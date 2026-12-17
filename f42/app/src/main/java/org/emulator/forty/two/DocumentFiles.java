package org.emulator.forty.two;

import android.content.Context;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import androidx.documentfile.provider.DocumentFile;

import java.io.IOException;
import java.util.HashMap;

/** Keeps each provider descriptor alive while the native core owns its file number. */
final class DocumentFiles {
    private static final int READ = 1, WRITE = 2; // GENERIC_READ and GENERIC_WRITE
    private final Context context;
    private final HashMap<Integer, ParcelFileDescriptor> descriptors = new HashMap<>();
    private final HashMap<String, Uri> children = new HashMap<>();
    private String cachedFolder;

    DocumentFiles(Context context) {
        this.context = context;
    }

    void clearFolderCache() {
        cachedFolder = null;
        children.clear();
    }

    private Uri resolve(String name, String folder) {
        if (name == null) return null;
        if (folder == null || name.startsWith("content://")) return Uri.parse(name);
        if (!folder.equals(cachedFolder)) {
            clearFolderCache();
            DocumentFile tree = DocumentFile.fromTreeUri(context, Uri.parse(folder));
            if (tree == null) return null;
            for (DocumentFile child : tree.listFiles())
                children.put(child.getName(), child.getUri());
            cachedFolder = folder;
        }
        return children.get(name);
    }

    static String mode(int access) {
        return ((access & READ) != 0 ? "r" : "") + ((access & WRITE) != 0 ? "w" : "");
    }

    private ParcelFileDescriptor descriptor(String name, String folder, int access) throws IOException {
        Uri uri = resolve(name, folder);
        return uri == null ? null : context.getContentResolver().openFileDescriptor(uri, mode(access));
    }

    // The ROM copier closes this descriptor itself.
    ParcelFileDescriptor openForRead(String name, String folder) {
        try {
            return descriptor(name, folder, READ);
        } catch (IOException | RuntimeException e) {
            e.printStackTrace();
            return null;
        }
    }

    int open(String name, String folder, int access) {
        try {
            return register(descriptor(name, folder, access));
        } catch (SecurityException e) {
            return -2;
        } catch (IOException | RuntimeException e) {
            e.printStackTrace();
            return -1;
        }
    }

    int register(ParcelFileDescriptor file) {
        if (file == null) return -1;
        int fd = file.getFd();
        descriptors.put(fd, file);
        return fd;
    }

    int close(int fd) {
        ParcelFileDescriptor file = descriptors.remove(fd);
        if (file == null) return -1;
        try {
            file.close();
            return 0;
        } catch (IOException e) {
            e.printStackTrace();
            return -1;
        }
    }
}
