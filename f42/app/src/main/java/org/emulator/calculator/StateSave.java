package org.emulator.calculator;

import android.content.ContentResolver;
import android.net.Uri;
import android.util.Log;

import java.io.FileOutputStream;
import java.io.IOException;
import java.io.OutputStream;

/** A calculator save consists of the native document followed by its Android settings. */
public enum StateSave {
    SAVED, STATE_FAILED, SETTINGS_FAILED;

    public static StateSave finish(int nativeResult, Settings settings, ContentResolver resolver,
                                   String url, Runnable onSaved) {
        return finish(nativeResult, nativeResult != 0 ? settings.stateFileTail() : null,
                () -> resolver.openOutputStream(Uri.parse(url), "wa"), onSaved);
    }

    interface Destination {
        OutputStream open() throws IOException;
    }

    static StateSave finish(int nativeResult, byte[] tail, Destination destination, Runnable onSaved) {
        if (nativeResult == 0) return STATE_FAILED;
        if (tail == null) return SETTINGS_FAILED;
        try (OutputStream output = destination.open()) {
            if (output == null) return SETTINGS_FAILED;
            output.write(tail);
            output.flush();
            if (output instanceof FileOutputStream) {
                try {
                    ((FileOutputStream) output).getFD().sync();     // the whole file: an older copy may be removed after this
                } catch (IOException notPossibleHere) {
                    Log.w("StateSave", "The state file was written but not flushed", notPossibleHere);
                }
            }
        } catch (IOException | SecurityException | IllegalArgumentException | IllegalStateException e) {
            e.printStackTrace();
            return SETTINGS_FAILED;
        }
        onSaved.run();
        return SAVED;
    }
}
