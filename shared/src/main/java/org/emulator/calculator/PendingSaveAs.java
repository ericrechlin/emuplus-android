// SPDX-License-Identifier: GPL-2.0-or-later

package org.emulator.calculator;

import android.app.Activity;
import android.os.Bundle;

/**
 * Save As must neither autosave over the old document nor lose edits while Android shows the picker.
 * Use the normal unnamed-calculator file until the answer arrives. If the task itself goes away,
 * even a fresh launch without the Bundle can recover the edits as an unnamed calculator.
 */
public final class PendingSaveAs {
    private static final String KEY = "saveAsDocument";
    private static final String COPY = "saveAsCopy";
    private String original;
    private byte[] copy;            // what the private file has for this request: another calculator may take the file meanwhile
    private boolean ready;

    public boolean begin(Activity activity) {
        if (!NativeLib.isDocumentAvailable() || !NativeLib.keepState(UnsavedState.file(activity).getAbsolutePath())) {
            failed(activity);
            return false;
        }
        original = NativeLib.getCurrentFilename();
        if (original == null) original = "";
        UnsavedState.withoutName(activity);
        copy = StateFile.digestOf(UnsavedState.file(activity));
        StateFile.note(activity).commit();
        ready = true;
        return true;
    }

    public boolean pending() {
        return original != null;
    }

    public void save(Bundle state) {
        if (!pending()) return;
        state.putString(KEY, original);
        state.putByteArray(COPY, copy);
    }

    public boolean restore(Bundle state) {
        original = state == null ? null : state.getString(KEY);
        copy = original == null ? null : state.getByteArray(COPY);
        return pending();
    }

    /**
     * Called only after opening the private file, before the picker can deliver its answer: the name of its calculator. Null
     * when that is not the calculator of this request any more; then the request is over.
     */
    public String reopened(Activity activity) {
        if (copy == null || !java.util.Arrays.equals(copy, StateFile.digestOf(UnsavedState.file(activity)))) {
            cancel();
            return null;
        }
        ready = true;
        return original;
    }

    public void cancel() {
        original = null;
        copy = null;
        ready = false;
    }

    public boolean finish(Activity activity) {
        if (!pending()) return false;       // another calculator is open, and the user has been told
        boolean ok = ready && NativeLib.isDocumentAvailable() && original.equals(NativeLib.getCurrentFilename());
        cancel();
        if (!ok) failed(activity);
        return ok;
    }

    private void failed(Activity activity) {
        Utils.showAlert(activity, activity.getString(R.string.message_save_as_failed), true);
    }
}
