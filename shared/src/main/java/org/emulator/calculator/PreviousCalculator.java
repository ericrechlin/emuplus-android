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

    /** False: there is no copy of the open calculator, as when the storage is full. */
    private boolean keep(Context context) {
        name = null;
        EngineOwner.nameFaceplateAgain();
        String current = NativeLib.getCurrentFilename();
        if (!NativeLib.keepState(file(context).getAbsolutePath())) return false;
        name = current == null ? "" : current;
        token = OpenCalculator.token();
        return true;
    }

    /**
     * Do not close the calculator until we have a copy or the user has chosen to do without it.
     * @param stays the user has chosen Cancel: the calculator goes on
     */
    public void beforeOpen(Context context, String url, Runnable open, Runnable stays) {
        if (NativeLib.isDocumentAvailable()) {
            if (!keep(context)) {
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
                            if (dialog != warning) return;
                            cancelOpen();
                            stays.run();
                        })
                        .show();
                return;
            }
        } else if (!isKept(context, url)) {
            name = null;
        }
        open.run();
    }

    /**
     * A new activity in the running app could not open the last file: the calculator in the engine comes back.
     * @param stays there is no room for a copy of it: it goes on as it is, without a file, until the user saves it
     */
    public void showAgain(Context context, androidx.core.util.Consumer<String> open, Runnable stays) {
        if (!NativeLib.isDocumentAvailable()) return;
        if (keep(context)) open.accept(file(context).getAbsolutePath());
        else {
            NativeLib.setStateFilename("");
            stays.run();
        }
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
