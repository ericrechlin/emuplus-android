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

import android.app.AlertDialog;
import android.content.Context;
import android.util.Log;

import java.io.File;

/**
 * The calculator that is closed to open a file. It is kept in a private file until the other one is there, so that
 * it comes back as it was when the file turns out to be damaged.
 */
public final class PreviousCalculator {
    /** The state file of the kept calculator, "" for one that was never saved; null: nothing is kept. */
    private String name;
    private String token;
    private AlertDialog warning;
    private String pending;

    private static File file(Context context) {
        return new File(context.getNoBackupFilesDir(), "previous-" + Family.id() + ".state");
    }

    /** An answer to a previous Open cannot be used for another calculator or another file. */
    public void cancelOpen() {
        AlertDialog dialog = warning;
        if (dialog == null) return;
        warning = null;
        OpenableFile.cancelCopy(dialog.getContext(), pending);
        pending = null;
        dialog.dismiss();
    }

    /** Do not close the calculator until we have a copy or the user has chosen to do without it. */
    public void beforeOpen(Context context, String url, Runnable open) {
        if (NativeLib.isDocumentAvailable()) {
            name = null;
            String current = NativeLib.getCurrentFilename();
            if (!NativeLib.keepState(file(context).getAbsolutePath())) {
                pending = url;
                warning = new AlertDialog.Builder(context)
                        .setMessage(R.string.message_current_not_kept)
                        .setNegativeButton(android.R.string.cancel, null)
                        .setPositiveButton(R.string.open_without_copy, (dialog, which) -> {
                            if (dialog != warning) return;
                            warning = null;
                            pending = null;
                            open.run();
                        })
                        .setOnDismissListener(dialog -> {
                            if (dialog == warning) cancelOpen();
                        })
                        .show();
                return;
            }
            name = current == null ? "" : current;
            token = OpenCalculator.token();
        } else if (!isKept(context, url)) {
            name = null;
        }
        open.run();
    }

    /**
     * A new activity in the running app could not open the last file: the calculator in the engine comes back.
     * The start has cleared the name of its faceplate, without which the copy could not be opened.
     */
    public void showAgain(Context context, String url, androidx.core.util.Consumer<String> open) {
        if (!NativeLib.isDocumentAvailable()) return;
        EngineOwner.nameFaceplateAgain();
        beforeOpen(context, url, () -> {
            String kept = afterFailureOf(context, url);
            if (kept != null) open.accept(kept);
        });
    }

    /** The address of the kept calculator, to be opened after this file failed; null if there is none. */
    public String afterFailureOf(Context context, String url) {
        return name == null || isKept(context, url) ? null : file(context).getAbsolutePath();
    }

    /** The name of the calculator just opened from this address: "" if it was never saved to a file. */
    public String nameOf(android.app.Activity context, String url) {
        if (StateFile.takeRecovery(context, url)) {
            new android.app.AlertDialog.Builder(context).setMessage(R.string.message_open_recovery)
                    .setPositiveButton(android.R.string.ok, null).show();
            return "";
        }
        if (UnsavedState.isFile(context, url)) return UnsavedState.nameOf(context);
        if (isKept(context, url)) OpenCalculator.is(token);
        if (OpenableFile.isCopy(context, url) || KeptCalculator.isAside(context, url)) return "";
        return name != null && isKept(context, url) ? name : url;
    }

    /** A calculator is open again. */
    public void discard(Context context) {
        name = null;
        KeptCalculator.opened(context);
        File file = file(context);
        // It may be the kept calculator itself that is open again, still without a file of its own.
        if (file.isFile()) UnsavedState.keep(context);
        if (file.isFile() && !file.delete()) Log.w("PreviousCalculator", "Could not remove the old copy");
    }

    private static boolean isKept(Context context, String url) {
        return file(context).getAbsolutePath().equals(url);
    }
}
