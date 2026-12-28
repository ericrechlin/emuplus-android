package org.emulator.calculator;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.os.SystemClock;
import android.view.View;
import android.view.ViewGroup;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/** "Open..." with a file of another family, a file that is no saved calculator, and a damaged one: the open calculator stays. */
@RunWith(AndroidJUnit4.class)
public class OpenFileTest {
    private Instrumentation instrumentation;
    private Activity activity;
    private Bitmap typed;
    private Bitmap shown;                      // the phone's screen before the app was closed
    private boolean watching;
    private final java.util.List<Intent> sent = new java.util.concurrent.CopyOnWriteArrayList<>();
    /** Sees each start of another activity; the start itself is left out. */
    private final Instrumentation.ActivityMonitor starts = new Instrumentation.ActivityMonitor() {
        @Override public Instrumentation.ActivityResult onStartActivity(Intent intent) {
            sent.add(intent);
            return new Instrumentation.ActivityResult(Activity.RESULT_CANCELED, null);
        }
    };

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    @Before public void start() {
        instrumentation = InstrumentationRegistry.getInstrumentation();
        UnsavedState.discard(instrumentation.getTargetContext());
        // what an earlier test left to be told at the next start is not this one's
        for (java.io.File file : instrumentation.getTargetContext().getNoBackupFilesDir().listFiles())
            if (file.getName().startsWith("save-" + Family.id() + ".")) file.delete();
        instrumentation.getTargetContext().getSharedPreferences("kept-" + Family.id(), android.content.Context.MODE_PRIVATE).edit().clear().commit();
    }

    @After public void finish() throws Exception {
        if (watching) instrumentation.removeMonitor(starts);
        watching = false;
        EmuApplication.getSettings().putBoolean("settings_autosave", true);
        close();
        UnsavedState.discard(instrumentation.getTargetContext());
        // the next test must not look for this one's file
        EmuApplication.getSettings().putString("lastDocument", "");
    }

    private void launch(String kml) {
        String family = Family.is28() ? "twenty.eight" : Family.is42() ? "forty.two"
                : Family.is48() ? "forty.eight" : "seventy.one";
        Intent intent = new Intent().setClassName(instrumentation.getTargetContext().getPackageName(),
                "org.emulator." + family + ".MainActivity");
        if (kml != null) intent.setAction("org.emuplus.action.NEW_FACE").putExtra("script", kml);
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        activity = instrumentation.startActivitySync(intent);
    }

    private void close() throws Exception {
        if (activity == null) return;
        Activity closing = activity;
        activity = null;
        ui(() -> { closing.finish(); return null; });
        await("the app is closed", () -> closing.isDestroyed());
    }

    private void await(String what, Callable<Boolean> condition) throws Exception {
        long deadline = SystemClock.uptimeMillis() + 30000;
        while (!ui(condition)) {
            assertTrue(what, SystemClock.uptimeMillis() < deadline);
            SystemClock.sleep(100);
        }
    }

    private void awaitCalculator(String kml) throws Exception {
        await(kml + " is open", () -> NativeLib.isDocumentAvailable()
                && kml.equals(KmlChoice.fileName(NativeLib.getCurrentKml())));
        SystemClock.sleep(3000);
    }

    /** On a busy phone a new calculator takes longer until it takes a key. */
    private void rests() throws Exception {
        long end = SystemClock.uptimeMillis() + 30000, since = 0;
        while (since == 0 || SystemClock.uptimeMillis() - since < 400) {
            assertTrue("the calculator rests", SystemClock.uptimeMillis() < end);
            if (!ui(NativeLib::isResting)) since = 0;
            else if (since == 0) since = SystemClock.uptimeMillis();
            SystemClock.sleep(20);
        }
    }

    private void press(int... windowsKeys) {
        TypedKeys.press(activity, 150, 400, windowsKeys);
        SystemClock.sleep(1500);
    }

    private static MainScreenView screen(View view) {
        if (view instanceof MainScreenView) return (MainScreenView) view;
        if (view instanceof ViewGroup)
            for (int i = 0; i < ((ViewGroup) view).getChildCount(); i++) {
                MainScreenView found = screen(((ViewGroup) view).getChildAt(i));
                if (found != null) return found;
            }
        return null;
    }

    private Bitmap lcd() throws Exception {
        return ui(this::picture);
    }

    /** On the main thread. Only the Emu42+ has a picture of the display alone; the others give the whole face. */
    private Bitmap picture() {
        MainScreenView screen = screen(activity.getWindow().getDecorView());
        return Family.is42() ? screen.copyLcd() : screen.getBitmap().copy(Bitmap.Config.ARGB_8888, false);
    }

    private static String ownKind() {
        return Family.is28() ? "28" : Family.is42() ? "42" : Family.is48() ? "48" : "71";
    }

    // The provider belongs to the test app, and so do its files: they are reached through it only.
    private String file(String name, byte[] content) throws Exception {
        String url = "content://" + LocalFileProvider.AUTHORITY + "/" + name + "-" + System.nanoTime();
        try (java.io.OutputStream out = activity.getContentResolver().openOutputStream(android.net.Uri.parse(url), "rwt")) { out.write(content); }
        assertArrayEquals(name, content, content(url));
        return url;
    }

    private byte[] content(String url) throws Exception { return content(activity, url); }

    private static byte[] content(android.content.Context context, String url) throws Exception {
        java.io.ByteArrayOutputStream all = new java.io.ByteArrayOutputStream();
        try (java.io.InputStream in = context.getContentResolver().openInputStream(android.net.Uri.parse(url))) {
            byte[] buffer = new byte[8192];
            for (int n; (n = in.read(buffer)) > 0; ) all.write(buffer, 0, n);
        }
        return all.toByteArray();
    }

    /** The answer of the file picker to "Open...". */
    private void choose(String url) throws Exception {
        java.lang.reflect.Method answer = Activity.class.getDeclaredMethod("onActivityResult", int.class, int.class, Intent.class);
        answer.setAccessible(true);
        Intent data = new Intent().setData(android.net.Uri.parse(url)).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        ui(() -> answer.invoke(activity, 1 /* INTENT_GETOPENFILENAME */, Activity.RESULT_OK, data));
        SystemClock.sleep(1500);
    }

    private void shot(String name) throws Exception { save(name, instrumentation.getUiAutomation().takeScreenshot()); }

    private void save(String name, Bitmap picture) throws Exception {
        TestDisplay.save(activity, name, picture);
    }

    private Bitmap settled() throws Exception {
        return TestDisplay.settled(this::lcd);
    }

    private void startAndType() throws Exception {
        startAndType(Family.is28() ? "real28c-adaptive-compact.kml" : Family.is42() ? "real32sii-adaptive.kml"
                : Family.is48() ? "real48gx-adaptive.kml" : "real71b-adaptive-compact.kml");
    }

    private void startAndType(String kml) throws Exception {
        launch(kml);
        awaitCalculator(kml);
        if (Family.is48()) {
            rests();
            press(117);                    // F6, No, answers "Try To Recover Memory?" of a new HP 48
            rests();
        }
        Bitmap empty = lcd();
        press('1', '2', '3');
        typed = settled();
        if (typed.sameAs(empty)) shot("no-typing");
        assertFalse("typing shows on the display", typed.sameAs(empty));
        instrumentation.addMonitor(starts);
        watching = true;
    }

