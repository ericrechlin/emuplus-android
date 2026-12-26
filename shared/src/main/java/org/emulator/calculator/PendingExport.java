// SPDX-License-Identifier: GPL-2.0-or-later

package org.emulator.calculator;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.util.Log;

import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.OutputStream;

/** The selection belongs to the current calculator. Capture its bytes before leaving it for the picker. */
public final class PendingExport {
    public interface Writer { boolean write(String path); }
    private static final String KEY = "pendingExport";
    private File staged;

    public boolean prepare(Context context, Writer writer) {
        discard();
        try {
            staged = File.createTempFile("export-", ".tmp", context.getCacheDir());
            if (writer.write(staged.getPath()) && staged.length() > 0) return true;
        } catch (IOException | RuntimeException e) {
            Log.w("PendingExport", "Could not prepare the export", e);
        }
        discard();
        return false;
    }

    public void save(Bundle state) {
        if (staged != null) state.putString(KEY, staged.getName());
    }

    public void restore(Context context, Bundle state) {
        if (state != null && state.containsKey(KEY)) staged = new File(context.getCacheDir(), state.getString(KEY));
    }

    public boolean finish(Context context, int result, Intent data) {
        try {
            if (result != Activity.RESULT_OK) return true;
            if (data == null || data.getData() == null || staged == null || staged.length() == 0) return false;
            try (FileInputStream in = new FileInputStream(staged);
                 OutputStream out = context.getContentResolver().openOutputStream(data.getData(), "wt")) {
                if (out == null) return false;
                byte[] bytes = new byte[16384];
                for (int n; (n = in.read(bytes)) != -1;) out.write(bytes, 0, n);
            }
            return true;
        } catch (IOException | RuntimeException e) {
            Log.w("PendingExport", "Could not write the selected file", e);
            return false;
        } finally {
            discard();
        }
    }

    private void discard() {
        if (staged != null && staged.exists() && !staged.delete())
            Log.w("PendingExport", "Could not remove the temporary file");
        staged = null;
    }
}
