package org.emulator.twenty.eight;

/** Continue a pending Close, New or Open after a direct save or a Save As result. */
final class DocumentSave {
    interface SaveCurrent {
        boolean save();
    }

    private final SaveCurrent current;
    private final Runnable pickDestination;
    private Runnable afterSaveAs;

    DocumentSave(SaveCurrent current, Runnable pickDestination) {
        this.current = current;
        this.pickDestination = pickDestination;
    }

    void save(boolean hasFilename, Runnable next) {
        if (hasFilename) {
            if (current.save() && next != null) next.run();
        } else {
            afterSaveAs = next;
            pickDestination.run();
        }
    }

    void finishSaveAs(boolean saved) {
        Runnable next = afterSaveAs;
        afterSaveAs = null;
        if (saved && next != null) next.run();
    }
}