    private void assertSameCalculator(String when, String name) throws Exception {
        await(when + ": a calculator is open", NativeLib::isDocumentAvailable);
        // (the HP-71B's cursor blinks)
        try {
            await(when + ": the display is as it was", () -> picture().sameAs(typed));
        } catch (AssertionError e) {
            save("before", typed);
            save("after", lcd());
            shot("screen");
            throw e;
        }
        assertEquals(when + ": its file", name, NativeLib.getCurrentFilename());
    }

    @Test public void aFileOfAnotherFamilyGoesToItsCalculator() throws Exception {
        startAndType();
        for (String kind : new String[] {"28", "42", "48", "71"}) {
            if (kind.equals(ownKind())) continue;
            sent.clear();
            String url = file("other", ("Emu" + kind + " Document\u00fe\0and more").getBytes("ISO-8859-1"));
            choose(url);
            assertEquals("one calculator is started", 1, sent.size());
            Intent to = sent.get(0);
            assertEquals(url, to.getDataString());
            assertEquals(Intent.ACTION_VIEW, to.getAction());
            assertTrue(to.getComponent().getClassName(), to.getComponent().getClassName().endsWith(
                    kind.equals("28") ? "twenty.eight.MainActivity" : kind.equals("42") ? "forty.two.MainActivity"
                            : kind.equals("48") ? "forty.eight.MainActivity" : "seventy.one.MainActivity"));
            assertTrue("that activity exists", to.resolveActivity(activity.getPackageManager()) != null);
            assertTrue("may read the file", (to.getFlags() & Intent.FLAG_GRANT_READ_URI_PERMISSION) != 0);
            assertSameCalculator("Emu" + kind, "");
        }
    }

    @Test public void aFileThatIsNoCalculatorChangesNothing() throws Exception {
        startAndType();
        choose(file("text", "just some text, longer than a signature".getBytes("ISO-8859-1")));
        assertSameCalculator("text", "");
        choose(file("empty", new byte[0]));
        assertSameCalculator("empty file", "");
        choose("content://" + LocalFileProvider.AUTHORITY + "/not-there");
        assertSameCalculator("missing file", "");
        assertTrue("nothing was started: " + sent, sent.isEmpty());
    }

    @Test public void aDamagedFileBringsTheCalculatorBack() throws Exception {
        startAndType();
        String good = file("good", new byte[0]);
        assertEquals("saved", 1, (int) ui(() -> NativeLib.onFileSaveAs(good)));
        ui(() -> { NativeLib.setStateFilename(""); return null; });
        byte[] state = content(good);
        assertTrue("the state has " + state.length + " bytes", state.length > 1000);
        String start = file("start", java.util.Arrays.copyOf(state, 40)), half = file("half", java.util.Arrays.copyOf(state, 700));

        choose(start);
        assertSameCalculator("only the start, never saved", "");
        choose(half);
        assertSameCalculator("cut off, never saved", "");

        // With a file of its own that has older contents: no autosave, and the question to save was answered No.
        ui(() -> { NativeLib.setStateFilename(good); EmuApplication.getSettings().putBoolean("settings_autosave", false);
            return null; });
        press('4');
        Bitmap older = typed;
        typed = settled();
        assertFalse(typed.sameAs(older));
        choose(half);
        assertSameCalculator("cut off, with a file", good);
        assertArrayEquals("its file was not written", state, content(good));

        // And a good file still opens.
        typed = older;
        choose(good);
        assertSameCalculator("a good file", good);
    }

    /** New and Open use the place of the backup for themselves: the user's own backup must still be the one that comes back. */
    @Test public void theBackupOutlivesOpenAndNew() throws Exception {
        startAndType();
        Bitmap backup = typed;
        ui(() -> { NativeLib.onBackupSave(); return null; });
        String good = file("backup-good", new byte[0]);
        assertEquals("saved", 1, (int) ui(() -> NativeLib.onFileSaveAs(good)));
        ui(() -> { NativeLib.setStateFilename(""); return null; });
        String half = file("backup-half", java.util.Arrays.copyOf(content(good), 700));

        press('4');
        typed = settled();
        assertFalse("VOID: the calculator is not another one than the backup", typed.sameAs(backup));
        choose(half);
        assertSameCalculator("a file that does not open", "");
        ui(() -> { NativeLib.onBackupRestore(); return null; });
        SystemClock.sleep(1500);
        typed = backup;
        assertSameCalculator("the backup after a file that does not open", "");

        String script = ui(NativeLib::getCurrentKml);
        // as New... does; the HP 48 faceplates have a folder of their own
        String folder = EmuApplication.getSettings().getString("settings_kml_folder_embedded", null);
        ui(() -> { NativeLib.onFileClose(); return null; });
        assertTrue("a new calculator", ui(() -> NativeLib.onFileNew(script, Family.is48() ? folder : null)) != 0);
        SystemClock.sleep(3000);
        assertFalse("VOID: the new calculator looks like the backup", settled().sameAs(backup));
        ui(() -> { NativeLib.onBackupRestore(); return null; });
        SystemClock.sleep(1500);
        assertSameCalculator("the backup after New", "");
    }

    /** Restore from A while B is open. Neither name belongs to the restored calculator. */
    @Test public void restoringAnotherFilesBackupPreservesBothFiles() throws Exception {
        startAndType();
        Settings settings = EmuApplication.getSettings();
        settings.putBoolean("settings_autosave", true);
        String a = file("first", new byte[0]), b = file("second", new byte[0]);
        assertEquals("Save As A", 1, (int) ui(() -> NativeLib.onFileSaveAs(a)));
        ui(() -> { NativeLib.onBackupSave(); return null; });
        press('1', '1', '1');
        assertFalse("typing after the backup", typed.sameAs(settled()));
        assertEquals("Save A", 1, (int) ui(NativeLib::onFileSave));
        assertEquals("Save As B", 1, (int) ui(() -> NativeLib.onFileSaveAs(b)));
        java.lang.reflect.Method note = activity.getClass().getDeclaredMethod("saveLastDocument", String.class);
        java.lang.reflect.Method display = activity.getClass().getDeclaredMethod("displayFilename", String.class);
        java.lang.reflect.Method restore = activity.getClass().getDeclaredMethod("OnBackupRestore");
        note.setAccessible(true);
        display.setAccessible(true);
        restore.setAccessible(true);
        ui(() -> { display.invoke(activity, b); return note.invoke(activity, b); });
        byte[] first = content(a), second = content(b);
        assertEquals("B is selected", b, settings.getString("lastDocument", ""));
        ui(() -> restore.invoke(activity));
        shot("restore-backup");
        button(android.R.string.cancel);
        assertEquals("Cancel keeps B", b, ui(NativeLib::getCurrentFilename));
        assertTrue("Cancel keeps the backup", ui(NativeLib::isBackup));
        press('3');
        Bitmap unsaved = settled();
        assertFalse("typing in B", typed.sameAs(unsaved));
        ui(() -> restore.invoke(activity));
        button(android.R.string.cancel);
        await("Cancel keeps unsaved changes", () -> picture().sameAs(unsaved));
        ui(() -> restore.invoke(activity));
        button(R.string.nav_restore_backup);
        await("the backup is on screen", () -> picture().sameAs(typed));
        press('2', '2', '2');
        Bitmap changed = settled();
        assertFalse("typing after Restore", typed.sameAs(changed));
        typed = changed;
        String name = NativeLib.getCurrentFilename(), last = settings.getString("lastDocument", "");
        close(); // includes the pause save
        assertArrayEquals("Restore must not overwrite A", first, content(instrumentation.getTargetContext(), a));
        assertArrayEquals("Restore must not overwrite B", second, content(instrumentation.getTargetContext(), b));
        assertEquals("the restored calculator needs Save As", "", name);
        assertEquals("the next start must not open B", "", last);
        startAgain("after the backup and more typing", "");
    }

