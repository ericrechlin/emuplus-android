package org.emulator.calculator;

import android.content.Context;
import android.content.SharedPreferences;

/**
 * The Large Screen of Emu71+: the choices of its menu and the programs, the HP-IL
 * drives and DOSLINK that go with it. The settings of the Windows program are kept by the
 * native side in memory; this class makes them last in the preferences of the app.
 */
public final class LargeScreen {
    static {
        System.loadLibrary(Family.libraryName());
    }

    // the order of the Windows menu
    public static final int[] SIZE_COLS = {40, 80, 80, 80, 80};
    public static final int[] SIZE_ROWS = {25, 25, 43, 50, 60};
    public static final int FONT_SPLEEN = 0, FONT_TERMINUS = 1, FONT_INCONSOLATA = 2, FONT_CUSTOM = 3,
            FONT_JETBRAINS_MONO = 4, FONT_CASCADIA_CODE = 5;
    /** The values of the fonts in the order of the menu. */
    public static final int[] FONT_VALUES = {FONT_SPLEEN, FONT_TERMINUS, FONT_INCONSOLATA,
            FONT_JETBRAINS_MONO, FONT_CASCADIA_CODE, FONT_CUSTOM};

    public static final int COMMAND_SIZE = 0, COMMAND_KEYBOARD = 1, COMMAND_HINTS = 2, COMMAND_DOS = 3,
            COMMAND_ORDER = 4, COMMAND_INTERNAL = 5;

    private static final String PREFS = "large_screen";
    private static final String[] DRIVE_KEYS = {"Drive1", "Drive1ReadOnly", "Drive1Size", "Drive2", "Drive2ReadOnly", "Drive2Size"};

    private LargeScreen() {}

    // ---- the native side (android-terminal.c, android-loadprog.c)
    public static native void setFilesDir(String path);
    public static native void setSettings(int size, int font, int keyboard, int order, boolean dos, boolean hints, boolean internal, String fontFile);
    public static native int[] getSettings();
    public static native String getFontFile();
    public static native boolean isActive();
    public static native int getSizeIndex();
    public static native int getKeyboard();
    public static native int getFont();
    public static native int getOrderItem();
    public static native boolean isDos();
    public static native boolean isHints();
    public static native boolean hintsAvailable();
    public static native boolean keyboardAvailable(int keyboard);
    /** Worker thread, never the UI thread. Returns 3 when the face was made anew: call finishReload() on the UI thread. */
    public static native int command(int kind, int value);
    public static native boolean isInternal();
    /** The UI thread, after command() returned 3. Returns 2 when the new face is in, 0 when it failed. */
    public static native int finishReload();
    /** Copy Screen on a Large Screen: the glass, glassWidth() x glassHeight(); 0 without one. */
    public static native int glassWidth();
    public static native int glassHeight();
    public static native boolean copyGlass(android.graphics.Bitmap bitmap);
    /** Copy Screen Text: the rows of the Large Screen, a line per row; null without one. */
    public static native String screenText();
    public static native boolean setFont(int font, String file);
    public static native void tick();
    /** Repaint counters (paints, GdiFlush repaints by thread, who marked the glass dirty), for tests. */
    public static native String counters();
    // onDraw() of the view: paints the glass when it changed
    public static native void paintIfDirty();
    public static native boolean dosKeyboard();
    /** What a key of the PC does on the HP-71B: buttons to press, negative to let go; null when it has none. */
    public static native int[] keySteps(int key, boolean shift, boolean ctrl);
    /** One of these steps. The slot is the holder of the button, for releaseKeys(). */
    public static native void button(int slot, int button, boolean down);
    /** The same for the key hint at (x, y); null when there is none. */
    public static native int[] hintSteps(int x, int y);
    public static native void releaseKeys();

    public static native void putSetting(String section, String key, String value);
    public static native String getSetting(String section, String key);
    public static native int loadProgram(String[] paths);
    public static native String paste(String text);
    public static native void cancelLoad();
    public static native void abandonLoad(boolean abandon);
    /** A Load Program selection attached a disk directly through the core. */
    public static native void loopChanged();
    public static native String mountDrive(int drive, String path, boolean readOnly);
    public static native String createDrive(int drive, String path, int sectors, String label);
    public static native void detachDrive(int drive);
    /** What the user is to be told of the image on a drive, once; null when there is nothing. */
    public static native String driveNews(int drive);
    public static native String[] driveStatus(int drive);
    public static native byte[] driveImage(int drive);
    public static native void flushDrives();
    public static native boolean doslinkSet(String in, String out);
    public static native String[] doslinkStatus();
    public static native void doslinkClearPointer();

    // ---- the settings that last
    private static SharedPreferences prefs(Context context) {
        return context.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
    }

    /** Before the first script is read: the choices of the last session go to the native side. */
    public static void restore(Context context) {
        SharedPreferences p = prefs(context);
        setFilesDir(context.getFilesDir().getAbsolutePath());
        setSettings(p.getInt("Size", -1), p.getInt("Font", FONT_SPLEEN), p.getInt("Keyboard", 0),
                p.getInt("DisplayOrder", 1), p.getBoolean("DosKeyboard", false), p.getBoolean("Hints", false),
                p.getBoolean("InternalScreen", true), p.getString("FontFile", ""));
        for (String key : DRIVE_KEYS) {
            String value = p.getString("HPILDrives." + key, null);
            if (value != null) putSetting("HPILDrives", key, value);
        }
        String in = p.getString("DoslinkIn", "");
        String out = p.getString("DoslinkOut", "");
        if (!in.isEmpty() || !out.isEmpty()) doslinkSet(in, out);
    }

    /** The last message about a disk image that was refused, as the user saw it; null when there is none. */
    public static String getRefusal(Context context, int drive) {
        return prefs(context).getString("DriveRefused" + drive, null);
    }

    public static void setRefusal(Context context, int drive, String text) {
        prefs(context).edit().putString("DriveRefused" + drive, text).apply();
    }

    /** After a choice of the menu, a drive or DOSLINK: what the native side holds goes to the preferences. */
    public static void save(Context context) {
        SharedPreferences.Editor e = prefs(context).edit();
        int[] s = getSettings();
        e.putInt("Size", s[0]).putInt("Font", s[1]).putInt("Keyboard", s[2]).putInt("DisplayOrder", s[3])
                .putBoolean("DosKeyboard", s[4] != 0).putBoolean("Hints", s[5] != 0).putBoolean("InternalScreen", s[6] != 0)
                .putString("FontFile", getFontFile());
        for (String key : DRIVE_KEYS) {
            String value = getSetting("HPILDrives", key);
            if (value != null && !value.isEmpty()) e.putString("HPILDrives." + key, value);
            else e.remove("HPILDrives." + key);
        }
        String[] link = doslinkStatus();
        e.putString("DoslinkIn", link[0]).putString("DoslinkOut", link[1]);
        e.apply();
    }
}
