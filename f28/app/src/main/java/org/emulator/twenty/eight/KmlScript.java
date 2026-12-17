package org.emulator.twenty.eight;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.Reader;
import java.util.HashSet;
import java.util.Iterator;
import java.util.List;
import java.util.Set;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/** The subset of a KML Global block used by the picker and state-file recovery. */
final class KmlScript {
    final String filename;
    final String folder;
    final String title;
    final String model;

    KmlScript(String filename, String folder, String title, String model) {
        this.filename = filename;
        this.folder = folder;
        this.title = title == null || title.trim().isEmpty() ? filename : title;
        this.model = model;
    }

    interface Source {
        Reader open(String name) throws IOException;
    }

    static KmlScript read(String name, String folder, Source source) throws IOException {
        Global global = new Global();
        if (!global.read(name, source, 0)) return null;
        // The core identifies the model by the first character of the field.
        if (global.model == null || global.model.isEmpty() || "CP".indexOf(global.model.charAt(0)) < 0)
            return null;
        return new KmlScript(name, folder, global.title, global.model);
    }

    private static final class Global {
        private static final Pattern FIELD = Pattern.compile("(Title|Model|Include)\\s+\"([^\"]*)\"");
        // Includes are read on the UI thread. Bound nesting and visit each file once.
        private final Set<String> visited = new HashSet<>();
        private String title, model;

        boolean read(String name, Source source, int depth) throws IOException {
            if (depth > 16 || !visited.add(name)) return false;
            try (BufferedReader reader = new BufferedReader(source.open(name))) {
                boolean inGlobal = depth > 0;
                String line;
                while ((line = reader.readLine()) != null) {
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
                        case "Title": title = value; break;
                        case "Model": model = value; break;
                        case "Include":
                            if (!read(value, source, depth + 1)) return false;
                            break;
                    }
                }
            }
            // Included fragments end at EOF. The enclosing Global needs an End.
            return depth > 0;
        }
    }

    /** One cursor per native OpenDocument. Each callback means the last choice failed. */
    static final class Fallback {
        private final Iterator<KmlScript> remaining;
        private final Set<String> tried = new HashSet<>();

        Fallback(List<KmlScript> scripts, String filename, String folder) {
            remaining = scripts.iterator();
            tried.add(folder + "\n" + filename);
        }

        KmlScript next(char model) {
            while (remaining.hasNext()) {
                KmlScript script = remaining.next();
                if (script.model.charAt(0) == model && tried.add(script.folder + "\n" + script.filename))
                    return script;
            }
            return null;
        }
    }
}