    /** After a file that did not open, the calculator still saves to its own file: with Save, and when the app is left. */
    @Test public void afterADamagedFileTheCalculatorStillSavesToItsFile() throws Exception {
        startAndType();
        String good = file("good", new byte[0]);
        assertEquals("Save As", 1, (int) ui(() -> NativeLib.onFileSaveAs(good)));
        byte[] state = content(good);
        for (int length : new int[] {40, 700}) {
            choose(file("cut", java.util.Arrays.copyOf(state, length)));
            assertSameCalculator("cut off after " + length, good);
        }
        java.lang.reflect.Method note = activity.getClass().getDeclaredMethod("saveLastDocument", String.class);
        note.setAccessible(true);
        ui(() -> note.invoke(activity, good));

        press('4');
        Bitmap before = typed;
        typed = settled();
        assertFalse("typing shows on the display", typed.sameAs(before));
        assertEquals("Save", 1, (int) ui(NativeLib::onFileSave));
        startAgain("saved with Save", good);

        // The same, and now only the app is left.
        choose(file("cut", java.util.Arrays.copyOf(state, 700)));
        assertSameCalculator("cut off once more", good);
        press('5');
        before = typed;
        typed = settled();
        assertFalse("typing shows on the display", typed.sameAs(before));
        startAgain("saved when the app was left", good);

        // A file that takes nothing: the save says so, and the calculator is still there.
        choose(file("cut", java.util.Arrays.copyOf(state, 700)));
        assertSameCalculator("cut off, last time", good);
        android.net.Uri uri = android.net.Uri.parse(good);
        activity.getContentResolver().call(uri, "cut", uri.getLastPathSegment(), new android.os.Bundle());
        assertEquals("Save to a file that refuses it", 0, (int) ui(NativeLib::onFileSave));
        assertSameCalculator("after the refused save", good);
        activity.getContentResolver().call(uri, "whole", uri.getLastPathSegment(), null);
    }

    /** The same, when the question for a faceplate folder that such a file brings up is answered: Cancel, or OK and a folder. */
    @Test public void theQuestionForAFolderDoesNotCostTheFile() throws Exception {
        startAndType();
        String good = file("good", new byte[0]);
        assertEquals("Save As", 1, (int) ui(() -> NativeLib.onFileSaveAs(good)));
        String cut = file("cut", java.util.Arrays.copyOf(content(good), 700));
        java.lang.reflect.Method note = activity.getClass().getDeclaredMethod("saveLastDocument", String.class);
        note.setAccessible(true);
        ui(() -> note.invoke(activity, good));

        choose(cut);
        button(android.R.string.cancel);
        typeAndSave("Cancel", '4', good);

        choose(cut);
        button(android.R.string.ok);
        assertEquals("a folder is asked for", Intent.ACTION_OPEN_DOCUMENT_TREE, sent.get(sent.size() - 1).getAction());
        java.lang.reflect.Method answer = Activity.class.getDeclaredMethod("onActivityResult", int.class, int.class, Intent.class);
        answer.setAccessible(true);
        java.lang.reflect.Field request = activity.getClass().getDeclaredField("INTENT_PICK_KML_FOLDER_FOR_KML_NOT_FOUND");
        request.setAccessible(true);
        Intent folder = new Intent().setData(android.provider.DocumentsContract.buildTreeDocumentUri(LocalFileProvider.AUTHORITY, "folder"))
                .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        ui(() -> answer.invoke(activity, request.getInt(activity), Activity.RESULT_OK, folder));
        SystemClock.sleep(1500);
        button(android.R.string.cancel);        // the file does not open with that folder either
        typeAndSave("OK and a folder", '5', good);
    }

    private void expectStorageWarning(String when, boolean expected) throws Exception {
        String text = activity.getString(R.string.message_current_not_kept);
        long deadline = SystemClock.uptimeMillis() + 10000;
        do {
            android.view.accessibility.AccessibilityNodeInfo window = instrumentation.getUiAutomation().getRootInActiveWindow();
            if (window != null && !window.findAccessibilityNodeInfosByText(text).isEmpty() == expected) return;
            SystemClock.sleep(200);
        } while (SystemClock.uptimeMillis() < deadline);
        shot("warning-failed");
        throw new AssertionError(when);
    }

    private void storageWarning(String when, int choice) throws Exception {
        shot(when);
        expectStorageWarning("explains how to keep the work", true);
        button(choice);
    }

    /** Android can free some space while the picker is open, so the rest is taken when the file is chosen. */
    private void fillStorage(java.io.File filler) throws Exception {
        TestDisplay.reserve(filler);
        try (java.io.FileOutputStream out = new java.io.FileOutputStream(filler, true)) {
            for (int size = 65536; size >= 4096; size /= 16)
                try {
                    for (int i = 0; i < 256; i++) out.write(new byte[size]);
                } catch (java.io.IOException full) {
                    // the next smaller size
                }
        }
        java.io.File probe = new java.io.File(filler.getParentFile(), "storage-probe");
        try (java.io.FileOutputStream out = new java.io.FileOutputStream(probe)) {
            out.write(new byte[4096]);
            out.getFD().sync();
        } catch (java.io.IOException full) {
            android.util.Log.i("TestResult", "storage full: " + filler.getParentFile().getUsableSpace() + " bytes, " + full);
            return;
        } finally {
            probe.delete();
        }
        throw new AssertionError("the storage is not full");
    }

