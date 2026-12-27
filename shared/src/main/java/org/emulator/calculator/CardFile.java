// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import android.content.Context;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;
import android.util.Log;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileDescriptor;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.Map;

/**
 * Emu48+: the RAM card in port 2 has a file of its own, beside the state file. What the calculator has changed in it is
 * first written to a private copy (.new), together with what the file had before (.base), and only a save of the
 * calculator to its file writes it into the card file. The copy goes when the card file has everything. When the card
 * is plugged again before that, it is read from the copy.
 *
 * The card file is only written over as long as it has what was last read or written here, or what a write of our own
 * that was cut short has left (.cut is there from the first byte of a write to the last). Else another app has changed it.
 */
public final class CardFile {
    private static final String TAG = "CardFile";
    private static final int KEEP = 4;

    private static final class Card {
        byte[] onFile;      // what the file has, as far as we know
        byte[] kept;        // what the calculator had at its last save
        byte[] tried;       // what a write that failed was to write
        boolean changed;    // by another app
        boolean safe;       // the private copy has all of "kept"
        boolean notSeen;    // it was written, but its file does not show it yet: the copy stays
        boolean skipped;    // this open used the file without the outgoing calculator’s private edits
    }

    private static final Map<String, Card> cards = new LinkedHashMap<>();
    private static String name;         // of the card at the last save, null: none that can be written
    private static boolean failed;

    private CardFile() {}

    // Open has kept the outgoing calculator in case the file turns out to be damaged.
    // Its private card goes with that fallback only. A write cut short still needs its copy.
    private static final ThreadLocal<Card> outgoing = new ThreadLocal<>();

    public static int openOther(String url, String folder) {
        Card card;
        String previous;
        synchronized (CardFile.class) {
            previous = name;
            card = cards.get(previous);
            if (card != null && card.safe && !card.notSeen && !card.changed) outgoing.set(card);
        }
        try {
            int result = NativeLib.onFileOpen(url, folder);
            if (result > 0 && outgoing.get() != null) {
                synchronized (CardFile.class) {
                    Card opened = cards.get(previous);
                    if (opened != null && opened.skipped && !file(previous, ".cut").exists()
                            && Arrays.equals(card.kept, bytes(file(previous, ".new")))) drop(previous);
                }
            }
            return result;
        } finally {
            outgoing.remove();
        }
    }

    private static File file(String url, String kind) {
        return new File(EmuApplication.getContext().getNoBackupFilesDir(), "card-" + StateFile.key(url) + kind);
    }

    private static byte[] bytes(File file) {
        try {
            return file.isFile() ? Files.readAllBytes(file.toPath()) : null;
        } catch (IOException e) {
            Log.w(TAG, "Could not read the copy", e);
            return null;
        }
    }

    private static void write(File file, byte[] content) throws IOException {
        File part = new File(file.getPath() + ".tmp");
        try {
            try (FileOutputStream out = new FileOutputStream(part)) {
                out.write(content);
                out.getFD().sync();
            }
            if (!part.renameTo(file)) throw new IOException("Not renamed");
        } finally {
            part.delete();
        }
    }

    private static void drop(String url) {
        file(url, ".new").delete();         // first: without it the others mean nothing
        file(url, ".base").delete();
        file(url, ".cut").delete();
    }

    /** From the core, which has just read this file as the card: what to use instead, or null. */
    @SuppressWarnings("unused")
    private static synchronized byte[] wasRead(String url, byte[] content) {
        Card card = new Card();
        card.onFile = content;
        Card old = cards.remove(url);
        cards.put(url, card);
        if (cards.size() > KEEP) cards.remove(cards.keySet().iterator().next());
        byte[] copy = bytes(file(url, ".new"));
        if (copy == null) return null;
        if (Arrays.equals(copy, content)) {
            drop(url);
            return null;
        }
        byte[] before = bytes(file(url, ".base"));
        if (old != null && old == outgoing.get() && Arrays.equals(copy, old.kept)
                && Arrays.equals(content, before) && !file(url, ".cut").exists()) {
            card.skipped = true;
            return null;
        }
        if (before != null && copy.length == content.length && (Arrays.equals(content, before)
                || file(url, ".cut").isFile() && StateFile.isMix(content, copy, before))) return copy;
        // Another app has changed the file. The card is what is in it; ours is offered to the user.
        File aside;
        long number = System.currentTimeMillis();
        do aside = new File(EmuApplication.getContext().getNoBackupFilesDir(), "card-aside-" + number++ + ".bin"); while (aside.exists());
        if (file(url, ".new").renameTo(aside)) drop(url);
        return null;
    }

