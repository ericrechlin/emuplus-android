package org.emulator.calculator;

import android.content.Context;
import android.content.SharedPreferences;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;
import android.system.StructStat;
import android.util.Base64;
import android.util.Log;

import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileDescriptor;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;

/**
 * Reads and writes the files of the calculators, so that one is whole again after a save that was cut short.
 *
 * A file in the app's own folders is written beside the old one and then takes its place. The document of a
 * provider can only be written over. For the time of that a complete copy is kept in a private file: the new
 * state in Emu28+, 42+ and 48+, the previous one in Emu71+. It is removed when the document is complete; if it is
 * still there when the document is opened the next time, it is opened in its place.
 */
final class StateFile {
    private static final String TAG = "StateFile";
    private static final int BUFFER_SIZE = 64 * 1024;

    // The state file the calculator was last read from or written to, and its content then. Also on the disk: during
    // Save As the calculator can come back in a new run of the app, from a private copy, and still belong to its file.
    private static String knownName;
    private static byte[] knownContent;
    private static byte[] cutContent;           // what a save of our own that was cut short has left there, else null

    static final int UNCHANGED = 0, CHANGED = 1, UNKNOWN = 2;
    private static final byte[] NOT_READ = new byte[0];

    private StateFile() {}

    private static boolean isPrivate(Context context, String name) {
        return name.startsWith(context.getNoBackupFilesDir().getPath());
    }

    private static MessageDigest sha() {
        try {
            return MessageDigest.getInstance("SHA-256");
        } catch (NoSuchAlgorithmException e) {
            throw new AssertionError(e);
        }
    }

