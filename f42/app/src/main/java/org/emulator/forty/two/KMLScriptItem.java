package org.emulator.forty.two;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

final class KMLScriptItem {
    final String filename, folder, title, model;

    KMLScriptItem(String filename, String folder, String title, String model) {
        this.filename = filename;
        this.folder = folder;
        this.title = title == null || title.isEmpty() ? filename : title;
        this.model = model == null ? "" : model;
    }

    interface Folder {
        InputStream open(String name) throws IOException;
    }

    static KMLScriptItem read(String name, String folder, Folder files) throws IOException {
        Global global = new Global();
        if (!global.read(name, files, 0)) return null;
        return new KMLScriptItem(name, folder, global.title, global.model);
    }

    // Only the Global block contributes to the picker. Its includes contain lines, not blocks.
    private static final class Global {
        private static final Pattern FIELD = Pattern.compile("(Title|Model|Include)\\s+\"([^\"]*)\"");
        private final Set<String> visited = new HashSet<>();
        private String title, model;

        boolean read(String name, Folder files, int depth) throws IOException {
            if (depth > 32 || !visited.add(name)) return false; // core's KML_MAX_NESTING
            InputStream stream = files.open(name);
            if (stream == null) return false;
            try (BufferedReader reader = new BufferedReader(new InputStreamReader(stream, StandardCharsets.UTF_8))) {
                boolean inGlobal = depth > 0;
                for (String line; (line = reader.readLine()) != null;) {
                    line = line.trim();
                    if (!inGlobal) {
                        inGlobal = line.startsWith("Global");
                        continue;
                    }
                    if (line.startsWith("End")) return true;
                    Matcher field = FIELD.matcher(line);
                    if (!field.lookingAt()) continue;
                    String value = field.group(2);
                    switch (field.group(1)) {
                        case "Include": read(value, files, depth + 1); break;
                        case "Title": if (title == null) title = value; break;
                        case "Model": if (model == null) model = value; break;
                    }
                }
                return depth > 0;
            }
        }
    }

    String directory() {
        return folder == null ? "assets/calculators/" : folder;
    }

    boolean matches(char type) {
        return !model.isEmpty() && model.charAt(0) == type;
    }

    /** The core asks again whenever a candidate fails to load, until we return no match. */
    static final class Recovery {
        private final Set<String> tried = new HashSet<>();

        boolean markTried(String folder, String filename) {
            return tried.add(folder + '\0' + filename);
        }

        KMLScriptItem next(List<KMLScriptItem> scripts, char type) {
            for (KMLScriptItem script : scripts) {
                if (script.matches(type) && markTried(script.directory(), script.filename))
                    return script;
            }
            return null;
        }
    }
}
