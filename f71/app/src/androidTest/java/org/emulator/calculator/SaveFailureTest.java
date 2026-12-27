package org.emulator.calculator;

import android.content.Context;
import android.content.Intent;
import android.os.Build;
import android.net.Uri;
import android.os.ParcelFileDescriptor;

import androidx.test.core.app.ActivityScenario;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.emulator.seventy.one.MainActivity;
import org.junit.Assume;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.util.Arrays;

import static org.junit.Assert.*;

@RunWith(AndroidJUnit4.class)
public class SaveFailureTest {
    private static final String PREFIX = "content://org.emulator.seventy.one.test.save/";
    private static final String SETTINGS_KEY = "save_test_marker";
    /** The provider closed the whole new file, but the process died before removing the old rollback file. */
    @Test public void completedSaveWinsOverOldRollback() throws Exception {
        try (ActivityScenario<MainActivity> scenario = ActivityScenario.launch(MainActivity.class)) {
            scenario.onActivity(activity -> {
                Settings settings = EmuApplication.getSettings();
                String name = PREFIX + "interrupted.e71";
                String folder = NativeLib.getEmuDirectory();
                File rollback = new File(activity.getNoBackupFilesDir(), "emu71-recovery-" + StateFile.key(name));
                try {
                    if (!NativeLib.isDocumentAvailable()) assertEquals(1, NativeLib.onFileNew("real71b-adaptive.kml", null));
                    settings.setIsDefaultSettings(false);
                    settings.putString(SETTINGS_KEY, "12");
                    assertEquals(1, NativeLib.onFileSaveAs(name));
                    byte[] first = read(activity, name, false);
                    byte[] oldDigest = StateFile.digest(activity, name);
                    settings.putString(SETTINGS_KEY, "34");
                    assertTrue(NativeLib.keepState(UnsavedState.file(activity).getAbsolutePath()));
                    assertEquals(1, NativeLib.onFileSaveAs(name));
                    // Recreate the exact files and notes that survive the interruption.
                    StateFile.isOpen(activity, name, oldDigest);
                    try (java.io.FileOutputStream out = new java.io.FileOutputStream(rollback)) {
                        out.write(first);
                    }
                    assertTrue(StateFile.hasRecovery(activity, name));
                    assertEquals(1, NativeLib.onFileClose());
                    assertTrue(UnsavedState.dropOlder(activity));
                    settings.removeValue(SETTINGS_KEY);
                    settings.loadFromStateFile(activity, name);
                    assertEquals("34", settings.getString(SETTINGS_KEY, null));
                    assertEquals(1, NativeLib.onFileOpen(name, folder));
                    assertEquals(name, NativeLib.getCurrentFilename());
                    assertFalse(StateFile.hasRecovery(activity, name));
                } catch (IOException e) {
                    throw new AssertionError(e);
                } finally {
                    rollback.delete();
                    settings.removeValue(SETTINGS_KEY);
                }
            });
        }
    }