    /** From the core, with each save of the calculator, also a private one; null for no card that can be written. */
    @SuppressWarnings("unused")
    private static synchronized boolean keep(String url, byte[] content) {
        name = url;
        failed = false;
        if (url == null) return true;
        Card card = cards.get(url);
        if (card == null) {
            card = new Card();
            card.onFile = content;
            try {
                card.onFile = StateFile.bytes(EmuApplication.getContext(), url);
            } catch (IOException | RuntimeException e) {
                Log.w(TAG, "Could not read the card", e);
            }
            cards.put(url, card);
        }
        boolean there = card.kept != null && Arrays.equals(card.kept, content) && file(url, ".new").isFile();
        card.kept = content;
        if (Arrays.equals(content, card.onFile) && !card.notSeen) {
            drop(url);
            return card.safe = true;
        }
        if (there && card.safe) return true;
        card.safe = false;
        try {
            if (!file(url, ".base").isFile()) write(file(url, ".base"), card.onFile);
            write(file(url, ".new"), content);
            return card.safe = true;
        } catch (IOException e) {
            Log.w(TAG, "No copy of the card", e);
            failed = true;
            return false;
        }
    }

    /** The calculator was saved to its file, or the card is taken out: now its file gets what keep() was given. */
    static synchronized boolean save() {
        if (name == null) return true;
        Card card = cards.get(name);
        failed = false;
        if (card == null) return true;
        if (card.notSeen && isSeen(name, card.kept)) {
            card.notSeen = false;
            drop(name);
        }
        // Without a copy its file stays as it is.
        if (card.notSeen || !Arrays.equals(card.kept, card.onFile)) failed = !card.safe || !save(name, card);
        return !failed;
    }

