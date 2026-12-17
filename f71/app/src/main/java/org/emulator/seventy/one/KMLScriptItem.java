package org.emulator.seventy.one;

import java.io.BufferedReader;
import java.io.IOException;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/** Metadata for the face chooser. The native parser executes the complete script. */
final class KMLScriptItem {
    private static final Pattern FIELD = Pattern.compile("^\\s*(Title|Model)\\s+\"([^\"]*)\"");
    final String filename;
    final String folder;
    final String title;
    final char model;

    private KMLScriptItem(String filename, String folder, String title, char model) {
        this.filename = filename;
        this.folder = folder;
        this.title = title;
        this.model = model;
    }

    static KMLScriptItem read(BufferedReader reader, String filename, String folder, String group)
            throws IOException {
        if (filename == null || filename.isEmpty()) return null;
        boolean global = false;
        String title = null;
        // The bundled Adaptive scripts declare the model in their shared Include.
        String model = group == null ? null : "T";
        String line;
        while ((line = reader.readLine()) != null) {
            String trimmed = line.trim();
            if (!global) {
                if (trimmed.startsWith("Global")) global = true;
            } else if (trimmed.startsWith("End")) {
                if (model == null || model.isEmpty()) return null;
                if (title == null || title.isEmpty()) title = filename;
                if (group != null) title = group + " · " + title;
                return new KMLScriptItem(filename, folder, title, model.charAt(0));
            } else {
                Matcher field = FIELD.matcher(line);
                if (!field.find()) continue;
                if ("Title".equals(field.group(1))) title = field.group(2);
                else model = field.group(2);
            }
        }
        return null;
    }
}