    /** No room for a copy of the open calculator: Cancel keeps it, and opening without a copy changes neither file. */
    @Test public void bothAnswersWithTheStorageFull() throws Exception {
        startAndType();
        EmuApplication.getSettings().putBoolean("settings_autosave", false);
        String current = file("current", new byte[0]);
        assertEquals(1, (int) ui(() -> NativeLib.onFileSaveAs(current)));
        byte[] saved = content(current);
        String cut = file("incomplete", java.util.Arrays.copyOf(saved, 700));
        byte[] broken = content(cut);
        Bitmap before = typed;
        press('4', '5');
        typed = settled();
        assertFalse("the changes are visible", typed.sameAs(before));
        java.io.File filler = new java.io.File(activity.getNoBackupFilesDir(), "fill");
        java.lang.reflect.Method answer = Activity.class.getDeclaredMethod("onActivityResult", int.class, int.class, Intent.class);
        answer.setAccessible(true);
        Intent data = new Intent().setData(android.net.Uri.parse(cut)).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        for (int choice : new int[]{android.R.string.cancel, R.string.open_without_copy}) {
            String name = choice == android.R.string.cancel ? "cancel" : "without-copy";
            Bitmap question = null, after = null;       // written when there is room again
            try {
                ui(() -> {
                    fillStorage(filler);
                    answer.invoke(activity, 1 /* INTENT_GETOPENFILENAME */, Activity.RESULT_OK, data);
                    return null;
                });
                SystemClock.sleep(1500);
                question = instrumentation.getUiAutomation().takeScreenshot();
                assertSameCalculator("before the answer", current);
                // The message about the failed save can lie over the question.
                boolean told = button(android.R.string.ok, 3000);
                expectStorageWarning("no room for a copy", true);
                button(choice);
                expectStorageWarning("answered", false);
                SystemClock.sleep(1500);
                after = instrumentation.getUiAutomation().takeScreenshot();
                boolean open = ui(NativeLib::isDocumentAvailable);
                android.util.Log.i("TestResult", "ANSWERED " + name + ": save message before it " + told + ", open " + open);
                if (choice == android.R.string.cancel) assertSameCalculator("after Cancel", current);
                else assertFalse("the damaged file is not open", open && cut.equals(ui(NativeLib::getCurrentFilename)));
            } finally {
                filler.delete();
                if (question != null) save("full-question-" + name, question);
                if (after != null) save("full-after-" + name, after);
            }
            assertArrayEquals("the saved file", saved, content(current));
            assertArrayEquals("the damaged file", broken, content(cut));
        }
    }

    @Test public void aSecondRequestCancelsTheFirstWarning() throws Exception {
        startAndType();
        EmuApplication.getSettings().putBoolean("settings_autosave", false);
        String current = file("current", new byte[0]);
        assertEquals(1, (int) ui(() -> NativeLib.onFileSaveAs(current)));
        byte[] saved = content(current);
        String other = file("first-request", saved);
        press('4');
        typed = settled();
        java.io.File dir = activity.getNoBackupFilesDir();
        java.io.File blocker = new java.io.File(dir, "previous-" + Family.id() + ".state");
        java.io.File entry = new java.io.File(blocker, "occupied");
        java.io.File copy = new java.io.File(dir, "read-only-" + Family.id() + ".state");
        assertTrue(blocker.mkdir());
        assertTrue(entry.createNewFile());
        try {
            provider("refuse-writing", other);
            choose(other);
            expectStorageWarning("warning before the new intent", true);
            if (!Family.opensStateFromDescriptor()) assertTrue(copy.isFile());
            java.lang.reflect.Method next = Activity.class.getDeclaredMethod("onNewIntent", Intent.class);
            next.setAccessible(true);
            ui(() -> next.invoke(activity, new Intent(Intent.ACTION_MAIN)));
            SystemClock.sleep(1000);
            shot("another-request");
            expectStorageWarning("the warning from the first Open is gone", false);
            assertFalse(copy.exists());
            assertSameCalculator("second intent", current);
            choose(other);
            storageWarning("cancel-copy", android.R.string.cancel);
            assertFalse(copy.exists());
            assertSameCalculator("Cancel", current);
            assertArrayEquals(saved, content(current));
            assertArrayEquals(saved, content(other));
            if (Family.is48()) {
                // The next activity can take the engine before this one's onDestroy.
                choose(other);
                expectStorageWarning("warning before Home", true);
                assertTrue(copy.isFile());
                assertTrue(instrumentation.getUiAutomation().performGlobalAction(
                        android.accessibilityservice.AccessibilityService.GLOBAL_ACTION_HOME));
                await("the old activity has stopped", () -> androidx.test.runner.lifecycle.ActivityLifecycleMonitorRegistry
                        .getInstance().getLifecycleStageOf(activity) == androidx.test.runner.lifecycle.Stage.STOPPED);
                ui(() -> { EngineOwner.release(activity); return null; });
                assertFalse("release must cancel the pending copy before onDestroy", copy.exists());
            }
        } finally {
            provider("whole", other);
            entry.delete();
            blocker.delete();
        }
    }

    /** The private file for returning to the outgoing calculator cannot be written. */
    @Test public void failedBackupKeepsTheCalculatorUnlessTheUserChoosesOtherwise() throws Exception {
        startAndType();
        Settings settings = EmuApplication.getSettings();
        settings.putBoolean("settings_autosave", false);
        boolean borders = settings.showLcdPixelBorders();
        boolean menu = settings.getBoolean("settings_hide_button_menu", false);
        String other = file("other", new byte[0]);
        assertEquals(1, (int) ui(() -> NativeLib.onFileSaveAs(other)));
        Bitmap otherDisplay = typed;
        press('4');
        typed = settled();
        assertFalse(typed.sameAs(otherDisplay));
        String current = file("current", new byte[0]);
        assertEquals(1, (int) ui(() -> NativeLib.onFileSaveAs(current)));
        byte[] saved = content(current);
        java.io.File blocker = new java.io.File(activity.getNoBackupFilesDir(), "previous-" + Family.id() + ".state");
        assertTrue("nothing can replace this directory with a file", blocker.mkdir());
        java.io.File entry = new java.io.File(blocker, "occupied");
        assertTrue(entry.createNewFile());
        try {
            // A single change inside the file counts, even when the calculator has had no key.
            settings.putBoolean("settings_lcd_pixel_borders", !borders);
            choose(other);
            assertEquals("keep the embedded setting", current, NativeLib.getCurrentFilename());
            storageWarning("embedded-setting", android.R.string.cancel);
            assertEquals(!borders, settings.showLcdPixelBorders());
            assertArrayEquals(saved, content(current));
            settings.putBoolean("settings_lcd_pixel_borders", borders);

            // Even with only an app preference changed, the clock can make the saved bytes differ.
            settings.putBoolean("settings_hide_button_menu", !menu);
            SystemClock.sleep(2500);
            choose(other);
            assertEquals(current, NativeLib.getCurrentFilename());
            storageWarning("app-setting", R.string.open_without_copy);
            typed = otherDisplay;
            assertSameCalculator("unchanged", other);
            assertTrue(entry.exists());
            assertEquals(!menu, settings.getBoolean("settings_hide_button_menu", false));
            assertArrayEquals(saved, content(current));

            press('5');
            typed = settled();
            assertFalse(typed.sameAs(otherDisplay));
            byte[] original = content(other);
            choose(current);
            assertEquals("Open must stop before Close", other, NativeLib.getCurrentFilename());
            storageWarning("saved-edits", android.R.string.cancel);
            assertSameCalculator("kept the edits", other);
            assertArrayEquals(original, content(other));
            assertArrayEquals(saved, content(current));

            ui(() -> { NativeLib.setStateFilename(""); return null; });
            choose(current);
            assertEquals("Open must keep unnamed work too", "", NativeLib.getCurrentFilename());
            storageWarning("unnamed-edits", android.R.string.cancel);
            assertSameCalculator("unnamed", "");
            press('6');
            assertFalse("still running", typed.sameAs(settled()));
            assertTrue(entry.exists());
            assertArrayEquals(original, content(other));
            assertArrayEquals(saved, content(current));
        } finally {
            settings.putBoolean("settings_hide_button_menu", menu);
            entry.delete();
            blocker.delete();
        }
        // With room again the same Open succeeds.
        assertEquals(1, (int) ui(() -> NativeLib.onFileSaveAs(other)));
        choose(current);
        assertEquals(current, NativeLib.getCurrentFilename());
        assertArrayEquals(saved, content(current));
    }


