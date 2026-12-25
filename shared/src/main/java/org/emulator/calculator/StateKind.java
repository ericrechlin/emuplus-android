// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.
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

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.net.Uri;

import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;

/**
 * Which of the four calculator families saved a file, read from its first bytes ("Emu48 Document", ...), whatever
 * the file is called.
 */
public final class StateKind {
    private StateKind() {}

    /** "f28", "f42", "f48" or "f71"; null if the file does not begin like a saved calculator. */
    public static String of(String head) {
        if (head.startsWith("Emu28 Document")) return "f28";
        if (head.startsWith("Emu42 Document")) return "f42";
        if (head.startsWith("Emu48 Document") || head.startsWith("Emu38 Document")) return "f48";
        if (head.startsWith("Emu71 Document")) return "f71";
        return null;
    }

    public static String of(Context context, String url) throws IOException {
        Uri uri = Uri.parse(url);
        try (InputStream in = uri.getScheme() == null ? new FileInputStream(url)
                : context.getContentResolver().openInputStream(uri)) {
            if (in == null) throw new java.io.FileNotFoundException(url);
            byte[] head = new byte[16];
            int n = 0;
            while (n < head.length) {
                int r = in.read(head, n, head.length - n);
                if (r < 0) break;
                n += r;
            }
            return of(new String(head, 0, n, StandardCharsets.ISO_8859_1));
        }
    }

    /**
     * To be asked before the open calculator is closed for a file. True: the file is for this family, go on. False:
     * there is nothing more to do; a file of another family was sent to its calculator, and one that is not a saved
     * calculator or cannot be read got a message.
     *
     * @param data the answer of the file picker, which carries the permission for the file; or null
     */
    public static boolean isForThisFamily(Activity activity, String url, Intent data) {
        // A state file whose last save was interrupted is damaged, but the copy made before is opened instead.
        if (NativeLib.hasStateFileRecovery(url)) return true;
        String kind = null;
        try {
            kind = of(activity, url);
        } catch (IOException | RuntimeException e) {
            OpenableFile.tell(activity, e);
            return false;
        }
        if (Family.id().equals(kind)) return true;
        if (kind == null) {
            Utils.showAlert(activity, activity.getString(Utils.resId(activity, "string", "not_a_calculator_file")), true);
            return false;
        }
        Uri uri = Uri.parse(url);
        int access = Intent.FLAG_GRANT_READ_URI_PERMISSION;
        if (data != null) {
            // The permission ends with this activity unless it is kept, and the other calculator may close this one.
            Utils.makeUriPersistable(activity, data, uri);
            access |= data.getFlags() & Intent.FLAG_GRANT_WRITE_URI_PERMISSION;
        }
        activity.startActivity(new Intent(Intent.ACTION_VIEW, uri)
                .setClassName(activity, mainActivity(kind))
                .addFlags(access | Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP));
        return false;
    }

    private static String mainActivity(String kind) {
        String name = kind.equals("f28") ? "twenty.eight" : kind.equals("f42") ? "forty.two"
                : kind.equals("f48") ? "forty.eight" : "seventy.one";
        return "org.emulator." + name + ".MainActivity";
    }
}