    /** NOT_READ, or null when there is nothing in it. */
    static byte[] digest(Context context, String name) {
        if (isPrivate(context, name)) return null;
        try (InputStream in = new ParcelFileDescriptor.AutoCloseInputStream(isProvider(name) ? openProvider(context, name, "r")
                : ParcelFileDescriptor.open(localFile(name), ParcelFileDescriptor.MODE_READ_ONLY))) {
            return digest(in);
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "Could not read the file", e);
            return NOT_READ;
        }
    }

    static byte[] digest(InputStream in) throws IOException {
        MessageDigest sha = sha();
        byte[] buffer = new byte[BUFFER_SIZE];
        long length = 0;
        for (int n; (n = in.read(buffer)) > 0; length += n) sha.update(buffer, 0, n);
        return length == 0 ? null : sha.digest();
    }

    /** A private copy that is opened leaves the note alone: the calculator keeps the name it had. */
    static void isOpen(Context context, String name, byte[] content) {
        if (isPrivate(context, name)) return;
        knownName = name;
        knownContent = content == NOT_READ ? null : content;
        cutContent = null;
        note(context).apply();
    }

    private static SharedPreferences notes(Context context) {
        return context.getSharedPreferences("state-content-" + Family.id(), Context.MODE_PRIVATE);
    }

    static SharedPreferences.Editor note(Context context) {
        return notes(context).edit().putString("name", knownName).putString("content", text(knownContent)).putString("cut", text(cutContent));
    }

    private static String text(byte[] content) {
        return content == null ? null : Base64.encodeToString(content, Base64.NO_WRAP);
    }

    private static byte[] bytes(String text) {
        return text == null ? null : Base64.decode(text, Base64.NO_WRAP);
    }

    private static void readNote(Context context) {
        if (knownName != null) return;
        SharedPreferences notes = notes(context);
        knownName = notes.getString("name", null);
        knownContent = bytes(notes.getString("content", null));
        cutContent = bytes(notes.getString("cut", null));
    }

    /** The file now has a part of the new content, or the earlier one again. */
    private static void wasCutShort(Context context, String name) {
        if (!name.equals(knownName)) return;
        byte[] now = digest(context, name);
        cutContent = now == NOT_READ ? null : now;
        note(context).apply();
    }

    /**
     * Has another app changed the file since? Its content says so; the time of a provider does not. After a save of our own
     * that was cut short it may also be what that has left. A file is noted when it is read, so one without a note is not taken for unchanged.
     */
    static int compare(Context context, String name) {
        readNote(context);
        byte[] now = digest(context, name);
        if (now == null) return UNCHANGED;          // nothing in it to lose
        if (now == NOT_READ || knownContent == null || !name.equals(knownName)) return UNKNOWN;
        return MessageDigest.isEqual(now, knownContent) || cutContent != null && MessageDigest.isEqual(now, cutContent)
                ? UNCHANGED : CHANGED;
    }

    /** The private copy may only go when everything is in the document. */
    private static void verify(Context context, String name, FileDescriptor fd, byte[] content) throws IOException {
        byte[] written;
        try {
            Os.lseek(fd, 0, OsConstants.SEEK_SET);
            MessageDigest sha = sha();
            byte[] buffer = new byte[BUFFER_SIZE];
            for (int n; (n = Os.read(fd, buffer, 0, buffer.length)) > 0; ) sha.update(buffer, 0, n);
            written = sha.digest();
        } catch (ErrnoException e) {
            written = digest(context, name);        // a provider whose file for writing cannot be read
        }
        if (!MessageDigest.isEqual(written, content)) throw new IOException("The document is not as it was written");
    }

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
        byte[] key = sha().digest(name.getBytes(StandardCharsets.UTF_8));
        StringBuilder filename = new StringBuilder("emu" + Family.id().substring(1) + "-recovery-");
        for (byte value : key) {
            filename.append(Character.forDigit((value & 0xff) >>> 4, 16));
            filename.append(Character.forDigit(value & 0xf, 16));
        }
        return new File(context.getNoBackupFilesDir(), filename.toString());
    }

    static boolean hasRecovery(Context context, String name) {
        return isProvider(name) && recoveryFile(context, name).length() > 0;
    }

    /** The private copy to be opened in place of this document; null if the document is complete. */
    static String recoveryPath(Context context, String name) {
        if (!hasRecovery(context, name)) return null;
        File recovery = recoveryFile(context, name);
        try (InputStream document = new BufferedInputStream(
                     new ParcelFileDescriptor.AutoCloseInputStream(openProvider(context, name, "r")));
             InputStream copy = new BufferedInputStream(new FileInputStream(recovery))) {
            int value, other;
            do {
                value = copy.read();
                other = document.read();
            } while (value == other && value != -1);
            // The save was cut short after its last byte: there is nothing to recover.
            if (value == other && recovery.delete()) return null;
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "Could not compare the document with its copy", e);
        }
        return recovery.getPath();
    }

    /** After a successful recovery the private state belongs to an unnamed calculator. A later
     * Open must be able to reach the provider's own version again. Never discard the only copy. */
    static boolean takeRecovery(Context context, String name) {
        if (!hasRecovery(context, name)) return false;
        File recovery = recoveryFile(context, name);
        if (UnsavedState.makeRoom(context) && recovery.renameTo(UnsavedState.file(context))) {
            UnsavedState.known(true);
            syncCommittedDirectory(recovery.getParentFile());
        } else {
            Log.w(TAG, "Could not move the recovery copy");
        }
        return true;
    }

    static ParcelFileDescriptor openRead(Context context, String name) throws IOException {
        if (isProvider(name)) {
            File recovery = recoveryFile(context, name);
            if (recovery.length() > 0) {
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
        boolean unsaved = UnsavedState.isFile(context, name);
        if (unsaved && !UnsavedState.makeRoom(context)) return false;
        try {
            boolean provider = isProvider(name);
            File target = provider ? null : localFile(name).getCanonicalFile();
            File directory = provider ? context.getCacheDir() : target.getParentFile();
            if (Family.opensStateFromDescriptor()) {
                staged = File.createTempFile(".emu71-state-", ".tmp", directory);
            } else {
                File place = provider ? recoveryFile(context, name) : target;
                staged = new File(place.getParentFile(), "." + place.getName() + ".tmp");
                staged.delete();
                if (!NativeLib.writeStateToPath(staged.getPath())) return false;
            }
            try (ParcelFileDescriptor pfd = ParcelFileDescriptor.open(staged, ParcelFileDescriptor.MODE_READ_WRITE)) {
                if (Family.opensStateFromDescriptor() && !NativeLib.writeStateToFd(pfd.getFd())) return false;
                FileDescriptor fd = pfd.getFileDescriptor();
                Os.lseek(fd, 0, OsConstants.SEEK_END);
                writeFully(fd, settingsTail, settingsTail.length);
                Os.fsync(fd);
            }
            byte[] content;
            try (InputStream in = new FileInputStream(staged)) {
                content = digest(in);
            }
            if (provider && !Family.opensStateFromDescriptor()) {
                saveWithCopy(context, name, staged, content);
            } else if (provider) {
                saveToProvider(context, name, staged, content);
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
                NativeLib.stateIsInPlace();
            }
            if (unsaved) UnsavedState.known(true);
            isOpen(context, name, content);
            if (Family.is28()) KeptOriginal.savedHere(context, name, content);
            return true;
        } catch (IOException | ErrnoException | RuntimeException e) {
            Log.w(TAG, "Could not save calculator state", e);
            wasCutShort(context, name);
            return false;
        } finally {
            if (staged != null) staged.delete();
        }
    }

    /** Emu28+, 42+, 48+: the new state is safe in the private copy before the first byte of the document changes. */
    private static void saveWithCopy(Context context, String name, File staged, byte[] content)
            throws IOException, ErrnoException {
        File recovery = recoveryFile(context, name);
        try (ParcelFileDescriptor pfd = openProvider(context, name, "rw")) {
            FileDescriptor fd = pfd.getFileDescriptor();
            // A document that cannot be written over at all is refused here, still as it was.
            Os.lseek(fd, 0, OsConstants.SEEK_SET);
            Os.write(fd, new byte[1], 0, 0);
            Os.rename(staged.getPath(), recovery.getPath());
            try {
                syncDirectory(recovery.getParentFile());
            } finally {
                NativeLib.stateIsInPlace();      // from here on the next start opens this state, whatever happens to the document
            }
            replaceContents(fd, recovery);
            verify(context, name, fd, content);
            pfd.checkError();
        }
        // After a failure the copy stays: the document may be half written.
        Os.remove(recovery.getPath());
        syncCommittedDirectory(recovery.getParentFile());
    }

    private static void saveToProvider(Context context, String name, File staged, byte[] content)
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
                verify(context, name, fd, content);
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
        try {
            Os.ftruncate(destination, length);
        } catch (ErrnoException e) {
            // Some providers cannot set a length. That is a fault only when old bytes are left behind the new ones.
            if (Os.fstat(destination).st_size != length) throw e;
            Log.w(TAG, "The document has the right length; its provider cannot set one", e);
        }
        try {
            Os.fsync(destination);
        } catch (ErrnoException e) {
            if (e.errno != OsConstants.EINVAL) throw e;
            Log.w(TAG, "The document was written; its provider cannot flush it", e);
        }
    }

    private static void writeFully(FileDescriptor fd, byte[] buffer, int count)
            throws ErrnoException, IOException {
        if (Os.write(fd, buffer, 0, count) != count) {
            throw new IOException("Short state file write");
        }
    }
}
