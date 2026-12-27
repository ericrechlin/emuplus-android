// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.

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

/**
 * A provider for the device tests: the calculators save and open their state files through content
 * addresses, as the system file picker hands them out. content://org.emuplus.app.test.files/NAME is
 * the file NAME in the folder "provider" of the app's files.
 *
 * call("cut", NAME, bytes) lets the file take only that many bytes each time it is opened for writing, as when a save
 * is cut short, and leaves only those there, but a card keeps its old end; 0 lets it take none at all and leaves it as it was; call("proxy", NAME) hands out
 * a descriptor without a real file behind it, as cloud storage does, that takes everything; call("lose", NAME, bytes) says so too, but
 * keeps only that many bytes, with zeros behind them; call("read-only", NAME) takes the
 * right to write; call("refuse-writing", NAME) does the same as a provider that gave no permission for it; call("no-permission",
 * NAME) refuses everything, call("broken", NAME) fails in another way, and call("write-only", NAME) cannot be read; call("swap", NAME, with) puts another file there when it is opened for writing, and refuses that, or
 * with "when" set to "before" lets the new one be written, or with "after" the old one that is no longer there; call("whole", NAME) ends this even for an open proxy. call("exists", NAME) tells; to open a file that is not there makes it.
 *
 * The provider runs in the test app: file() with the context of the app that is tested is a file of another folder.
 */
public class LocalFileProvider extends ContentProvider {
    static final String AUTHORITY = "org.emuplus.app.test.files";

    static File file(android.content.Context context, String name) {
        File dir = new File(context.getFilesDir(), "provider");
        dir.mkdirs();
        return new File(dir, name);
    }

    private final Map<String, Long> cuts = new HashMap<>();
    private final Map<String, String> refusals = new HashMap<>();
    private final java.util.Set<String> losing = new java.util.HashSet<>();
    private final Map<String, String> swaps = new HashMap<>(), moments = new HashMap<>();
    private Handler io;

    @Override public boolean onCreate() { return true; }

    @Override public synchronized Bundle call(String method, String name, Bundle extras) {
        if (method.equals("exists")) {
            Bundle answer = new Bundle();
            answer.putBoolean("exists", file(getContext(), name).isFile());
            return answer;
        }
        if (method.equals("read-only") || method.equals("whole")) file(getContext(), name).setWritable(method.equals("whole"));
        if (method.equals("read-only")) return Bundle.EMPTY;
        if (method.equals("refuse-writing") || method.equals("no-permission") || method.equals("broken") || method.equals("write-only")) {
            refusals.put(name, method);
            return Bundle.EMPTY;
        }
        refusals.remove(name);
        if (method.equals("swap")) {
            swaps.put(name, extras.getString("with"));
            moments.put(name, extras.getString("when", "refused"));
        } else swaps.remove(name);
        if (method.equals("cut") || method.equals("lose")) cuts.put(name, extras.getLong("bytes"));
        else if (method.equals("proxy")) cuts.put(name, Long.MAX_VALUE);
        else cuts.remove(name);
        if (method.equals("lose")) losing.add(name);
        else losing.remove(name);
        return Bundle.EMPTY;
    }

