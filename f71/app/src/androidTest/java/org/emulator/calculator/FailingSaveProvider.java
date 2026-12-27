package org.emulator.calculator;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.ParcelFileDescriptor;
import android.os.ProxyFileDescriptorCallback;
import android.os.storage.StorageManager;
import android.system.ErrnoException;
import android.system.OsConstants;

import java.io.File;
import java.io.FileNotFoundException;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.util.HashMap;
import java.util.Map;

/** Test APK provider that can change a file and then fail the write. */
public class FailingSaveProvider extends ContentProvider {
    private final Map<String, Integer> failures = new HashMap<>();
    private final java.util.Set<String> cut = java.util.Collections.synchronizedSet(new java.util.HashSet<>());
    private Handler io;

    @Override public boolean onCreate() { return true; }
    @Override public String getType(Uri uri) { return "application/octet-stream"; }
    @Override public Cursor query(Uri u, String[] p, String s, String[] a, String o) { return null; }
    @Override public Uri insert(Uri u, ContentValues v) { throw new UnsupportedOperationException(); }
    @Override public int delete(Uri u, String s, String[] a) { return 0; }
    @Override public int update(Uri u, ContentValues v, String s, String[] a) { return 0; }

    @Override public synchronized Bundle call(String method, String path, Bundle extras) {
        cut.remove(path);
        failures.put(path, "armOnce".equals(method) ? 1 : "armPersistent".equals(method) ? -1 : 0);
        return Bundle.EMPTY;
    }

    @Override public synchronized ParcelFileDescriptor openFile(Uri uri, String mode)
            throws FileNotFoundException {
        String path = uri.getLastPathSegment();
        if ("null".equals(path)) return null;
        File file = new File(getContext().getCacheDir(), "save-provider-" + path);
        if (mode.equals("r")) {
            return ParcelFileDescriptor.open(file, ParcelFileDescriptor.MODE_READ_ONLY);
        }
        if ("readonly".equals(path)) {
            return ParcelFileDescriptor.open(file,
                    ParcelFileDescriptor.MODE_CREATE | ParcelFileDescriptor.MODE_READ_ONLY);
        }
        int remaining = failures.getOrDefault(path, 0);
        if (remaining == 0) {
            return ParcelFileDescriptor.open(file,
                    ParcelFileDescriptor.MODE_CREATE | ParcelFileDescriptor.MODE_READ_WRITE);
        }
        if (remaining > 0) failures.put(path, remaining - 1);

        if (io == null) {
            HandlerThread thread = new HandlerThread("save-provider-io");
            thread.start();
            io = new Handler(thread.getLooper());
        }
        RandomAccessFile contents = new RandomAccessFile(file, "rw");
        try {
            return getContext().getSystemService(StorageManager.class).openProxyFileDescriptor(
                    ParcelFileDescriptor.MODE_READ_WRITE, new ProxyFileDescriptorCallback() {
                        @Override public long onGetSize() throws ErrnoException {
                            try {
                                return contents.length();
                            } catch (IOException e) {
                                throw new ErrnoException("size", OsConstants.EIO, e);
                            }
                        }

                        @Override public int onRead(long offset, int size, byte[] data) throws ErrnoException {
                            try {
                                contents.seek(offset);
                                return Math.max(0, contents.read(data, 0, size));
                            } catch (IOException e) {
                                throw new ErrnoException("read", OsConstants.EIO, e);
                            }
                        }

                        @Override public int onWrite(long offset, int size, byte[] data) throws ErrnoException {
                            try {
                                // As a real write that is cut short: the new bytes up to the first one that changes something, then the old ones.
                                // Armed for good, everything after that is refused, the repair too.
                                if (cut.contains(path)) throw new IOException("refused");
                                byte[] there = new byte[size];
                                contents.seek(offset);
                                int old = Math.max(0, contents.read(there, 0, size)), same = 0;
                                while (same < size && same < old && there[same] == data[same]) same++;
                                contents.seek(offset);
                                contents.write(data, 0, Math.min(size, same + 1));
                                if (same == size) return size;
                                if (remaining < 0) cut.add(path);
                            } catch (IOException e) {
                                throw new ErrnoException("partial write", OsConstants.EIO, e);
                            }
                            throw new ErrnoException("partial write", OsConstants.EIO);
                        }

                        @Override public void onRelease() {
                            try {
                                contents.close();
                            } catch (IOException ignored) {
                            }
                        }
                    }, io);
        } catch (IOException | RuntimeException e) {
            try {
                contents.close();
            } catch (IOException ignored) {
            }
            throw new FileNotFoundException(e.toString());
        }
    }
}
