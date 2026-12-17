package org.emulator.calculator;

import static org.junit.Assert.assertEquals;

import android.net.Uri;

import org.emulator.seventy.one.MainActivity;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/** Reads the running calculator's saved state: the internal display text after File, Save. */
final class SavedState {
    private SavedState() {}

    private static byte[] read(MainActivity a, Uri uri) {
        try (InputStream in = a.getContentResolver().openInputStream(uri); ByteArrayOutputStream out = new ByteArrayOutputStream()) {
            byte[] b = new byte[4096]; int n;
            while ((n = in.read(b)) != -1) out.write(b, 0, n);
            return out.toByteArray();
        } catch (IOException e) {
            throw new AssertionError(e);
        }
    }

    private static int le32(byte[] b, int p) { return ByteBuffer.wrap(b, p, 4).order(ByteOrder.LITTLE_ENDIAN).getInt(); }

    /** Offset of the chipset: after the signature, the KML name and the chipset size. */
    private static int chip(byte[] state) {
        int n = le32(state, 16); assertEquals(37024, le32(state, 20 + n)); return 24 + n;
    }

    static byte[] save(MainActivity a) {
        assertEquals(1, NativeLib.onFileSave());
        return read(a, Uri.parse(NativeLib.getCurrentFilename()));
    }

    /** The text of the internal display, from the saved chipset. */
    static String display(byte[] state) {
        int pos = chip(state) + 384; StringBuilder s = new StringBuilder();
        for (int i = 0; i < 96; i++) {
            int c = (state[pos + 2 * i] & 15) | ((state[pos + 2 * i + 1] & 15) << 4);
            if (c == 0) break; s.append((char) c);
        }
        return s.toString().trim();
    }
}