    @Test public void stagedSaveAndProviderRecovery() throws Exception {
        Assume.assumeTrue(Build.VERSION.SDK_INT >= 26);
        try (ActivityScenario<MainActivity> scenario = ActivityScenario.launch(MainActivity.class)) {
            scenario.onActivity(activity -> {
                Settings settings = EmuApplication.getSettings();
                String original = NativeLib.getCurrentFilename();
                String folder = NativeLib.getEmuDirectory();
                String kml = NativeLib.getCurrentKml();
                boolean previousDefault = settings.getIsDefaultSettings();
                settings.setIsDefaultSettings(false);
                String previousMarker = settings.getString(SETTINGS_KEY, null);
                boolean previousAutosave = settings.getBoolean("settings_autosave", true);
                File local = null;
                try {
                    if (!NativeLib.isDocumentAvailable()) {
                        assertEquals(1, NativeLib.onFileNew("real71b-adaptive.kml", null));
                    }

                    local = File.createTempFile("emu71-save-test-", ".e71", activity.getCacheDir());
                    String localName = local.getPath();
                    settings.putString(SETTINGS_KEY, "local baseline");
                    assertEquals(1, NativeLib.onFileSaveAs(localName));
                    byte[] localBaseline = read(activity, localName, true);
                    char[] oversized = new char[65536];
                    Arrays.fill(oversized, 'x');
                    settings.putString(SETTINGS_KEY, new String(oversized));
                    assertEquals("settings failure aborts the entire save", 0, NativeLib.onFileSave());
                    assertArrayEquals(localBaseline, read(activity, localName, true));
                    assertEquals(localName, NativeLib.getCurrentFilename());
                    assertTrue(NativeLib.isDocumentAvailable());

                    int fd = activity.openFileFromContentResolver(PREFIX + "normal", 2);
                    assertTrue(fd >= 0);
                    assertEquals(0, activity.closeFileFromContentResolver(fd));
                    assertEquals(-1, activity.closeFileFromContentResolver(fd));

                    settings.putString(SETTINGS_KEY, "new local settings");
                    assertEquals(1, NativeLib.onFileSave());
                    assertEquals(1, NativeLib.onFileClose());
                    assertEquals(1, NativeLib.onFileOpen(local.toURI().toString(), folder));
                    settings.removeValue(SETTINGS_KEY);
                    settings.loadFromStateFile(activity, localName);
                    assertEquals("new local settings", settings.getString(SETTINGS_KEY, null));

                    settings.putString(SETTINGS_KEY, "provider baseline");
                    String target = PREFIX + local.getName();
                    assertEquals(1, NativeLib.onFileSaveAs(target));
                    byte[] baseline = read(activity, target, false);

                    settings.putString(SETTINGS_KEY, "changed");
                    assertEquals(0, NativeLib.onFileSaveAs(PREFIX + "null"));
                    assertEquals(0, NativeLib.onFileSaveAs(PREFIX + "readonly"));
                    assertEquals("failed Save As preserves identity", target, NativeLib.getCurrentFilename());
                    assertArrayEquals(baseline, read(activity, target, false));

                    arm(activity, target, "armOnce");
                    assertEquals(0, NativeLib.onFileSave());
                    assertArrayEquals("provider bytes restored after partial write", baseline,
                            read(activity, target, false));
                    assertFalse(StateFile.hasRecovery(activity, target));

                    arm(activity, target, "armPersistent");
                    assertEquals(0, NativeLib.onFileSave());
                    assertTrue("provider was actually modified", !Arrays.equals(baseline,
                            read(activity, target, false)));
                    assertTrue(StateFile.hasRecovery(activity, target));
                    assertArrayEquals("persistent recovery retains full state and settings", baseline,
                            read(activity, target, true));
                    settings.putBoolean("settings_autosave", true);
                    Intent previousIntent = activity.getIntent();
                    Intent externalOpen = new Intent(Intent.ACTION_VIEW, Uri.parse(PREFIX + "null"));
                    InstrumentationRegistry.getInstrumentation().callActivityOnNewIntent(activity, externalOpen);
                    assertSame(previousIntent, activity.getIntent());
                    assertTrue("failed autosave prevents replacing the active calculator",
                            NativeLib.isDocumentAvailable());
                    assertEquals(target, NativeLib.getCurrentFilename());
                    assertArrayEquals(baseline, read(activity, target, true));

                    assertEquals(1, NativeLib.onFileClose());
                    assertEquals(1, NativeLib.onFileOpen(target, NativeLib.getEmuDirectory()));
                    assertEquals("", NativeLib.getCurrentFilename());
                    settings.removeValue(SETTINGS_KEY);
                    settings.loadFromStateFile(activity, target);
                    assertEquals("provider baseline", settings.getString(SETTINGS_KEY, null));

                    arm(activity, target, "allow");
                    settings.putString(SETTINGS_KEY, "retry");
                    assertEquals(1, NativeLib.onFileSaveAs(target));
                    assertFalse(StateFile.hasRecovery(activity, target));
                    settings.removeValue(SETTINGS_KEY);
                    settings.loadFromStateFile(activity, target);
                    assertEquals("retry", settings.getString(SETTINGS_KEY, null));
                } catch (IOException e) {
                    throw new AssertionError(e);
                } finally {
                    NativeLib.onFileClose();
                    if (original != null && !original.isEmpty()) NativeLib.onFileOpen(original, folder);
                    else if (kml != null && !kml.isEmpty()) NativeLib.onFileNew(kml, folder);
                    settings.putBoolean("settings_autosave", previousAutosave);
                    if (previousMarker == null) settings.removeValue(SETTINGS_KEY);
                    else settings.putString(SETTINGS_KEY, previousMarker);
                    settings.setIsDefaultSettings(previousDefault);
                    if (local != null) local.delete();
                }
            });
        }
    }

    private static void arm(Context context, String name, String mode) {
        Uri uri = Uri.parse(name);
        context.getContentResolver().call(uri, mode, uri.getLastPathSegment(), null);
    }

    private static byte[] read(Context context, String name, boolean useRecovery) throws IOException {
        ParcelFileDescriptor pfd = useRecovery ? StateFile.openRead(context, name)
                : context.getContentResolver().openFileDescriptor(Uri.parse(name), "r");
        try (FileInputStream in = new ParcelFileDescriptor.AutoCloseInputStream(pfd);
             ByteArrayOutputStream out = new ByteArrayOutputStream()) {
            byte[] buffer = new byte[8192];
            int count;
            while ((count = in.read(buffer)) != -1) out.write(buffer, 0, count);
            return out.toByteArray();
        }
    }
}
