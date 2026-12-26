package org.emulator.twenty.eight;

import android.content.Context;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.content.res.AssetManager;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.Arrays;
import java.util.HashSet;
import java.util.Set;

/** Install the trusted packages' flat KML trees for the native file and font loaders. */
final class BundledSkins {
    static final String PHOTO = "org.emuplus.photos";
    static final String DEFAULT = "real28c-adaptive.kml";
    private static final String STAMP = "installedSkins";
    private final Context context;
    final File directory;
    private long photoUpdate = -1;

    BundledSkins(Context context) throws IOException {
        this.context = context;
        directory = context.getDir("calculators", Context.MODE_PRIVATE);
        refresh(true);
    }

    void refresh(boolean first) throws IOException {
        PackageManager pm = context.getPackageManager();
        Context photo = null;
        long update = 0;
        if (pm.checkSignatures(context.getPackageName(), PHOTO) == PackageManager.SIGNATURE_MATCH) {
            try {
                photo = context.createPackageContext(PHOTO, 0);
                update = pm.getPackageInfo(PHOTO, 0).lastUpdateTime;
            } catch (PackageManager.NameNotFoundException ignored) {
                photo = null;
            }
        }
        if (!first && update == photoUpdate) return;
        // Copy only when either package changed since the last complete install.
        String stamp;
        try {
            stamp = pm.getPackageInfo(context.getPackageName(), 0).lastUpdateTime + "/" + update;
        } catch (PackageManager.NameNotFoundException e) {
            throw new IOException("Cannot read this package's install time", e);
        }
        SharedPreferences prefs = context.getSharedPreferences("bundledSkins", Context.MODE_PRIVATE);
        String[] present = directory.list();
        if (first && stamp.equals(prefs.getString(STAMP, null)) && present != null
                && Arrays.asList(present).contains(DEFAULT)) {
            photoUpdate = update;
            return;
        }
        Set<String> files = new HashSet<>();
        // The HP-28S scripts in the flat folder have the same names, but read Shift at a different address.
        install(context.getAssets(), "f28/calculators", files, first);
        install(context.getAssets(), "calculators", files, first);
        if (photo != null) install(photo.getAssets(), "f28/calculators", files, true);
        File[] installed = directory.listFiles();
        if (installed == null) throw new IOException("Cannot list installed skins");
        for (File file : installed) {
            if (!files.contains(file.getName()) && !file.delete())
                throw new IOException("Cannot remove " + file.getName());
        }
        photoUpdate = update;
        if (!prefs.edit().putString(STAMP, stamp).commit()) throw new IOException("Cannot record installed skins");
    }

    private void install(AssetManager assets, String folder, Set<String> files, boolean copy) throws IOException {
        String[] entries = assets.list(folder);
        if (entries == null) throw new IOException("Cannot list calculator assets");
        Arrays.sort(entries);
        byte[] buf = new byte[32768];
        for (String name : entries) {
            if (!files.add(name) || !copy) continue;
            File target = new File(directory, name);
            File tmp = File.createTempFile("asset-", ".tmp", directory);
            try {
                try (InputStream in = assets.open(folder + "/" + name);
                     FileOutputStream out = new FileOutputStream(tmp)) {
                    int count;
                    while ((count = in.read(buf)) != -1) out.write(buf, 0, count);
                }
                if (!tmp.renameTo(target)) throw new IOException("Cannot install " + name);
            } finally {
                if (tmp.exists()) tmp.delete();
            }
        }
    }
}
