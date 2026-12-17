package org.emulator.twenty.eight;

import java.io.File;
import java.io.IOException;
import java.util.Objects;

final class CalculatorLaunch {
    enum FaceAction { KEEP, SWITCH, NEW }

    static FaceAction shortcut(char currentModel, String currentScript, String currentFolder,
                               String model, String script, String folder) {
        if (currentModel != model.charAt(0)) return FaceAction.NEW;
        if (script.equals(currentScript) && Objects.equals(folder, currentFolder)) return FaceAction.KEEP;
        return FaceAction.SWITCH;
    }

    static File createPrivateState(File dir) throws IOException {
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("Cannot create states directory");
        // Closing a document clears lastDocument, but its file still belongs to the user.
        File file = new File(dir, "HP-28C.e28c");
        for (int n = 2; !file.createNewFile(); n++)
            file = new File(dir, "HP-28C (" + n + ").e28c");
        return file;
    }
}
