// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;

/**
 * The family of the calculator that was in front last: the icon of the app opens it again. With a full storage the
 * name that is there has to stay, so it is never written over: a new one is written beside it and takes its place
 * when it is complete.
 */
public final class LastFamily {
    private LastFamily() {}

    public static void note(File file, String family) {
        byte[] name = family.getBytes(StandardCharsets.UTF_8);
        if (holds(file, name)) return;
        File next = new File(file.getPath() + "." + family);    // each family has its own process
        try (FileOutputStream out = new FileOutputStream(next)) {
            out.write(name);
            out.getFD().sync();
        } catch (IOException e) {
            next.delete();
            return;
        }
        if (!next.renameTo(file)) next.delete();
    }

    private static boolean holds(File file, byte[] name) {
        if (file.length() != name.length) return false;
        try (FileInputStream in = new FileInputStream(file)) {
            byte[] there = new byte[name.length];
            return in.read(there) == name.length && Arrays.equals(there, name);
        } catch (IOException e) {
            return false;
        }
    }
}
