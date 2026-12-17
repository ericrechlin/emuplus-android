package org.emulator.calculator;

import android.content.Context;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;
import android.system.StructStat;
import android.util.Log;

import java.io.File;
import java.io.FileDescriptor;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;

final class StateFile {
    private static final String TAG = "StateFile";
    private static final int BUFFER_SIZE = 64 * 1024;

    private StateFile() {}

    private static boolean isProvider(String name) {
        return "content".equals(Uri.parse(name).getScheme());
    }

    private static File localFile(String name) throws IOException {
        Uri uri = Uri.parse(name);
        if (uri.getScheme() == null) return new File(name);
        if ("file".equals(uri.getScheme()) && uri.getPath() != null) return new File(uri.getPath());
        throw new IOException("Unsupported state file location");
    }

    private static File recoveryFile(Context context, String name) {
        byte[] key;
        try {
            key = MessageDigest.getInstance("SHA-256").digest(name.getBytes(StandardCharsets.UTF_8));
        } catch (NoSuchAlgorithmException e) {
            throw new AssertionError(e);
        }
        StringBuilder filename = new StringBuilder("emu71-recovery-");
        for (byte value : key) {
            filename.append(Character.forDigit((value & 0xff) >>> 4, 16));
            filename.append(Character.forDigit(value & 0xf, 16));
        }
        return new File(context.getNoBackupFilesDir(), filename.toString());
    }

    static boolean hasRecovery(Context context, String name) {
        return isProvider(name) && recoveryFile(context, name).length() > 0;
    }

    static ParcelFileDescriptor openRead(Context context, String name) throws IOException {
        if (isProvider(name)) {
            File recovery = recoveryFile(context, name);
            if (recovery.isFile()) {
                return ParcelFileDescriptor.open(recovery, ParcelFileDescriptor.MODE_READ_ONLY);
            }
            return openProvider(context, name, "r");
        }
        return ParcelFileDescriptor.open(localFile(name), ParcelFileDescriptor.MODE_READ_ONLY);
    }

    private static ParcelFileDescriptor openProvider(Context context, String name, String mode)
            throws IOException {
        ParcelFileDescriptor pfd = context.getContentResolver().openFileDescriptor(Uri.parse(name), mode);
        if (pfd == null) throw new IOException("Provider returned no descriptor");
        return pfd;
    }

    static boolean save(Context context, String name, byte[] settingsTail) {
        File staged = null;
        try {
            boolean provider = isProvider(name);
            File target = provider ? null : localFile(name).getCanonicalFile();
            File directory = provider ? context.getCacheDir() : target.getParentFile();
            staged = File.createTempFile(".emu71-state-", ".tmp", directory);
            try (ParcelFileDescriptor pfd = ParcelFileDescriptor.open(staged, ParcelFileDescriptor.MODE_READ_WRITE)) {
                if (!NativeLib.writeStateToFd(pfd.getFd())) return false;
                FileDescriptor fd = pfd.getFileDescriptor();
                writeFully(fd, settingsTail, settingsTail.length);
                Os.fsync(fd);
            }
            if (provider) {
                saveToProvider(context, name, staged);
            } else {
                if (target.exists()) {
                    StructStat original = Os.stat(target.getPath());
                    if (!OsConstants.S_ISREG(original.st_mode) || !target.canWrite()) {
                        throw new IOException("Destination must be a writable regular file");
                    }
                    Os.chmod(staged.getPath(), original.st_mode & 0777);
                }
                Os.rename(staged.getPath(), target.getPath());
                syncCommittedDirectory(directory);
            }
            return true;
        } catch (IOException | ErrnoException | RuntimeException e) {
            Log.w(TAG, "Could not save calculator state", e);
            return false;
        } finally {
            if (staged != null) staged.delete();
        }
    }

    private static void saveToProvider(Context context, String name, File staged)
            throws IOException, ErrnoException {
        File recovery = recoveryFile(context, name);
        boolean replacementStarted = false;
        try {
            try (ParcelFileDescriptor pfd = openProvider(context, name, "rw")) {
                FileDescriptor fd = pfd.getFileDescriptor();
                if (!NativeLib.isStateFdReadWrite(pfd.getFd())) {
                    throw new IOException("Provider refused read/write access");
                }
                Os.lseek(fd, 0, OsConstants.SEEK_SET);
                if (!recovery.exists()) backupProviderFile(fd, recovery);
                syncDirectory(recovery.getParentFile());

                // Keep the previous bytes through a failed write, close, or process exit.
                replacementStarted = true;
                replaceContents(fd, staged);
                pfd.checkError();
            }
            Os.remove(recovery.getPath());
            syncCommittedDirectory(recovery.getParentFile());
        } catch (IOException | ErrnoException | RuntimeException failure) {
            if (replacementStarted) {
                try {
                    try (ParcelFileDescriptor pfd = openProvider(context, name, "rw")) {
                        replaceContents(pfd.getFileDescriptor(), recovery);
                        pfd.checkError();
                    }
                    Os.remove(recovery.getPath());
                    syncCommittedDirectory(recovery.getParentFile());
                } catch (IOException | ErrnoException | RuntimeException rollbackFailure) {
                    // Opening this URI will use the recovery copy. A later successful save
                    // to the URI replaces the damaged file and removes the recovery copy.
                    failure.addSuppressed(rollbackFailure);
                }
            }
            throw failure;
        }
    }

    private static void backupProviderFile(FileDescriptor fd, File recovery)
            throws IOException, ErrnoException {
        File temporary = File.createTempFile(".emu71-recovery-", ".tmp", recovery.getParentFile());
        try {
            try (FileOutputStream out = new FileOutputStream(temporary)) {
                byte[] buffer = new byte[BUFFER_SIZE];
                int count;
                while ((count = Os.read(fd, buffer, 0, buffer.length)) > 0) {
                    out.write(buffer, 0, count);
                }
                out.getFD().sync();
            }
            Os.rename(temporary.getPath(), recovery.getPath());
        } finally {
            temporary.delete();
        }
    }

    private static void syncCommittedDirectory(File directory) {
        try {
            syncDirectory(directory);
        } catch (ErrnoException e) {
            // The rename or removal has already committed.
            Log.w(TAG, "Could not sync the state directory", e);
        }
    }

    private static void syncDirectory(File directory) throws ErrnoException {
        FileDescriptor fd = Os.open(directory.getPath(), OsConstants.O_RDONLY, 0);
        try {
            Os.fsync(fd);
        } finally {
            Os.close(fd);
        }
    }

    private static void replaceContents(FileDescriptor destination, File source)
            throws IOException, ErrnoException {
        Os.lseek(destination, 0, OsConstants.SEEK_SET);
        long length = 0;
        try (FileInputStream in = new FileInputStream(source)) {
            byte[] buffer = new byte[BUFFER_SIZE];
            int count;
            while ((count = in.read(buffer)) != -1) {
                writeFully(destination, buffer, count);
                length += count;
            }
        }
        Os.ftruncate(destination, length);
        Os.fsync(destination);
    }

    private static void writeFully(FileDescriptor fd, byte[] buffer, int count)
            throws ErrnoException, IOException {
        if (Os.write(fd, buffer, 0, count) != count) {
            throw new IOException("Short state file write");
        }
    }
}
