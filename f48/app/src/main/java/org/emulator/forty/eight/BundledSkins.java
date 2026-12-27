package org.emulator.forty.eight;

import android.content.Context;
import android.content.pm.PackageManager;
import android.content.res.AssetManager;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

/** Materializes the files named by a KML together, as required by the native face parser. */
final class BundledSkins {
    static final String PHOTO = "org.emuplus.photos";
    private static final String PHOTO_ASSETS = "f48/";   // our folder in the photo package

    static Context photo(Context app) {
        PackageManager pm = app.getPackageManager();
        if (pm.checkSignatures(app.getPackageName(), PHOTO) != PackageManager.SIGNATURE_MATCH) return null;
        try {
            return app.createPackageContext(PHOTO, 0);
        } catch (PackageManager.NameNotFoundException gone) {
            return null;
        }
    }

    static String root(Context app) {
        return new File(app.getFilesDir(), "skins").getPath() + "/";
    }

    static void list(Context app, Context pack, boolean photo, ArrayList<MainActivity.KMLScriptItem> items) throws IOException {
        if (pack == null) return;
        try (BufferedReader reader = new BufferedReader(new InputStreamReader(pack.getAssets().open(photo ? PHOTO_ASSETS + "skins.tsv" : "skins.tsv"), StandardCharsets.UTF_8))) {
            String line;
            while ((line = reader.readLine()) != null) {
                String[] fields = line.split("\t");
                if (fields.length < 7 || fields[0].isEmpty() || fields[1].isEmpty() || fields[2].isEmpty())
                    throw new IOException("Incomplete skin catalog entry in " + pack.getPackageName());
                MainActivity.KMLScriptItem item = new MainActivity.KMLScriptItem();
                item.filename = fields[0];
                item.title = (photo ? "Photo · " : "Adaptive · ") + fields[1].replace("Eric's Real ", "");
                item.model = fields[2];
                item.folder = root(app) + fields[5] + "/";
                item.rom = fields[3];
                item.firmware = fields[4];
                item.dependencies = Arrays.copyOfRange(fields, 6, fields.length);
                item.photo = photo;
                items.add(item);
            }
        }
    }

    /** The core calls the chooser again after every failed InitKML in one OpenDocument. */
    static final class Recovery {
        private final Set<MainActivity.KMLScriptItem> tried = new HashSet<>();
        private String requested;

        MainActivity.KMLScriptItem next(List<MainActivity.KMLScriptItem> items, char model, String savedName) {
            // The callback itself overwrites the current name. Keep the original for the
            // bundled catalog even if the custom folder has already offered alternatives.
            if (requested == null) requested = savedName;
            MainActivity.KMLScriptItem candidate = null, sameCalculator = null;
            String firmware = null;
            boolean ambiguous = false;
            for (MainActivity.KMLScriptItem item : items) {
                if (item.model == null || item.model.isEmpty() || item.model.charAt(0) != model) continue;
                if (item.firmware != null) {
                    if (firmware != null && !firmware.equals(item.firmware)) ambiguous = true;
                    firmware = item.firmware;
                }
                if (tried.contains(item)) continue;
                if (item.filename.equals(requested)) {
                    tried.add(item);
                    return item;
                }
                if (candidate == null) candidate = item;
                // the shortest name is the plain faceplate, not the compact or the landscape one
                if (calculator(item.filename).equals(calculator(requested))
                        && (sameCalculator == null || item.filename.length() < sameCalculator.filename.length())) sameCalculator = item;
            }
            // Another faceplate of the same calculator has its firmware too: the photo of a 50g
            // that is not installed gives way to the Adaptive 50g.
            if (sameCalculator != null) {
                tried.add(sameCalculator);
                return sameCalculator;
            }
            // A 49g+ and a 50g both use model Q. Let the folder chooser resolve
            // a missing script instead of silently switching firmware.
            if (ambiguous) return null;
            if (candidate != null) tried.add(candidate);
            return candidate;
        }

        /** The calculator in the name of a bundled faceplate: real50g of real50g-xxxl.kml. */
        private static String calculator(String filename) {
            int dash = filename == null ? -1 : filename.indexOf('-');
            return dash < 0 ? "" + filename : filename.substring(0, dash);
        }
    }

    /** Only previously extracted copies of a script still supplied by a trusted package.
     * A saved calculator uses the current catalog for these folders. Never walk a custom folder. */
    static void removeOld(File root, List<MainActivity.KMLScriptItem> items) {
        File[] installed = root.listFiles();
        if (installed == null) return;
        Set<String> current = new HashSet<>();
        for (MainActivity.KMLScriptItem item : items) current.add(new File(item.folder).getName());
        for (File dir : installed) {
            if (current.contains(dir.getName()) || !dir.getName().matches("[a-f0-9]{20}")) continue;
            try {
                if (!new File(root.getCanonicalFile(), dir.getName()).equals(dir.getCanonicalFile())) continue;
                File[] files = dir.listFiles();
                if (files == null || files.length == 0) continue;
                Set<String> names = new HashSet<>();
                for (File file : files) {
                    if (file.isFile() && file.canRead()) names.add(file.getName());
                }
                if (names.size() != files.length) continue;
                for (MainActivity.KMLScriptItem item : items) {
                    if (!names.contains(item.filename)) continue;
                    Set<String> expected = new HashSet<>(Arrays.asList(item.dependencies));
                    expected.add(item.rom);
                    if (!names.equals(expected)) continue;
                    // A partial deletion must never look like a complete installation after a downgrade.
                    File retired = new File(root, "retired-" + dir.getName());
                    if (!retired.exists() && dir.renameTo(retired)) {
                        for (String name : names) new File(retired, name).delete();
                        retired.delete();
                    }
                    break;
                }
            } catch (IOException ignored) {
                // If we cannot identify a folder, leave it alone.
            }
        }
    }

    static void prepare(Context app, MainActivity.KMLScriptItem item) throws IOException {
        if (item.dependencies == null) return; // Custom Storage Access Framework folder.
        Context pack = item.photo ? photo(app) : app;
        if (pack == null) throw new IOException("Photo Faceplates is no longer installed.");
        File target = new File(item.folder);
        if (target.isDirectory()) return;
        File parent = target.getParentFile();
        if (!parent.isDirectory() && !parent.mkdirs()) throw new IOException("Cannot create skin folder.");
        File temp = File.createTempFile("install-", ".tmp", parent);
        if (!temp.delete() || !temp.mkdir()) throw new IOException("Cannot prepare skin.");
        try {
            for (String name : item.dependencies) {
                copy(pack.getAssets(), (item.photo ? PHOTO_ASSETS : "") + "calculators/" + name, new File(temp, name));
            }
            File rom = new File(temp, item.rom);
            copy(app.getAssets(), "firmware/" + item.firmware, rom);
            if (!rom.setReadOnly()) throw new IOException("Cannot protect the bundled firmware.");
            if (!temp.renameTo(target) && !target.isDirectory()) throw new IOException("Cannot finish skin installation.");
        } finally {
            File[] left = temp.listFiles();
            if (left != null) for (File f : left) f.delete();
            temp.delete();
        }
    }

    private static void copy(AssetManager assets, String path, File output) throws IOException {
        try (InputStream in = assets.open(path); OutputStream out = new FileOutputStream(output)) {
            byte[] buffer = new byte[65536];
            int n;
            while ((n = in.read(buffer)) != -1) out.write(buffer, 0, n);
        }
    }
}
