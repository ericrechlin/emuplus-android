package org.emulator.calculator;

import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

final class FaceShortcutLabels {
    private static final Pattern MODEL = Pattern.compile("(?i)\\bHP[ -]*([0-9]+[a-z][a-z0-9]*\\+?)");
    private static final Pattern PREFIX = Pattern.compile("(?i)^(adaptive|photo)\\s*[-·–]\\s*");
    private static final Pattern RATIO = Pattern.compile("\\b[0-9]+:[0-9]+\\b");

    private final String model;
    private final String qualifier;

    FaceShortcutLabels(String title, String script) {
        String name = title == null || title.trim().isEmpty() ? script : title.trim();
        Matcher modelMatch = MODEL.matcher(name);
        model = modelMatch.find() ? "HP " + modelMatch.group(1)
                : PREFIX.matcher(name).replaceFirst("").replaceFirst("(?i)\\.kml$", "");
        String variant = (name + " " + script).toLowerCase(Locale.ROOT);
        Matcher ratio = RATIO.matcher(variant);
        if (variant.contains("photo")) {
            qualifier = variant.contains("cropped") ? "Photo Cropped" : "Photo";
        } else if (ratio.find()) {
            qualifier = ratio.group() + (variant.contains("compact") ? " Compact" : "");
        } else if (variant.contains("landscape")) {
            qualifier = variant.contains("compact") ? "Landscape Compact" : "Landscape";
        } else if (variant.contains("compact")) {
            qualifier = "Compact";
        } else if (variant.contains("adaptive")) {
            qualifier = "Adaptive";
        } else {
            qualifier = "";
        }
    }

    static Map<String, String> resolve(Map<String, FaceShortcutLabels> faces) {
        Map<String, Integer> counts = new HashMap<>();
        for (FaceShortcutLabels face : faces.values()) {
            Integer count = counts.get(face.model);
            counts.put(face.model, count == null ? 1 : count + 1);
        }
        Set<String> used = new HashSet<>(counts.keySet());
        Map<String, String> labels = new LinkedHashMap<>();
        for (Map.Entry<String, FaceShortcutLabels> entry : faces.entrySet()) {
            FaceShortcutLabels face = entry.getValue();
            String label = face.model;
            if (counts.get(face.model) > 1) {
                String qualified = face.qualifier.isEmpty() ? face.model : face.model + " " + face.qualifier;
                label = qualified;
                for (int number = 2; !used.add(label); number++) {
                    label = qualified + " " + number;
                }
            }
            labels.put(entry.getKey(), label);
        }
        return labels;
    }
}