    private static boolean isSeen(String url, byte[] content) {
        try {
            return Arrays.equals(StateFile.bytes(EmuApplication.getContext(), url), content);
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "The card cannot be read again", e);
            return false;
        }
    }

    private static boolean save(String url, Card card) {
        Context context = EmuApplication.getContext();
        byte[] before = null;
        try {
            try (ParcelFileDescriptor pfd = StateFile.openProvider(context, url, "rw")) {
                FileDescriptor fd = pfd.getFileDescriptor();
                byte[] there = StateFile.bytes(fd);
                if (there == null) there = StateFile.bytes(context, url);
                if (!Arrays.equals(there, card.onFile) && (card.tried == null || !StateFile.isMix(there, card.tried, card.onFile))) {
                    card.changed = true;
                    throw new IOException("Another app has changed the card");
                }
                before = there;
                card.tried = card.kept;
                if (!file(url, ".cut").createNewFile()) Log.w(TAG, "An earlier write was cut short");
                for (int done = 0; done < card.kept.length; ) {
                    int n = Os.pwrite(fd, card.kept, done, Math.min(1 << 16, card.kept.length - done), done);
                    if (n <= 0) throw new IOException("Short write");
                    done += n;
                }
                try {
                    Os.fsync(fd);
                } catch (ErrnoException e) {
                    if (e.errno != OsConstants.EINVAL) throw e;
                }
                byte[] back = StateFile.bytes(fd);
                if (back == null) back = StateFile.bytes(context, url);
                if (!Arrays.equals(back, card.kept)) throw new IOException("The card is not as it was written");
                pfd.checkError();
            }
            byte[] now = null;
            try {
                now = StateFile.bytes(context, url);
            } catch (IOException | RuntimeException e) {
                Log.w(TAG, "The card cannot be read again", e);     // but it was, while it was open
            }
            if (now != null && now.length != 0 && !Arrays.equals(now, card.kept) && !Arrays.equals(now, before)) {
                card.changed = true;
                throw new IOException("Another app has put another card there");
            }
            card.onFile = card.kept;
            card.tried = null;
            card.changed = false;
            card.notSeen = !Arrays.equals(now, card.kept);
            if (!card.notSeen) drop(url);
            return true;
        } catch (IOException | ErrnoException | RuntimeException e) {
            Log.w(TAG, "Could not save the card", e);
            if (before != null && !card.changed) cutShort(context, url, card, before);
            return false;
        }
    }

    /** What the write has left is ours to write over, now and after a new start. */
    private static void cutShort(Context context, String url, Card card, byte[] before) {
        try {
            byte[] left = StateFile.bytes(context, url);
            if (!StateFile.isMix(left, card.kept, before)) return;
            write(file(url, ".base"), left);
            card.onFile = left;
            card.tried = null;
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "What is left of the card is not known", e);
        }
    }

    @SuppressWarnings("unused")     // from the core
    private static boolean saveCard() {
        boolean ok = save();
        failed = false;         // the core tells it
        return ok;
    }

    /** After a private copy of the calculator: the card has something that is neither in its file nor in a copy. */
    static synchronized boolean isNotKept() {
        return failed;
    }

    /** True, once, after a save with which the card could not be written. */
    static synchronized boolean takeFailure() {
        boolean was = failed;
        failed = false;
        return was;
    }

    /**
     * Another calculator is open, or none, and the user did not want to save the one before: what it changed in its card
     * goes too, unless its file was cut short and needs it. Copies this run has not used stay for their calculator.
     */
    static synchronized void discardOthers() {
        String open = NativeLib.isDocumentAvailable() ? NativeLib.getPort2File() : null;
        for (java.util.Iterator<String> urls = cards.keySet().iterator(); urls.hasNext(); ) {
            String url = urls.next();
            if (url.equals(open)) continue;
            if (!file(url, ".cut").isFile()) drop(url);
            urls.remove();
        }
        if (open == null) name = null;
    }

    // ---- when another app has changed the card file

    /** The card in the open calculator cannot be saved to its file any more. */
    public static synchronized boolean isChanged() {
        Card card = name == null ? null : cards.get(name);
        return card != null && card.changed;
    }

    /** A card of ours that has no file any more, from an earlier run; or null. */
    public static File aside(Context context) {
        File[] files = context.getNoBackupFilesDir().listFiles((directory, file) -> file.startsWith("card-aside-") && file.endsWith(".bin"));
        if (files == null || files.length == 0) return null;
        Arrays.sort(files);
        return files[0];
    }

    /** To a file the user has chosen: the card set aside, or with null the one in the open calculator. */
    public static synchronized boolean saveAs(Context context, File aside, Uri to) {
        Card card = null;
        if (aside == null) {
            NativeLib.keepPort2Card();
            card = name == null ? null : cards.get(name);
        }
        byte[] content = aside != null ? bytes(aside) : card == null ? null : card.kept;
        if (content == null || name != null && aside == null && name.equals(to.toString())) return false;
        try {
            try (OutputStream out = context.getContentResolver().openOutputStream(to, "wt")) {
                if (out == null) return false;
                out.write(content);
            }
            if (!Arrays.equals(StateFile.bytes(context, to.toString()), content)) return false;
        } catch (IOException | RuntimeException e) {
            Log.w(TAG, "Could not save the card to a new file", e);
            return false;
        }
        if (aside != null) return aside.delete();
        // nothing of it is left for the old file
        card.onFile = card.kept;
        card.changed = false;
        card.tried = null;
        card.notSeen = false;
        drop(name);
        return true;
    }

    static byte[] readAll(InputStream in) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] buffer = new byte[1 << 16];
        for (int n; (n = in.read(buffer)) > 0; ) out.write(buffer, 0, n);
        return out.toByteArray();
    }
}
