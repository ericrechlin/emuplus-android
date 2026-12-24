package org.emulator.calculator;

/** What became of a save: the calculator is written together with its Android settings, or without them. */
public enum StateSave {
    SAVED, STATE_FAILED, SETTINGS_FAILED;

    /**
     * @param noted  the calculator has this document now, with its settings or without them
     * @param saved  all of it is saved: what waited for this goes on
     */
    public static StateSave finish(int nativeResult, boolean withSettings, Runnable noted, Runnable saved) {
        if (nativeResult == 0) return STATE_FAILED;
        noted.run();
        if (!withSettings) return SETTINGS_FAILED;
        saved.run();
        return SAVED;
    }
}