    /** A provider can accept a name longer than the calculator can remember or open. */
    @Test public void saveAsRefusesAnAddressItCannotReopen() throws Exception {
        startAndType();
        String good = file("current", new byte[0]);
        assertEquals("Save As", 1, (int) ui(() -> NativeLib.onFileSaveAs(good)));
        java.lang.reflect.Method note = activity.getClass().getDeclaredMethod("saveLastDocument", String.class);
        note.setAccessible(true);
        ui(() -> note.invoke(activity, good));
        byte[] original = {1, 2, 3};
        String other = file("other", original);
        String root = "content://" + LocalFileProvider.AUTHORITY + "/";
        String end = "/" + android.net.Uri.parse(other).getLastPathSegment();
        String pairs = new String(new char[700]).replace("\0", "\ud83d\ude00");
        // The native path buffer has 4096 bytes including the terminating zero.
        for (String folder : new String[]{new String(new char[4096 - root.length() - end.length()]).replace('\0', 'x'),
                new String(new char[700]).replace("\0", "abcdefgh"),
                new String(new char[1400]).replace('\0', '\u20ac'), pairs + pairs}) {
            String address = root + folder + end;
            assertArrayEquals("the provider accepts the address", original, content(address));
            int bytes = address.getBytes("UTF-8").length;
            assertEquals("Save As must refuse " + bytes + " bytes", 0, (int) ui(() -> NativeLib.onFileSaveAs(address)));
            assertArrayEquals("nothing written to the other file", original, content(other));
            assertEquals("the current file is unchanged", good, NativeLib.getCurrentFilename());
        }
        typeAndSave("after refusing Save As", '4', good);

        // Some runtimes encode a supplementary character in four bytes, others in six.
        // At 700 characters, success is valid only if we can remember and reopen the address.
        String address = root + pairs + end;
        int saved = ui(() -> NativeLib.onFileSaveAs(address));
        if (saved == 0) {
            assertArrayEquals(original, content(other));
            assertEquals(good, NativeLib.getCurrentFilename());
        } else {
            assertEquals(1, saved);
            assertEquals(address, NativeLib.getCurrentFilename());
            assertTrue(content(other).length > original.length);
            String folder = ui(NativeLib::getEmuDirectory);
            String face = ui(NativeLib::getCurrentKml);
            for (boolean picker : new boolean[]{false, true}) {
                press('5');
                assertFalse("the two files must have different displays", typed.sameAs(settled()));
                assertEquals(1, (int) ui(() -> NativeLib.onFileSaveAs(good)));
                assertEquals(good, NativeLib.getCurrentFilename());
                if (picker) {
                    choose(address);  // The activity must find the faceplate folder from the file.
                } else {
                    assertEquals("reopen with the original faceplate folder", 1,
                            (int) ui(() -> NativeLib.onFileOpen(address, folder)));
                }
                String how = picker ? "Open from the file picker" : "native Open";
                assertSameCalculator(how, address);
                assertEquals(how, face, ui(NativeLib::getCurrentKml));
                android.util.Log.i("TestResult", how + " restored " + face);
            }
        }
        android.util.Log.i("TestResult", "Save As with 700 supplementary characters " +
                (saved == 0 ? "refused without writing" : "saved and reopened"));
    }

    /** Another app asks for a file with an address longer than any file has: the open calculator goes on and still saves. */
    @Test public void anAddressThatIsTooLongChangesNothing() throws Exception {
        startAndType();
        String good = file("good", new byte[0]);
        assertEquals("Save As", 1, (int) ui(() -> NativeLib.onFileSaveAs(good)));
        java.lang.reflect.Method note = activity.getClass().getDeclaredMethod("saveLastDocument", String.class);
        note.setAccessible(true);
        ui(() -> note.invoke(activity, good));
        char[] name = new char[5000];
        java.util.Arrays.fill(name, 'A');
        // the long part is a folder, the file is a whole calculator: only the length can be the reason not to open it
        String address = "content://" + LocalFileProvider.AUTHORITY + "/" + new String(name) + "/"
                + android.net.Uri.parse(good).getLastPathSegment();
        assertArrayEquals("the address leads to the file", content(good), content(address));
        Intent view = new Intent(Intent.ACTION_VIEW, android.net.Uri.parse(address));
        ui(() -> { instrumentation.callActivityOnNewIntent(activity, view); return null; });
        SystemClock.sleep(1500);
        button(android.R.string.cancel, 3000);
        assertTrue("an address that is too long is refused", (int) ui(() -> NativeLib.onFileOpen(address, null)) <= 0);
        assertEquals("the open calculator keeps its file", good, NativeLib.getCurrentFilename());
        typeAndSave("an address that is too long", '4', good);
    }

    private void provider(String call, String url) { provider(activity, call, url); }

    private static void provider(android.content.Context context, String call, String url) {
        context.getContentResolver().call(android.net.Uri.parse("content://" + LocalFileProvider.AUTHORITY), call,
                android.net.Uri.parse(url).getLastPathSegment(), null);
    }

    private String said() {
        StringBuilder all = new StringBuilder();
        java.util.ArrayDeque<android.view.accessibility.AccessibilityNodeInfo> nodes = new java.util.ArrayDeque<>();
        android.view.accessibility.AccessibilityNodeInfo root = instrumentation.getUiAutomation().getRootInActiveWindow();
        if (root != null) nodes.add(root);
        while (!nodes.isEmpty()) {
            android.view.accessibility.AccessibilityNodeInfo node = nodes.remove();
            if (node.getText() != null) all.append(node.getText()).append('\n');
            for (int i = 0; i < node.getChildCount(); i++) if (node.getChild(i) != null) nodes.add(node.getChild(i));
        }
        return all.toString();
    }

    /** One message with this in it, closed with OK, and no other one after it. */
    private void oneMessage(String when, String text) throws Exception {
        long deadline = SystemClock.uptimeMillis() + 10000;
        String said = said();
        while (!said.contains(text) && SystemClock.uptimeMillis() < deadline) {
            SystemClock.sleep(300);
            said = said();
        }
        shot("message-" + when.replace(' ', '-'));
        assertTrue(when + ": the message is \"" + said + "\"", said.contains(text));
        button(android.R.string.ok);
        SystemClock.sleep(1000);
        said = said();
        assertFalse(when + ": a second message, " + said, button(android.R.string.ok, 1000) || button(android.R.string.cancel, 1000));
    }

