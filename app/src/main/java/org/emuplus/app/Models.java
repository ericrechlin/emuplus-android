package org.emuplus.app;

import android.content.Context;
import android.content.Intent;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/** The calculators the app offers (assets/models.tsv) and the family that runs each of them. */
final class Models {
    /** The four families; each has its own Android process and its own main activity. */
    enum Family {
        F28("f28", "org.emulator.twenty.eight"),
        F42("f42", "org.emulator.forty.two"),
        F48("f48", "org.emulator.forty.eight"),
        F71("f71", "org.emulator.seventy.one");

        final String id;
        final String activityPackage;

        Family(String id, String activityPackage) {
            this.id = id;
            this.activityPackage = activityPackage;
        }

        static Family of(String id) {
            for (Family f : values()) if (f.id.equals(id)) return f;
            return null;
        }
    }

    static final class Model {
        final String group, name, script;
        /** The kind of calculator after the name ("RPN Programmable"); empty for none. */
        final String description;
        final Family family;
        /** A version of another model (New Style, Recessed Bezel ...): not in the model list, a faceplate of the base model (Change KML Script). */
        final boolean variant;

        Model(String group, String name, Family family, String script, String description, boolean variant) {
            this.group = group;
            this.name = name;
            this.description = description;
            this.family = family;
            this.script = script;
            this.variant = variant;
        }
    }

    /** Sent to a family's main activity to start a new calculator with a faceplate script. */
    static final String ACTION_NEW_FACE = "org.emuplus.action.NEW_FACE";
    static final String EXTRA_SCRIPT = "script";

    private Models() {}

    static List<Model> load(Context context) throws IOException {
        try (InputStream in = context.getAssets().open("models.tsv")) {
            return parse(new BufferedReader(new InputStreamReader(in, StandardCharsets.UTF_8)));
        }
    }

    /** The lines of models.tsv: group, name, family, script, the description (may be empty) and, for a version of another model, "variant". */
    static List<Model> parse(BufferedReader in) throws IOException {
        List<Model> models = new ArrayList<>();
        for (String line; (line = in.readLine()) != null; ) {
            if (line.isEmpty() || line.startsWith("#")) continue;
            String[] f = line.split("\t");
            Family family = f.length >= 4 ? Family.of(f[2]) : null;
            boolean variant = f.length >= 5 && (f[4].equals("variant") || f.length >= 6 && f[5].equals("variant"));
            String description = f.length >= 5 && !f[4].equals("variant") ? f[4].trim() : "";
            if (family != null) models.add(new Model(f[0], f[1], family, f[3], description, variant));
        }
        return models;
    }

    /** The models of the list: the main version of each calculator. */
    static List<Model> mainVersions(List<Model> all) {
        List<Model> main = new ArrayList<>();
        for (Model m : all) if (!m.variant) main.add(m);
        return main;
    }

    /** Opens a family's main activity: it restores the calculator that was open in it. */
    static Intent open(Context context, Family family) {
        return new Intent().setClassName(context, family.activityPackage + ".MainActivity");
    }

    /** Opens a family's main activity with a new calculator of the given model. */
    static Intent openNew(Context context, Model model) {
        return open(context, model.family).setAction(ACTION_NEW_FACE).putExtra(EXTRA_SCRIPT, model.script)
                .addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP);
    }

    /** The family of the calculator that was in front last (written by the family's process), or null. */
    static Family lastFamily(Context context) {
        File file = new File(context.getFilesDir(), "last-family");
        if (!file.isFile()) return null;
        try (FileInputStream in = new FileInputStream(file)) {
            byte[] b = new byte[8];
            int n = in.read(b);
            return n > 0 ? Family.of(new String(b, 0, n, StandardCharsets.UTF_8).trim()) : null;
        } catch (IOException e) {
            return null;
        }
    }
}