    @Override public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException {
        String name = uri.getLastPathSegment();
        if (name == null || name.contains("/")) throw new FileNotFoundException(String.valueOf(uri));
        File file = file(getContext(), name);
        Long cut;
        String refusal;
        synchronized (this) { cut = cuts.get(name); refusal = refusals.get(name); }
        String with, when;
        synchronized (this) { with = swaps.get(name); when = moments.get(name); }
        if (with != null && !mode.equals("r")) {
            File part = file(getContext(), name + ".part");
            try {
                java.nio.file.Files.copy(file(getContext(), with).toPath(), part.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING);
            } catch (IOException e) {
                throw new FileNotFoundException(e.toString());
            }
            ParcelFileDescriptor old = when.equals("after") ? ParcelFileDescriptor.open(file, ParcelFileDescriptor.parseMode(mode)) : null;
            if (!part.renameTo(file)) throw new FileNotFoundException("not swapped");
            if (old != null) return old;
            if (when.equals("refused")) throw new SecurityException("swap");
        }
        if ("broken".equals(refusal)) throw new IllegalStateException("broken");
        if ("write-only".equals(refusal) && mode.equals("r")) throw new FileNotFoundException(refusal);
        if ("no-permission".equals(refusal) || "refuse-writing".equals(refusal) && !mode.equals("r")) throw new SecurityException(refusal);
        if (cut == null || mode.equals("r")) return ParcelFileDescriptor.open(file, ParcelFileDescriptor.parseMode(mode));
        if (cut == 0) return ParcelFileDescriptor.open(file, ParcelFileDescriptor.MODE_READ_ONLY);
        try {
            return cutShort(new RandomAccessFile(file, "rw"), name);
        } catch (IOException e) {
            throw new FileNotFoundException(e.toString());
        }
    }

    private synchronized ParcelFileDescriptor cutShort(RandomAccessFile file, String name) throws IOException {
        if (io == null) {
            HandlerThread thread = new HandlerThread("files");
            thread.start();
            io = new Handler(thread.getLooper());
        }
        return getContext().getSystemService(StorageManager.class).openProxyFileDescriptor(
                ParcelFileDescriptor.MODE_READ_WRITE, new ProxyFileDescriptorCallback() {
                    @Override public long onGetSize() throws ErrnoException {
                        try {
                            return file.length();
                        } catch (IOException e) {
                            throw new ErrnoException("size", OsConstants.EIO, e);
                        }
                    }

                    @Override public int onRead(long offset, int size, byte[] data) throws ErrnoException {
                        try {
                            file.seek(offset);
                            return Math.max(0, file.read(data, 0, size));
                        } catch (IOException e) {
                            throw new ErrnoException("read", OsConstants.EIO, e);
                        }
                    }

                    @Override public int onWrite(long offset, int size, byte[] data) throws ErrnoException {
                        Long cut;
                        boolean loses;
                        synchronized (LocalFileProvider.this) { cut = cuts.get(name); loses = losing.contains(name); }
                        long bytes = cut == null ? Long.MAX_VALUE : cut;
                        try {
                            file.seek(offset);
                            file.write(data, 0, (int) Math.max(0, Math.min(size, bytes - offset)));
                            if (loses) file.setLength(Math.max(file.length(), offset + size));
                            // surely no longer a calculator; a card keeps its size
                            if (!loses && offset == 0 && size > bytes && !name.startsWith("card")) file.setLength(bytes);
                        } catch (IOException e) {
                            throw new ErrnoException("write", OsConstants.EIO, e);
                        }
                        if (offset + size > bytes && !loses) throw new ErrnoException("write", OsConstants.EIO);
                        return size;
                    }

                    @Override public void onRelease() {
                        try {
                            file.close();
                        } catch (IOException ignored) {
                        }
                    }
                }, io);
    }

    /** Only document-..., as a real provider: it says that the file is there. */
    @Override public Cursor query(Uri uri, String[] p, String s, String[] a, String o) {
        String name = uri.getLastPathSegment();
        if (!name.startsWith("document-") || p == null || p.length != 1 || !p[0].equals("document_id")) return null;
        android.database.MatrixCursor found = new android.database.MatrixCursor(p);
        if (file(getContext(), name).isFile()) found.addRow(new Object[]{name});
        return found;
    }
    @Override public String getType(Uri uri) { return "application/octet-stream"; }
    @Override public Uri insert(Uri uri, ContentValues values) { return null; }
    @Override public int delete(Uri uri, String s, String[] a) { return file(getContext(), uri.getLastPathSegment()).delete() ? 1 : 0; }
    @Override public int update(Uri uri, ContentValues v, String s, String[] a) { return 0; }
}
