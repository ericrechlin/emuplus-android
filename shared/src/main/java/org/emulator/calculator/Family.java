// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

package org.emulator.calculator;

import android.app.Application;
import android.os.Build;

import java.io.FileInputStream;
import java.io.IOException;

/**
 * Which calculator family this process runs: "f28", "f42", "f48" or "f71" (Emu28+, Emu42+, Emu48+, Emu71+), or ""
 * in the launcher process. Each family has its own Android process (":f48" and so on), loads only its own native
 * library, and keeps its own settings file; the shared classes ask here when the families differ.
 */
public final class Family {
    private static String id = "";

    private Family() {}

    /** Called by EmuApplication before any other class of the process is used. */
    static void init(Application app) {
        String name = processName(app);
        int colon = name.lastIndexOf(':');
        String suffix = colon >= 0 ? name.substring(colon + 1) : "";
        id = suffix.matches("f(28|42|48|71)") ? suffix : "";
        if (id.isEmpty()) {
            // A test build (-PtestFamily=f48) runs one family in the app's only process and says which.
            try {
                android.os.Bundle meta = app.getPackageManager()
                        .getApplicationInfo(app.getPackageName(), android.content.pm.PackageManager.GET_META_DATA).metaData;
                String named = meta == null ? "" : String.valueOf(meta.get("org.emuplus.family"));
                if (named.matches("f(28|42|48|71)")) id = named;
            } catch (android.content.pm.PackageManager.NameNotFoundException ignored) {
            }
        }
    }

    private static String processName(Application app) {
        if (Build.VERSION.SDK_INT >= 28) return Application.getProcessName();
        try (FileInputStream in = new FileInputStream("/proc/self/cmdline")) {
            byte[] buffer = new byte[256];
            int n = in.read(buffer);
            int end = 0;
            while (end < n && buffer[end] != 0) end++;
            return new String(buffer, 0, end, java.nio.charset.StandardCharsets.UTF_8);
        } catch (IOException e) {
            return app.getPackageName();
        }
    }

    /** "f28", "f42", "f48", "f71", or "" in the launcher process. */
    public static String id() { return id; }

    /** The native library of this family, without "lib" and ".so". */
    public static String libraryName() { return "native-" + id; }

    public static boolean is28() { return id.equals("f28"); }
    public static boolean is42() { return id.equals("f42"); }
    public static boolean is48() { return id.equals("f48"); }
    public static boolean is71() { return id.equals("f71"); }

    /** Emu71+ hands state files to the core as file descriptors; the other cores open them by path. */
    public static boolean opensStateFromDescriptor() { return is71(); }

    /** The name of a resource that differs between the families (it carries the family as a prefix). */
    static String resourceName(String name) { return id.isEmpty() ? name : id + "_" + name; }
}
