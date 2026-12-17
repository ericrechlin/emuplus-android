package org.emulator.twenty.eight;

import android.os.ParcelFileDescriptor;
import java.io.IOException;
import java.util.HashMap;
import java.util.Map;

/** Hold the owning Android descriptors until the native layer closes their file numbers. */
final class NativeFiles {
    interface Provider {
        ParcelFileDescriptor open(String name, String folder, String mode) throws IOException;
    }

    private static final int READ = 1, WRITE = 2;
    private final Provider provider;
    private final Map<Integer, ParcelFileDescriptor> files = new HashMap<>();

    NativeFiles(Provider provider) {
        this.provider = provider;
    }

    int open(String name, String folder, int access) {
        String mode = ((access & READ) != 0 ? "r" : "") + ((access & WRITE) != 0 ? "w" : "");
        try {
            ParcelFileDescriptor file = provider.open(name, folder, mode);
            if (file == null) return -1;
            int fd = file.getFd();
            files.put(fd, file);
            return fd;
        } catch (SecurityException e) {
            return -2;
        } catch (IOException | RuntimeException e) {
            return -1;
        }
    }

    int close(int fd) {
        ParcelFileDescriptor file = files.remove(fd);
        if (file == null) return -1;
        try {
            file.close();
            return 0;
        } catch (IOException e) {
            return -1;
        }
    }
}
