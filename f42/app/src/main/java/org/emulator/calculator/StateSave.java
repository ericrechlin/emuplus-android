package org.emulator.calculator;

/** What became of a save: the calculator is written together with its Android settings, or without them. */
public enum StateSave {
    SAVED, STATE_FAILED, SETTINGS_FAILED;

    public static StateSave finish(int nativeResult, boolean withSettings, Runnable onSaved) {
        if (nativeResult == 0) return STATE_FAILED;
        if (!withSettings) return SETTINGS_FAILED;
        onSaved.run();
        return SAVED;
    }
}
