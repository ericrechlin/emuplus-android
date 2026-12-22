package org.emulator.forty.two;

import android.content.Context;
import android.content.pm.PackageManager;
import android.content.res.AssetManager;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.List;

/** Materializes the flat packages for the desktop renderer, which opens fonts by path. */
final class BundledSkins {
    static final String PHOTO = "org.emuplus.photos";
    static final String PHOTO_FOLDER = "assets/photofaces/";
    private static final String PHOTO_ASSETS = "f42/";   // our folder in the photo package
    private final Context app;
    private Context photo;

    BundledSkins(Context app) { this.app = app; }

    private static File install(Context source, String prefix, File root) throws IOException, PackageManager.NameNotFoundException {
        String version = Long.toString(source.getPackageManager()
                .getPackageInfo(source.getPackageName(), 0).lastUpdateTime);
        File target = new File(root, version);
        if (target.isDirectory()) return target;
        if (!root.isDirectory() && !root.mkdirs()) throw new IOException(root.toString());
        File temp = new File(root, version + ".tmp");
        if (!temp.isDirectory() && !temp.mkdir()) throw new IOException(temp.toString());
        AssetManager assets = source.getAssets();
        byte[] buffer = new byte[65536];
        for (String name : assets.list(prefix + "calculators")) {
            try (InputStream in = assets.open(prefix + "calculators/" + name);
                 OutputStream out = new FileOutputStream(new File(temp, name))) {
                for (int n; (n = in.read(buffer)) != -1;) out.write(buffer, 0, n);
            }
        }
        if (!temp.renameTo(target)) throw new IOException(target.toString());
        return target;
    }

    private static void removeOldVersions(File root, File current) {
        File[] versions = root.listFiles();
        if (versions == null) return;
        for (File version : versions) {
            if (version.equals(current)) continue;
            File[] files = version.listFiles();
            if (files != null) for (File file : files) file.delete();
            version.delete();
        }
    }

    void refresh() throws IOException {
        PackageManager packages = app.getPackageManager();
        try {
            File adaptiveCache = new File(app.getNoBackupFilesDir(), "adaptive");
            File photoCache = new File(app.getNoBackupFilesDir(), "photo");
            File main = install(app, "", adaptiveCache);
            photo = null;
            File photos = null;
            if (packages.checkSignatures(app.getPackageName(), PHOTO) == PackageManager.SIGNATURE_MATCH) {
                try {
                    Context signed = app.createPackageContext(PHOTO, 0);
                    photos = install(signed, PHOTO_ASSETS, photoCache);
                    photo = signed;
                } catch (PackageManager.NameNotFoundException removedDuringInstall) {
                    photos = null;
                }
            }
            org.emulator.calculator.NativeLib.setSkinRoots(main.getPath(), photos == null ? "" : photos.getPath());
            removeOldVersions(adaptiveCache, main);
            removeOldVersions(photoCache, photos);
        } catch (PackageManager.NameNotFoundException e) {
            throw new IOException(e);
        }
    }

    void list(List<KMLScriptItem> list) throws IOException {
        read(app, list, false);
        if (photo != null) read(photo, list, true);
    }

    private static void read(Context source, List<KMLScriptItem> list, boolean photo) throws IOException {
        try (BufferedReader in = new BufferedReader(new InputStreamReader(
                source.getAssets().open((photo ? PHOTO_ASSETS : "") + "catalog.tsv"), StandardCharsets.UTF_8))) {
            for (String line; (line = in.readLine()) != null;) {
                String[] fields = line.split("\t", 3);
                list.add(new KMLScriptItem(fields[0], photo ? PHOTO_FOLDER : null,
                        (photo ? "Photo · " : "Adaptive · ") + fields[2], fields[1]));
            }
        }
    }
}
