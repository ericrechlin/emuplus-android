package org.emulator.calculator;

import org.junit.Test;

import java.util.Map;
import java.util.TreeMap;

import static org.junit.Assert.assertEquals;

public class FaceShortcutLabelsTest {
    @Test
    public void onlyCollidingModelsNeedQualifiers() {
        Map<String, FaceShortcutLabels> faces = new TreeMap<>();
        faces.put("28c", new FaceShortcutLabels("Adaptive · HP-28C", "real28c-adaptive.kml"));
        faces.put("49gp", new FaceShortcutLabels("Eric's Real HP 49g+, Adaptive", "real49gp-adaptive.kml"));
        faces.put("71b", new FaceShortcutLabels(
                "Adaptive · Eric's Real HP 71B, Adaptive (4:5 screen)", "real71b-adaptive.kml"));
        faces.put("custom", new FaceShortcutLabels(null, "custom.kml"));
        faces.put("adaptive", new FaceShortcutLabels("HP 50g, Adaptive", "real50g-adaptive.kml"));
        faces.put("photo", new FaceShortcutLabels("Photo · Eric's Real HP 50g, Photo", "real50g-l.kml"));
        faces.put("photo-copy", new FaceShortcutLabels("HP 50g, Photo", "custom.portrait.kml"));
        faces.put("landscape", new FaceShortcutLabels(
                "HP 50g, Adaptive Landscape (Compact)", "real50g-adaptive-landscape-compact.kml"));

        Map<String, String> labels = FaceShortcutLabels.resolve(faces);
        assertEquals("HP 28C", labels.get("28c"));
        assertEquals("HP 49g+", labels.get("49gp"));
        assertEquals("HP 71B", labels.get("71b"));
        assertEquals("custom", labels.get("custom"));
        assertEquals("HP 50g Adaptive", labels.get("adaptive"));
        assertEquals("HP 50g Photo", labels.get("photo"));
        assertEquals("HP 50g Photo 2", labels.get("photo-copy"));
        assertEquals("HP 50g Landscape Compact", labels.get("landscape"));

        faces.keySet().retainAll(java.util.Collections.singleton("photo"));
        assertEquals("HP 50g", FaceShortcutLabels.resolve(faces).get("photo"));
    }
}
