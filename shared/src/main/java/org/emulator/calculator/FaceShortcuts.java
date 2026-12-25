package org.emulator.calculator;

import android.app.ActivityManager;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ShortcutInfo;
import android.content.pm.ShortcutManager;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.drawable.Icon;
import android.os.Build;
import android.os.PersistableBundle;
import android.util.Log;

import androidx.annotation.RequiresApi;

import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import java.util.TreeMap;

public final class FaceShortcuts extends BroadcastReceiver {
    public static final String OPEN_FACE = "org.emulator.calculator.OPEN_FACE";
    public static final String EXTRA_KML = "kml";
    public static final String EXTRA_FOLDER = "folder";
    private static final String TITLE = "faceTitle";

    /** The face in the safe middle (66 of 108) of an adaptive icon, in the size the home screen of this device asks for. */
    @RequiresApi(Build.VERSION_CODES.O)
    public static Icon icon(Context context, Bitmap face) {
        ActivityManager manager = context.getSystemService(ActivityManager.class);
        int density = Math.max(context.getResources().getDisplayMetrics().densityDpi, manager == null ? 0 : manager.getLauncherLargeIconDensity());
        return Icon.createWithAdaptiveBitmap(picture(face, Math.max(108, Math.min(432, Math.round(108f * density / 160)))));
    }

    static Bitmap picture(Bitmap face, int size) {
        float scale = size * 66f / 108 / Math.max(face.getWidth(), face.getHeight());
        int width = Math.max(1, Math.round(face.getWidth() * scale)), height = Math.max(1, Math.round(face.getHeight() * scale));
        Bitmap small;
        if (width <= face.getWidth() && height <= face.getHeight()) {
            int[] points = new int[face.getWidth() * face.getHeight()];
            face.getPixels(points, 0, face.getWidth(), 0, 0, face.getWidth(), face.getHeight());
            small = Bitmap.createBitmap(AreaAverage.reduce(points, face.getWidth(), face.getHeight(), width, height),
                    width, height, Bitmap.Config.ARGB_8888);
        } else small = Bitmap.createScaledBitmap(face, width, height, true);
        Bitmap picture = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888);
        new Canvas(picture).drawBitmap(small, (size - width) / 2, (size - height) / 2, null);
        return picture;
    }

    @RequiresApi(Build.VERSION_CODES.O)
    public static boolean pin(Context context, ShortcutManager manager, String id, String script,
                              String title, Icon icon, Intent intent) {
        Map<String, FaceShortcutLabels> faces = labels(manager.getPinnedShortcuts());
        faces.put(id, new FaceShortcutLabels(title, script));
        ShortcutInfo shortcut = new ShortcutInfo.Builder(context, id)
                .setShortLabel(FaceShortcutLabels.resolve(faces).get(id))
                .setIcon(icon).setIntent(intent).setExtras(extras(title)).build();
        PendingIntent callback = PendingIntent.getBroadcast(context, 0,
                new Intent(context, FaceShortcuts.class), PendingIntent.FLAG_IMMUTABLE);
        return manager.requestPinShortcut(shortcut, callback.getIntentSender());
    }

    public static void refreshLabels(Context context) {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O) return;
        ShortcutManager manager = context.getSystemService(ShortcutManager.class);
        if (manager == null) return;
        try {
            List<ShortcutInfo> pinned = manager.getPinnedShortcuts();
            Map<String, String> labels = FaceShortcutLabels.resolve(labels(pinned));
            List<ShortcutInfo> updates = new ArrayList<>();
            for (ShortcutInfo shortcut : pinned) {
                String label = labels.get(shortcut.getId());
                if (label == null || label.contentEquals(shortcut.getShortLabel())) continue;
                updates.add(new ShortcutInfo.Builder(context, shortcut.getId())
                        .setShortLabel(label).setExtras(extras(title(shortcut))).build());
            }
            if (!updates.isEmpty()) manager.updateShortcuts(updates);
        } catch (RuntimeException ex) {
            Log.w("FaceShortcuts", "Could not refresh pinned face labels", ex);
        }
    }

    @Override
    public void onReceive(Context context, Intent intent) {
        refreshLabels(context);
    }

    /** True when one of this app's pinned shortcuts opens exactly this script and folder.
        MainActivity is exported, so an OPEN_FACE intent from elsewhere is ignored. */
    @RequiresApi(Build.VERSION_CODES.O)
    public static boolean isPinned(Context context, String script, String folder) {
        ShortcutManager manager = context.getSystemService(ShortcutManager.class);
        if (manager == null) return false;
        try {
            for (ShortcutInfo shortcut : manager.getPinnedShortcuts()) {
                Intent intent = shortcut.getIntent();
                if (shortcut.isEnabled() && intent != null && OPEN_FACE.equals(intent.getAction())
                        && script.equals(intent.getStringExtra(EXTRA_KML))
                        && folder.equals(intent.getStringExtra(EXTRA_FOLDER))) return true;
            }
        } catch (RuntimeException ex) {
            Log.w("FaceShortcuts", "Could not read pinned shortcuts", ex);
        }
        return false;
    }

    @RequiresApi(Build.VERSION_CODES.O)
    private static Map<String, FaceShortcutLabels> labels(List<ShortcutInfo> pinned) {
        Map<String, FaceShortcutLabels> faces = new TreeMap<>();
        for (ShortcutInfo shortcut : pinned) {
            Intent intent = shortcut.getIntent();
            if (!shortcut.isEnabled() || intent == null || !OPEN_FACE.equals(intent.getAction())) continue;
            String script = intent.getStringExtra(EXTRA_KML);
            if (script != null && !script.isEmpty()) {
                faces.put(shortcut.getId(), new FaceShortcutLabels(title(shortcut), script));
            }
        }
        return faces;
    }

    @RequiresApi(Build.VERSION_CODES.O)
    private static String title(ShortcutInfo shortcut) {
        PersistableBundle metadata = shortcut.getExtras();
        return metadata != null && metadata.containsKey(TITLE)
                ? metadata.getString(TITLE) : shortcut.getShortLabel().toString();
    }

    private static PersistableBundle extras(String title) {
        PersistableBundle metadata = new PersistableBundle();
        metadata.putString(TITLE, title);
        return metadata;
    }
}
