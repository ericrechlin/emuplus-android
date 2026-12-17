package org.emulator.forty.eight;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.HashSet;
import java.util.Set;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/** Reads only the Global fields needed by the picker and flash copy. */
final class KmlMetadata {
    interface Source {
        InputStream open(String name) throws IOException;
    }

    private static final Pattern FIELD = Pattern.compile("(Title|Model|Rom|Include)\\s+\"([^\"]+)\"");
    String title;
    String model;
    String rom;

    static KmlMetadata read(String filename, Source source) throws IOException {
        KmlMetadata metadata = new KmlMetadata();
        if (!metadata.readGlobal(filename, source, new HashSet<>(), false)
                || metadata.title == null || metadata.model == null) return null;
        return metadata;
    }

    private boolean readGlobal(String name, Source source, Set<String> active, boolean included)
            throws IOException {
        // Match KML_MAX_NESTING in KML.C. The root is not an include.
        if (active.size() > 32 || !active.add(name)) return false;
        try (InputStream input = source.open(name)) {
            if (input == null) return false;
            BufferedReader reader = new BufferedReader(new InputStreamReader(input, StandardCharsets.UTF_8));
            boolean global = included;
            String line;
            while ((line = reader.readLine()) != null) {
                line = line.trim();
                if (!global) {
                    if (line.startsWith("Global")) global = true;
                    continue;
                }
                if (line.startsWith("End")) return true;
                Matcher field = FIELD.matcher(line);
                if (!field.lookingAt()) continue;
                String value = field.group(2);
                switch (field.group(1)) {
                    case "Title": title = value; break;
                    case "Model": model = value; break;
                    case "Rom": rom = value; break;
                    case "Include":
                        if (!readGlobal(value, source, active, true)) return false;
                        break;
                }
            }
            // An included fragment ends at EOF. The script itself needs an End.
            return included;
        } finally {
            active.remove(name);
        }
    }
}