    /** A mail or a chat lets another app only read its files. */
    private void opensAsACopy(String refusal) throws Exception {
        startAndType();
        String good = file("only-read", new byte[0]);
        assertEquals("Save As", 1, (int) ui(() -> NativeLib.onFileSaveAs(good)));
        ui(() -> { NativeLib.setStateFilename(""); return null; });
        byte[] state = content(good);
        provider(refusal, good);
        try {
            Bitmap inTheFile = typed;
            press('4');
            typed = settled();
            assertFalse("another number is on the display now", typed.sameAs(inTheFile));
            choose(good);
            oneMessage(refusal, "can only be read");
            typed = inTheFile;
            assertSameCalculator(refusal, "");
            press('5');
            typed = settled();
            assertFalse("typing shows on the display", typed.sameAs(inTheFile));
            startAgain(refusal, "");
            assertArrayEquals("nothing was written to the file", state, content(good));
        } finally {
            provider("whole", good);
        }
    }

    /** The HP-71B opens it under its name, as in 1.0. The file stays as it is, and what is typed is not lost. */
    private void on71(String refusal) throws Exception {
        startAndType();
        String good = file("only-read", new byte[0]);
        assertEquals("Save As", 1, (int) ui(() -> NativeLib.onFileSaveAs(good)));
        ui(() -> { NativeLib.setStateFilename(""); return null; });
        byte[] state = content(good);
        provider(refusal, good);
        try {
            Bitmap inTheFile = typed;
            press('4');
            choose(good);
            android.util.Log.i("TestResult", "ON71 " + refusal + " said: " + said().replace('\n', '/') + " name: " + ui(NativeLib::getCurrentFilename));
            shot("on71-" + refusal);
            typed = inTheFile;
            assertSameCalculator(refusal, good);
            press('5');
            typed = settled();
            assertFalse("typing shows on the display", typed.sameAs(inTheFile));
            close();
            instrumentation.removeMonitor(starts);
            watching = false;
            launch(null);
            await("started again", NativeLib::isDocumentAvailable);
            SystemClock.sleep(3000);
            android.util.Log.i("TestResult", "ON71 " + refusal + " after the start said: " + said().replace('\n', '/') + " name: " + ui(NativeLib::getCurrentFilename));
            shot("on71-again-" + refusal);
            await("what was typed is there", () -> picture().sameAs(typed));
            assertArrayEquals("nothing was written to the file", state, content(good));
        } finally {
            provider("whole", good);
        }
    }

    @Test public void aFileThatMayOnlyBeReadOpens() throws Exception { if (Family.is71()) on71("read-only"); else opensAsACopy("read-only"); }

    @Test public void aFileWithoutThePermissionToWriteOpens() throws Exception { if (Family.is71()) on71("refuse-writing"); else opensAsACopy("refuse-writing"); }

    /** Gone, not allowed, or a provider that fails: one true message, and the open calculator goes on. */
    @Test public void aFileThatCannotBeReadIsToldOnce() throws Exception {
        startAndType();
        choose("content://" + LocalFileProvider.AUTHORITY + "/gone");
        oneMessage("gone", "cannot be opened");
        assertSameCalculator("gone", "");
        for (String refusal : new String[] {"no-permission", "broken"}) {
            String url = file(refusal, "Emu".getBytes("ISO-8859-1"));
            provider(refusal, url);
            try {
                choose(url);
                oneMessage(refusal, refusal.equals("broken") ? "cannot be opened" : "does not allow");
                assertSameCalculator(refusal, "");
            } finally {
                provider("whole", url);
            }
        }
        press('4');
        Bitmap before = typed;
        typed = settled();
        assertFalse("the calculator goes on", typed.sameAs(before));
    }

    /** The open calculator is in this file, and the app is closed. */
    private String savedAndClosed(String name) throws Exception {
        startAndType();
        return savedAndClosed(name, null);
    }

    /** What the phone shows of the calculator, without the bars of the system. */
    private Bitmap onScreen() throws Exception {
        android.graphics.Rect window = new android.graphics.Rect();
        ui(() -> { activity.getWindow().getDecorView().getWindowVisibleDisplayFrame(window); return null; });
        Bitmap all = instrumentation.getUiAutomation().takeScreenshot().copy(Bitmap.Config.ARGB_8888, false);
        assertTrue(window.intersect(0, 0, all.getWidth(), all.getHeight()));
        return Bitmap.createBitmap(all, window.left, window.top, window.width(), window.height());
    }

    private static double differs(Bitmap a, Bitmap b) {
        if (a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight()) return 1;
        int[] p = new int[a.getWidth() * a.getHeight()], q = new int[p.length];
        a.getPixels(p, 0, a.getWidth(), 0, 0, a.getWidth(), a.getHeight());
        b.getPixels(q, 0, a.getWidth(), 0, 0, a.getWidth(), a.getHeight());
        int n = 0;
        for (int i = 0; i < p.length; i++) if (p[i] != q[i]) n++;
        return (double) n / p.length;
    }

    /** The whole calculator is on the phone's screen as it was before (a cursor may blink), not only in memory. */
    private void assertSameScreen(String when) throws Exception {
        long deadline = SystemClock.uptimeMillis() + 15000;
        Bitmap now = onScreen();
        while (differs(now, shown) > 0.003 && SystemClock.uptimeMillis() < deadline) {
            SystemClock.sleep(300);
            now = onScreen();
        }
        android.util.Log.i("TestResult", when + ": differs from the screen before in " + differs(now, shown));
        save("screen-before-" + when.replace(' ', '-'), shown);
        save("screen-after-" + when.replace(' ', '-'), now);
        assertTrue(when + ": the phone shows the calculator as before", differs(now, shown) <= 0.003);
    }

    /** @param custom a folder for a faceplate of the user's own, or null for the built-in one */
    private String savedAndClosed(String name, java.io.File custom) throws Exception {
        if (custom != null) {
            String kml = ui(NativeLib::getCurrentKml), old = ui(NativeLib::getEmuDirectory), folder = custom.getPath() + "/";
            assertTrue(custom.mkdir());
            java.io.File[] files = new java.io.File(old).listFiles();
            if (files != null) for (java.io.File file : files) java.nio.file.Files.copy(file.toPath(), new java.io.File(custom, file.getName()).toPath());
            else for (String file : activity.getAssets().list("calculators"))       // the files of the 42 and 71
                if (file.startsWith(Family.is42() ? "real32sii-adaptive" : "real71b-adaptive") || file.matches("(?i)keyb.*|kbd-.*|.*[.](rom|bin)"))
                    try (java.io.InputStream in = activity.getAssets().open("calculators/" + file)) {
                        java.nio.file.Files.copy(in, new java.io.File(custom, file).toPath());
                    }
            assertTrue(new java.io.File(custom, kml).renameTo(new java.io.File(custom, "my-own.kml")));
            int result = ui(() -> NativeLib.onViewScript("my-own.kml", folder));
            // (the HP-71B reports success for the old faceplate too)
            assertTrue("VOID: the own faceplate, " + result + ", " + ui(NativeLib::getKMLLog),
                    result == 1 && "my-own.kml".equals(ui(NativeLib::getCurrentKml)));
            // The app does this after every change of the faceplate: the layout for the way the phone is held.
            java.lang.reflect.Method orient = activity.getClass().getDeclaredMethod("orientCurrentFace");
            orient.setAccessible(true);
            ui(() -> orient.invoke(activity));
            SystemClock.sleep(1000);
            EmuApplication.getSettings().putString("settings_kml_folder_embedded", folder);
            typed = settled();
        }
        SystemClock.sleep(1000);
        shown = onScreen();
        String good = file(name, new byte[0]);
        assertEquals("Save As", 1, (int) ui(() -> NativeLib.onFileSaveAs(good)));
        java.lang.reflect.Method note = activity.getClass().getDeclaredMethod("saveLastDocument", String.class);
        note.setAccessible(true);
        ui(() -> note.invoke(activity, good));
        close();
        instrumentation.removeMonitor(starts);
        watching = false;
        return good;
    }

    /** No copy of the open calculator can be made, as with a full storage: nothing can replace this directory with a file. */
    private java.io.File refuseTheCopy() throws Exception {
        java.io.File blocker = new java.io.File(instrumentation.getTargetContext().getNoBackupFilesDir(), "previous-" + Family.id() + ".state");
        assertTrue(blocker.mkdir());
        assertTrue(new java.io.File(blocker, "occupied").createNewFile());
        return blocker;
    }

    private static void allowTheCopy(java.io.File blocker) {
        new java.io.File(blocker, "occupied").delete();
        blocker.delete();
    }

    /** The last file is gone, and there is no room for a copy of the calculator that is still open: it goes on without a file. */
    @Test public void aLastFileThatIsGoneAndNoRoomForACopy() throws Exception {
        String good = savedAndClosed("last-no-room");
        android.content.ContentResolver files = instrumentation.getTargetContext().getContentResolver();
        assertEquals("the file is deleted", 1, files.delete(android.net.Uri.parse(good), null, null));
        java.io.File blocker = refuseTheCopy();
        try {
            launch(null);
            expectStorageWarning("no choice to open a file that is gone", false);
            oneMessage("gone, no copy", "cannot be opened");
            shot("gone-no-copy");
            await("the calculator is on the screen", () -> screen(activity.getWindow().getDecorView()).isShown());
            assertSameScreen("gone, no copy");
            assertSameCalculator("gone, no copy", "");
            goesOn("gone, no copy");
        } finally {
            allowTheCopy(blocker);
        }
        // With room again it is kept as every calculator without a file.
        typed = settled();
        startAgain("gone, with room again", "");
    }

    /** The user's own faceplate was in the folder of the last file, and both are gone. */
    @Test public void theFaceplateIsGoneWithTheLastFile() throws Exception { withoutTheFaceplate(true); }

    /** The last file is there and its faceplate is not: Cancel. */
    @Test public void cancelAtTheStartWithoutTheFaceplate() throws Exception { withoutTheFaceplate(false); }

    private void withoutTheFaceplate(boolean fileToo) throws Exception {
        String when = fileToo ? "file and faceplate gone" : "faceplate gone, Cancel";
        java.io.File custom = new java.io.File(instrumentation.getTargetContext().getFilesDir(), "own-face-" + System.nanoTime());
        java.io.File blocker = null;
        try {
            startAndType();
            String good = savedAndClosed("own-face", custom);
            for (java.io.File file : custom.listFiles()) assertTrue(file.delete());
            assertTrue(custom.delete());
            if (fileToo) assertEquals("the file is deleted", 1, instrumentation.getTargetContext().getContentResolver()
                    .delete(android.net.Uri.parse(good), null, null));
            blocker = refuseTheCopy();
            launch(null);
            if (fileToo) oneMessage(when, "cannot be opened");
            else storageWarning("cancel-without-the-faceplate", android.R.string.cancel);
            SystemClock.sleep(2000);
            shot("after-" + when.replace(' ', '-'));
            assertTrue(when + ": the calculator is still open", ui(NativeLib::isDocumentAvailable));
            assertTrue(when + ": it is on the screen", ui(() -> screen(activity.getWindow().getDecorView()).isShown()));
            assertSameScreen(when);
            assertSameCalculator(when, fileToo ? "" : good);
            goesOn(when);
        } finally {
            if (blocker != null) allowTheCopy(blocker);
            java.io.File[] left = custom.listFiles();
            if (left != null) for (java.io.File file : left) file.delete();
            custom.delete();
        }
    }

    /** The last file is there, but no room for a copy of the calculator that is still open: Cancel leaves that one on the screen. */
    @Test public void cancelAtTheStartShowsTheOpenCalculator() throws Exception {
        startAndType();
        cancelAtTheStart("Cancel at the start");
    }

    /** The same with the Large Screen, which is painted in its own way. */
    @Test public void cancelAtTheStartShowsTheLargeScreen() throws Exception {
        org.junit.Assume.assumeTrue("only Emu71+ has the Large Screen", Family.is71());
        startAndType("real71b-terminal.kml");
        cancelAtTheStart("Large Screen, Cancel");
    }

    private void cancelAtTheStart(String when) throws Exception {
        String good = savedAndClosed("last-cancel", null);
        byte[] state = content(instrumentation.getTargetContext(), good);
        java.io.File blocker = refuseTheCopy();
        try {
            launch(null);
            storageWarning("cancel-at-the-start", android.R.string.cancel);
            shot("cancelled-at-the-start");
            await("the calculator is on the screen", () -> screen(activity.getWindow().getDecorView()).isShown());
            assertSameScreen(when);
            assertSameCalculator(when, good);
            assertArrayEquals("the file is unchanged", state, content(good));
            goesOn(when);
        } finally {
            allowTheCopy(blocker);
        }
    }

    /** The next start wants the last file, and it is no longer there. */
    @Test public void aLastFileThatIsGoneIsToldOnce() throws Exception {
        String good = savedAndClosed("last");
        android.content.ContentResolver files = instrumentation.getTargetContext().getContentResolver();
        assertEquals("the file is deleted", 1, files.delete(android.net.Uri.parse(good), null, null));
        launch(null);
        oneMessage("last file gone", "cannot be opened");
        // the app has not ended since: the calculator that was open is there again, from its private copy
        android.util.Log.i("TestResult", "gone, now: " + ui(NativeLib::isDocumentAvailable) + " name: " + ui(NativeLib::getCurrentFilename));
        assertSameCalculator("last file gone", good);
        goesOn("last file gone");
    }

    /** The next start wants the last file, and it is damaged. */
    @Test public void aLastFileThatIsDamagedLeavesTheCalculator() throws Exception {
        startAndType();
        String good = file("last-half", new byte[0]);
        assertEquals("Save As", 1, (int) ui(() -> NativeLib.onFileSaveAs(good)));
        java.lang.reflect.Method note = activity.getClass().getDeclaredMethod("saveLastDocument", String.class);
        note.setAccessible(true);
        ui(() -> note.invoke(activity, good));
        close();
        instrumentation.removeMonitor(starts);
        watching = false;
        android.content.Context app = instrumentation.getTargetContext();
        byte[] half = java.util.Arrays.copyOf(content(app, good), 700);
        try (java.io.OutputStream out = app.getContentResolver().openOutputStream(android.net.Uri.parse(good), "rwt")) { out.write(half); }
        launch(null);
        SystemClock.sleep(3000);
        shot("last-file-damaged");
        android.util.Log.i("TestResult", "last file damaged, said: " + said().replace('\n', '/'));
        while (button(android.R.string.cancel, 1500) || button(android.R.string.ok, 1500)) { }
        await("last file damaged: a calculator is open", NativeLib::isDocumentAvailable);
        await("last file damaged: the display is as it was", () -> picture().sameAs(typed));
        goesOn("last file damaged");
        assertArrayEquals("the damaged file is unchanged", half, content(app, good));
    }

    /** The calculator does not only show its display: it takes a key. The cursor of some blinks. */
    private void goesOn(String when) throws Exception {
        java.util.List<Bitmap> seen = new java.util.ArrayList<>();
        int changes = 0;
        for (int i = 0; i < 40; i++) {
            Bitmap now = lcd();
            if (i > 0 && !now.sameAs(seen.get(seen.size() - 1))) changes++;
            if (i == 0 || !now.sameAs(seen.get(seen.size() - 1))) seen.add(now);
            SystemClock.sleep(100);
        }
        android.util.Log.i("TestResult", when + ": the display changed " + changes + " times without a key");
        press('4');
        await(when + ": the calculator takes a key", () -> {
            Bitmap now = picture();
            for (Bitmap b : seen) if (now.sameAs(b)) return false;
            return true;
        });
        android.util.Log.i("TestResult", when + ": it takes a key");
    }

    private java.util.Set<?> recentFiles() throws Exception {
        java.lang.reflect.Field recent = activity.getClass().getDeclaredField("mruLinkedHashMap");
        recent.setAccessible(true);
        return ui(() -> new java.util.HashSet<>(((java.util.Map<?, ?>) recent.get(activity)).keySet()));
    }

    /** The user's own file cannot be written at one start: it opens as a copy, and stays the recent file it was. */
    @Test public void aLastFileThatRefusesWritingOnceStaysARecentFile() throws Exception {
        startAndType();
        String good = file("own", new byte[0]);
        assertEquals("Save As", 1, (int) ui(() -> NativeLib.onFileSaveAs(good)));
        java.lang.reflect.Method note = activity.getClass().getDeclaredMethod("saveLastDocument", String.class);
        note.setAccessible(true);
        ui(() -> note.invoke(activity, good));
        close();
        byte[] state = content(instrumentation.getTargetContext(), good);
        instrumentation.removeMonitor(starts);
        watching = false;
        provider(instrumentation.getTargetContext(), "refuse-writing", good);
        try {
            launch(null);
            if (Family.is71()) {
                await("own file refuses: open", NativeLib::isDocumentAvailable);
                SystemClock.sleep(3000);
                android.util.Log.i("TestResult", "ON71 own said: " + said().replace('\n', '/') + " name: " + ui(NativeLib::getCurrentFilename));
            } else oneMessage("own file refuses", "can only be read");
            assertSameCalculator("own file refuses", Family.is71() ? good : "");
            assertTrue("still a recent file: " + recentFiles(), recentFiles().contains(good));
        } finally {
            provider(instrumentation.getTargetContext(), "whole", good);
        }
        assertArrayEquals("the file is unchanged", state, content(good));
        choose(good);
        assertSameCalculator("own file again", good);
        assertTrue("a recent file again: " + recentFiles(), recentFiles().contains(good));
    }

    private void typeAndSave(String when, int key, String good) throws Exception {
        while (button(android.R.string.ok, 1000)) { }      // whatever else was said
        assertSameCalculator(when, good);
        press(key);
        Bitmap before = typed;
        typed = settled();
        assertFalse(when + ": typing shows on the display", typed.sameAs(before));
        assertEquals(when + ": Save", 1, (int) ui(NativeLib::onFileSave));
        startAgain(when, good);
    }

    @Test public void loadWarningAsksAboutNextTime() throws Exception {
        org.junit.Assume.assumeFalse(Family.is71());
        startAndType();
        Settings settings = EmuApplication.getSettings();
        String key = "settings_objectloadwarning";
        boolean specified = settings.hasValue(key);
        boolean previous = settings.getBoolean(key, true);
        try {
            if (specified) settings.removeValue(key);
            java.lang.reflect.Method load = activity.getClass().getDeclaredMethod("OnObjectLoad");
            load.setAccessible(true);
            for (int reply : new int[]{R.string.message_yes, R.string.message_no, 0}) {
                sent.clear();
                ui(() -> load.invoke(activity));
                if (reply != 0) {
                    assertTrue("the warning comes before the picker", sent.isEmpty());
                    button(reply);
                }
                assertEquals("the picker opened", 1, sent.size());
                assertEquals(Intent.ACTION_OPEN_DOCUMENT, sent.get(0).getAction());
                assertEquals("show next time", reply == R.string.message_yes, settings.getBoolean(key, true));
                if (reply == R.string.message_no) {
                    String saved = file("no-warning", new byte[0]);
                    assertEquals(1, (int) ui(() -> NativeLib.onFileSaveAs(saved)));
                    settings.putBoolean(key, true);
                    choose(saved);
                    assertEquals(saved, NativeLib.getCurrentFilename());
                    assertFalse("No survives reopening", settings.getBoolean(key, true));
                }
            }
        } finally {
            if (specified) settings.putBoolean(key, previous);
            else settings.removeValue(key);
        }
    }

    private void button(int text) throws Exception {
        assertTrue("a question with " + activity.getString(text), button(text, 10000));
    }

    private boolean button(int text, long wait) {
        String label = activity.getString(text);
        long deadline = SystemClock.uptimeMillis() + wait;
        do {
            android.view.accessibility.AccessibilityNodeInfo window = instrumentation.getUiAutomation().getRootInActiveWindow();
            if (window != null)
                for (android.view.accessibility.AccessibilityNodeInfo node : window.findAccessibilityNodeInfosByText(label))
                    if (node.isClickable() && label.equalsIgnoreCase(String.valueOf(node.getText()))) {
                        node.performAction(android.view.accessibility.AccessibilityNodeInfo.ACTION_CLICK);
                        SystemClock.sleep(1000);
                        return true;
                    }
            SystemClock.sleep(200);
        } while (SystemClock.uptimeMillis() < deadline);
        return false;
    }

    /** A calculator that has no file yet comes back too, with what was typed after the file that did not open. */
    @Test public void afterADamagedFileACalculatorWithoutAFileIsKept() throws Exception {
        startAndType();
        String good = file("good", new byte[0]);
        assertEquals("Save As", 1, (int) ui(() -> NativeLib.onFileSaveAs(good)));
        ui(() -> { NativeLib.setStateFilename(""); return null; });
        choose(file("cut", java.util.Arrays.copyOf(content(good), 700)));
        assertSameCalculator("cut off", "");
        press('4');
        Bitmap before = typed;
        typed = settled();
        assertFalse("typing shows on the display", typed.sameAs(before));
        startAgain("never saved to a file", "");
    }

    /** Leaves the app and starts it again; the calculator then comes from what was saved. */
    private void startAgain(String when, String name) throws Exception {
        close();
        if (watching) instrumentation.removeMonitor(starts);      // it would take this start for one of the app's own
        launch(null);
        if (watching) instrumentation.addMonitor(starts);
        await(when + ": started again", NativeLib::isDocumentAvailable);
        SystemClock.sleep(2000);
        assertSameCalculator(when + ", started again", name);
    }
}
