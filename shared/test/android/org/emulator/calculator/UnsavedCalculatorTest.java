package org.emulator.calculator;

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

/**
 * A calculator that was never saved to a file is still there, with what was typed, when the app starts again; and so
 * is one whose last save was cut short.
 */
@RunWith(AndroidJUnit4.class)
public class UnsavedCalculatorTest {
    private Instrumentation instrumentation;
    private Activity activity;

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    @Before public void start() {
        instrumentation = InstrumentationRegistry.getInstrumentation();
        UnsavedState.discard(instrumentation.getTargetContext());
    }

    @After public void finish() throws Exception {
        close();
        UnsavedState.discard(instrumentation.getTargetContext());
        for (java.io.File file : instrumentation.getTargetContext().getNoBackupFilesDir().listFiles())
            if (file.getName().startsWith("aside-")) file.delete();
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

    @Test public void neverSavedCalculatorComesBack() throws Exception {
        // Not the face the app starts with, so that a fresh calculator cannot pass for this one.
        String kml = Family.is28() ? "real28c-adaptive-compact.kml" : Family.is42() ? "real32sii-adaptive.kml"
                : Family.is48() ? "real39g-adaptive.kml" : "real71b-adaptive-compact.kml";
        // A file was open before: New must still give a new calculator.
        EmuApplication.getSettings().putString("lastDocument",
                new java.io.File(instrumentation.getTargetContext().getFilesDir(), "earlier-state").getAbsolutePath());
        launch(kml);
        awaitCalculator(kml);
        if (Family.is48()) press(117);     // F6 is OK: a new HP 39G shows "Memory Clear" and takes no digits before
        Bitmap empty = lcd();
        press('1', '2', '3', '4', '5');
        Bitmap typed = lcd();
        assertFalse("typing shows on the display", typed.sameAs(empty));
        assertEquals("never saved", "", NativeLib.getCurrentFilename());
        close();
        assertTrue("the calculator is kept", UnsavedState.file(instrumentation.getTargetContext()).isFile());

        launch(null);
        awaitCalculator(kml);
        assertEquals("still without a file", "", NativeLib.getCurrentFilename());
        // (the HP-71B's cursor blinks)
        await("the display is as it was left", () -> picture().sameAs(typed));
    }

    private static String otherFace() {
        return Family.is28() ? "real28c-adaptive-compact.kml" : Family.is42() ? "real32sii-adaptive.kml"
                : Family.is48() ? "real39g-adaptive.kml" : "real71b-adaptive-compact.kml";
    }

    private boolean onDisk(String text) throws Exception {
        java.io.File[] files = new java.io.File(instrumentation.getTargetContext().getApplicationInfo().dataDir, "shared_prefs").listFiles();
        if (files != null) for (java.io.File file : files) if (contains(file, text)) return true;
        return false;
    }

    private static boolean contains(java.io.File file, String text) throws Exception {
        byte[] bytes = new byte[(int) file.length()];
        try (java.io.DataInputStream in = new java.io.DataInputStream(new java.io.FileInputStream(file))) {
            in.readFully(bytes);
        }
        return new String(bytes, java.nio.charset.StandardCharsets.ISO_8859_1).contains(text);
    }

    /** The app may be killed in front, so none of this may wait until it goes to the background. */
    @Test public void newCalculatorIsKeptAtOnce() throws Exception {
        java.io.File copy = UnsavedState.file(instrumentation.getTargetContext());
        assertTrue("no older copy", !copy.exists() || copy.delete());
        launch(otherFace());
        awaitCalculator(otherFace());
        assertTrue("the new calculator is kept", copy.isFile());
        String folder = EmuApplication.getSettings().getString("settings_kml_folder_embedded", "");
        // Only the Emu48+ part has a folder for its own faceplates too; the others name one from outside.
        if (Family.is48()) assertFalse("its faceplate has a folder", folder.isEmpty());
        if (!folder.isEmpty()) assertTrue("the copy names the folder of its faceplate", contains(copy, new java.io.File(folder).getName()));
    }

    /** The list of faceplates while it is open: the activity's only dialog field. */
    private android.widget.ListView faceList() throws Exception {
        for (java.lang.reflect.Field field : activity.getClass().getDeclaredFields()) {
            if (field.getType() != androidx.appcompat.app.AlertDialog.class) continue;
            field.setAccessible(true);
            androidx.appcompat.app.AlertDialog dialog = (androidx.appcompat.app.AlertDialog) field.get(activity);
            if (dialog != null && dialog.isShowing()) return dialog.getListView();
        }
        return null;
    }

    /** Chooses an entry of the list of faceplates for the calculator that is open. */
    private void chooseFace(int row) throws Exception {
        java.lang.reflect.Method change = activity.getClass().getDeclaredMethod("OnViewScript");
        change.setAccessible(true);
        ui(() -> change.invoke(activity));
        await("the list of faceplates shows entry " + row, () -> faceList() != null && faceList().getChildAt(row) != null);
        assertTrue("the entry takes the tap", ui(() -> {
            android.widget.ListView faces = faceList();
            return faces.performItemClick(faces.getChildAt(row), row, faces.getItemIdAtPosition(row));
        }));
        SystemClock.sleep(3000);
    }

    @Test public void anotherFaceIsKeptAtOnce() throws Exception {
        java.io.File copy = UnsavedState.file(instrumentation.getTargetContext());
        launch(otherFace());
        awaitCalculator(otherFace());
        assertTrue("the copy names the first faceplate", contains(copy, otherFace()));
        String face = otherFace();
        // One of the first two entries is another one.
        for (int row = 0; row < 2 && face.equals(otherFace()); row++) {
            chooseFace(row);
            face = ui(() -> KmlChoice.fileName(NativeLib.getCurrentKml()));
        }
        assertFalse("another faceplate is on the screen", face.equals(otherFace()));
        assertTrue("the copy names it before the app is left", contains(copy, face));
    }

    @Test public void fileIsNotedBeforeTheCopyGoes() throws Exception {
        java.io.File copy = UnsavedState.file(instrumentation.getTargetContext());
        launch(otherFace());
        awaitCalculator(otherFace());
        ui(() -> { UnsavedState.keep(activity); return null; });
        assertTrue("the calculator without a file is kept", copy.isFile());
        String before = EmuApplication.getSettings().getString("lastDocument", ""), url = "content://test/saved-" + System.nanoTime();
        java.lang.reflect.Method save = activity.getClass().getDeclaredMethod("saveLastDocument", String.class);
        save.setAccessible(true);
        ui(() -> save.invoke(activity, url));
        try {
            assertTrue("the file is noted on the disk", onDisk(url));
            assertFalse("the copy is gone", copy.exists());
        } finally {
            ui(() -> save.invoke(activity, before));
        }
    }

    @Test public void recoveryDoesNotReplaceAnotherCalculator() throws Exception {
        String url = savedCalculator();
        byte[] first = document(url);
        Bitmap saved = lcd();
        press('3', '4');
        Bitmap typed = lcd();
        provider("cut", url, 300);
        assertEquals(0, (int) ui(NativeLib::onFileSave));
        assertTrue(NativeLib.hasStateFileRecovery(url));
        provider("whole", url, 0);
        String other = url + "-other";
        assertEquals(1, (int) ui(() -> NativeLib.onFileSaveAs(other)));
        byte[] replacement = Family.is71() ? document(other) : first;
        try (java.io.OutputStream out = activity.getContentResolver().openOutputStream(android.net.Uri.parse(url), "wt")) {
            out.write(replacement);
        }
        java.lang.reflect.Method open = activity.getClass().getDeclaredMethod("onFileOpen", String.class, Intent.class, String.class);
        open.setAccessible(true);
        ui(() -> open.invoke(activity, url, null, null));
        Bitmap expected = Family.is71() ? saved : typed;
        await("the recovered calculator", () -> picture().sameAs(expected));
        String name = ui(NativeLib::getCurrentFilename);
        EmuApplication.getSettings().putBoolean("settings_autosave", true);
        close();
        org.junit.Assert.assertArrayEquals("autosave left the replacement alone", replacement, document(url));
        assertEquals("Save As is needed", "", name);
        launch(null);
        awaitCalculator(otherFace());
        await("the recovery survives a restart", () -> picture().sameAs(expected));
    }

    @Test public void saveAsSurvivesRecreation() throws Exception {
        String url = savedCalculator();
        byte[] first = document(url);
        Bitmap saved = lcd();
        press('3', '4');
        Bitmap typed = lcd();
        assertFalse(typed.sameAs(saved));
        String other = url + "-other";
        for (boolean cancel : new boolean[]{true, false}) {
            // Let Android destroy and create the activity while the picker answer is outstanding.
            android.content.IntentFilter filter = new android.content.IntentFilter(Intent.ACTION_CREATE_DOCUMENT);
            filter.addCategory(Intent.CATEGORY_OPENABLE);
            filter.addDataType("*/*");
            Instrumentation.ActivityMonitor picker = instrumentation.addMonitor(filter, null, true);
            java.lang.reflect.Method start = activity.getClass().getDeclaredMethod("OnFileSaveAs");
            start.setAccessible(true);
            try {
                ui(() -> start.invoke(activity));
                assertEquals("Save As launched the picker", 1, picker.getHits());
            } finally {
                instrumentation.removeMonitor(picker);
            }
            Activity old = activity;
            Instrumentation.ActivityMonitor monitor = instrumentation.addMonitor(old.getClass().getName(), null, false);
            try {
                ui(() -> { old.recreate(); return null; });
                activity = monitor.waitForActivityWithTimeout(30000);
                assertTrue("the activity was replaced", activity != null && activity != old);
            } finally {
                instrumentation.removeMonitor(monitor);
            }
            awaitCalculator(otherFace());
            java.lang.reflect.Method result = activity.getClass().getDeclaredMethod("onActivityResult", int.class, int.class, Intent.class);
            result.setAccessible(true);
            int request = activity.getClass().getField("INTENT_GETSAVEFILENAME").getInt(null);
            ui(() -> result.invoke(activity, request, cancel ? Activity.RESULT_CANCELED : Activity.RESULT_OK,
                    cancel ? null : new Intent().setData(android.net.Uri.parse(other))));
            org.junit.Assert.assertArrayEquals("Save As left A alone", first, document(url));
            assertEquals(cancel ? url : other, ui(NativeLib::getCurrentFilename));
            if (cancel) await("cancel kept the changes on screen", () -> picture().sameAs(typed));
        }
        EmuApplication.getSettings().putBoolean("settings_autosave", false);
        close();
        launch(null);
        awaitCalculator(otherFace());
        assertEquals(other, ui(NativeLib::getCurrentFilename));
        await("B has the changes", () -> picture().sameAs(typed));
    }

    private byte[] document(String url) throws Exception {
        try (java.io.InputStream in = instrumentation.getTargetContext().getContentResolver().openInputStream(android.net.Uri.parse(url))) {
            java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
            byte[] buffer = new byte[8192];
            for (int n; (n = in.read(buffer)) > 0; ) out.write(buffer, 0, n);
            return out.toByteArray();
        }
    }

    private void provider(String method, String url, long bytes) {
        android.os.Bundle extras = new android.os.Bundle();
        extras.putLong("bytes", bytes);
        android.net.Uri uri = android.net.Uri.parse(url);
        instrumentation.getTargetContext().getContentResolver().call(uri, method, uri.getLastPathSegment(), extras);
    }

    /** A calculator on the screen that is saved to a document, and that document. */
    private String savedCalculator() throws Exception {
        launch(otherFace());
        awaitCalculator(otherFace());
        if (Family.is48()) press(117);     // as in the first test
        press('1', '2');
        String url = "content://" + LocalFileProvider.AUTHORITY + "/safe-" + System.nanoTime() + "." + Family.id();
        assertEquals("Save As", 1, (int) ui(() -> NativeLib.onFileSaveAs(url)));
        assertFalse("no copy is left after a save", NativeLib.hasStateFileRecovery(url));
        java.lang.reflect.Method note = activity.getClass().getDeclaredMethod("saveLastDocument", String.class);
        note.setAccessible(true);
        ui(() -> note.invoke(activity, url));
        return url;
    }

    /** The document takes only a part of the save, now and when the app is left: the next start has the calculator all the same. */
    @Test public void saveThatWasCutShortLosesNothing() throws Exception {
        String url = savedCalculator();
        byte[] first = document(url);
        Bitmap saved = lcd();
        press('3', '4');
        Bitmap typed = lcd();
        assertFalse("the display shows what was typed", typed.sameAs(saved));
        provider("cut", url, 300);
        assertEquals("the save fails", 0, (int) ui(() -> NativeLib.onFileSave()));
        assertFalse("the document is damaged", java.util.Arrays.equals(first, document(url)));
        assertTrue("there is a complete copy", NativeLib.hasStateFileRecovery(url));

        close();
        launch(null);
        awaitCalculator(otherFace());
        assertEquals("the recovery has no writable link", "", ui(NativeLib::getCurrentFilename));
        // The Emu71+ keeps the state of the save before.
        Bitmap expected = Family.is71() ? saved : typed;
        await("the display is as it was saved", () -> picture().sameAs(expected));

        provider("whole", url, 0);
        assertEquals("the document can be written again", 1, (int) ui(() -> NativeLib.onFileSaveAs(url)));
        java.lang.reflect.Method note = activity.getClass().getDeclaredMethod("saveLastDocument", String.class);
        note.setAccessible(true);
        ui(() -> note.invoke(activity, url));
        assertFalse("the copy is gone", NativeLib.hasStateFileRecovery(url));
        close();
        launch(null);
        awaitCalculator(otherFace());
        await("the document itself has it now", () -> picture().sameAs(expected));
    }

    /** A provider without a real file, as cloud storage may be, cannot set the length of a document. */
    @Test public void providerWithoutARealFileTakesTheSave() throws Exception {
        String url = savedCalculator();
        press('3', '4');
        provider("proxy", url, 0);
        try (android.os.ParcelFileDescriptor pfd = instrumentation.getTargetContext().getContentResolver()
                .openFileDescriptor(android.net.Uri.parse(url), "rw")) {
            String answer = "it sets a length";
            try {
                android.system.Os.ftruncate(pfd.getFileDescriptor(), pfd.getStatSize());
            } catch (android.system.ErrnoException e) {
                answer = e.getMessage();
            }
            android.util.Log.i("UnsavedCalculator", "the provider without a real file: " + answer);
        }
        assertEquals("the save", 1, (int) ui(() -> NativeLib.onFileSave()));
        assertFalse("no copy is left", NativeLib.hasStateFileRecovery(url));
        Bitmap typed = lcd();
        provider("whole", url, 0);
        close();
        launch(null);
        awaitCalculator(otherFace());
        await("the document has what was typed", () -> picture().sameAs(typed));
    }

    /** The same provider, and the old document is longer: its last bytes would stay behind the new ones, so this is no save. */
    @Test public void documentThatCannotBeShortenedLosesNothing() throws Exception {
        String url = savedCalculator();
        try (java.io.OutputStream more = instrumentation.getTargetContext().getContentResolver()
                .openOutputStream(android.net.Uri.parse(url), "wa")) {
            more.write(new byte[5000]);
        }
        byte[] longer = document(url);
        press('3', '4');
        Bitmap typed = lcd();
        provider("proxy", url, 0);
        assertEquals("the save fails", 0, (int) ui(() -> NativeLib.onFileSave()));
        if (Family.is71()) {     // puts back what was there
            org.junit.Assert.assertArrayEquals("the document is as it was", longer, document(url));
            assertFalse("nothing to recover", NativeLib.hasStateFileRecovery(url));
        } else {
            assertTrue("there is a complete copy", NativeLib.hasStateFileRecovery(url));
            close();
            launch(null);
            awaitCalculator(otherFace());
            assertEquals("the recovery has no writable link", "", ui(NativeLib::getCurrentFilename));
            await("the display is as it was saved", () -> picture().sameAs(typed));
        }
        provider("whole", url, 0);
        assertEquals("the next save", 1, (int) ui(() -> NativeLib.onFileSaveAs(url)));
        assertFalse("no copy is left", NativeLib.hasStateFileRecovery(url));
    }

    @Test public void refusedSaveLeavesTheDocument() throws Exception {
        String url = savedCalculator();
        byte[] first = document(url);
        press('3', '4');
        provider("cut", url, 0);
        assertEquals("the save fails", 0, (int) ui(() -> NativeLib.onFileSave()));
        org.junit.Assert.assertArrayEquals("the document is as it was", first, document(url));
        assertFalse("nothing to recover", NativeLib.hasStateFileRecovery(url));
        assertEquals("the calculator has its document still", url, ui(NativeLib::getCurrentFilename));
        provider("whole", url, 0);
        assertEquals("the next save", 1, (int) ui(() -> NativeLib.onFileSave()));
    }

    // ---- what the app keeps of its own accord, and tells

    private android.app.AlertDialog kept() throws Exception {
        java.lang.reflect.Field box = Class.forName("org.emulator.calculator.KeptCalculator").getDeclaredField("box");
        box.setAccessible(true);
        return ui(() -> {
            android.app.AlertDialog dialog = (android.app.AlertDialog) box.get(null);
            return dialog != null && dialog.isShowing() ? dialog : null;
        });
    }

    private void awaitKept(String what) throws Exception {
        for (int i = 0; i < 100 && kept() == null; i++) SystemClock.sleep(100);
        org.junit.Assert.assertNotNull(what, kept());
        SystemClock.sleep(500);
        TestDisplay.save(activity, "kept-" + what.replace(' ', '-'), instrumentation.getUiAutomation().takeScreenshot());
    }

    private void answerKept(int button) throws Exception {
        android.app.AlertDialog dialog = kept();
        ui(() -> dialog.getButton(button).performClick());
        SystemClock.sleep(1500);
    }

    private void leave() throws Exception {
        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });
    }

    private void comeBack() throws Exception {
        ui(() -> { instrumentation.callActivityOnResume(activity); return null; });
        SystemClock.sleep(1500);
    }

    private void replace(String url, byte[] content) throws Exception {
        try (java.io.OutputStream out = instrumentation.getTargetContext().getContentResolver().openOutputStream(android.net.Uri.parse(url), "wt")) {
            out.write(content);
        }
        org.junit.Assert.assertArrayEquals("VOID: the document was not replaced", content, document(url));
    }

    private void open(String url) throws Exception {
        java.lang.reflect.Method open = activity.getClass().getDeclaredMethod("onFileOpen", String.class, Intent.class, String.class);
        open.setAccessible(true);
        ui(() -> open.invoke(activity, url, null, null));
        SystemClock.sleep(3000);
    }

    /** A cloud folder brings an older version of the file while the app is in the background. */
    @Test public void aFileChangedOutsideIsNotWrittenOver() throws Exception {
        String url = savedCalculator();
        byte[] first = document(url);
        Bitmap saved = lcd();
        press('3');
        EmuApplication.getSettings().putBoolean("settings_autosave", true);
        leave();
        assertFalse("VOID: leaving did not save", java.util.Arrays.equals(first, document(url)));
        comeBack();
        replace(url, document(url));            // the same content once more, with a new time
        press('4');
        Bitmap typed = lcd();
        leave();
        comeBack();
        assertEquals("the same content is no change", url, ui(NativeLib::getCurrentFilename));

        leave();
        replace(url, first);
        comeBack();
        press('5');
        Bitmap last = lcd();
        assertFalse("VOID: nothing was typed", last.sameAs(typed));
        leave();
        org.junit.Assert.assertArrayEquals("what the other app wrote is still there", first, document(url));
        comeBack();
        awaitKept("file changed");
        assertEquals("the calculator has no file now", "", ui(NativeLib::getCurrentFilename));
        answerKept(android.content.DialogInterface.BUTTON_NEGATIVE);
        for (int i = 0; i < 2; i++) {
            leave();
            comeBack();
            org.junit.Assert.assertNull("told once", kept());
        }
        close();
        org.junit.Assert.assertArrayEquals("still there", first, document(url));
        launch(null);
        awaitCalculator(otherFace());
        await("the calculator that was open is kept", () -> picture().sameAs(last));
        org.junit.Assert.assertNull("told once", kept());
        open(url);
        await("the changed file opens", () -> picture().sameAs(saved));
        assertEquals(url, ui(NativeLib::getCurrentFilename));
        press('6');
        leave();
        assertFalse("and is saved to again", java.util.Arrays.equals(first, document(url)));
        comeBack();
        org.junit.Assert.assertNull("nothing to tell", kept());
    }

    /** A save is cut short, and then another app puts another calculator there: Home must not write over that one. */
    @Test public void aFileChangedAfterACutSaveIsNotWrittenOver() throws Exception {
        String url = savedCalculator();
        byte[] first = document(url);
        press('3', '4');
        assertEquals("VOID: a second document", 1, (int) ui(NativeLib::onFileSave));
        byte[] foreign = first;                         // valid, and neither what is there now nor what the cut save leaves
        assertFalse(java.util.Arrays.equals(foreign, document(url)));
        EmuApplication.getSettings().putBoolean("settings_autosave", true);
        press('5');
        provider("cut", url, 300);
        assertEquals("VOID: the save was not cut", 0, (int) ui(NativeLib::onFileSave));
        assertTrue("VOID: no copy of it", NativeLib.hasStateFileRecovery(url));
        provider("whole", url, 0);
        replace(url, foreign);
        press('6');
        Bitmap last = lcd();
        leave();
        org.junit.Assert.assertArrayEquals("what the other app wrote is still there", foreign, document(url));
        assertTrue("and so is the copy of the cut save", NativeLib.hasStateFileRecovery(url));
        comeBack();
        awaitKept("file changed after a cut save");
        answerKept(android.content.DialogInterface.BUTTON_NEGATIVE);
        close();
        launch(null);
        awaitCalculator(otherFace());
        await("the calculator that was open is kept", () -> picture().sameAs(last));
        org.junit.Assert.assertArrayEquals("still there", foreign, document(url));
    }

    /** As in a new run of the app. */
    private void newRun() throws Exception {
        for (String name : new String[]{"knownName", "knownContent", "cutContent"}) try {
            java.lang.reflect.Field field = StateFile.class.getDeclaredField(name);
            field.setAccessible(true);
            field.set(null, null);
        } catch (NoSuchFieldException e) {
            android.util.Log.i("TestResult", "a version without " + name);
        }
    }

    /** Android ends the app while the window of Save As is open, and another app changes the file in that time. */
    @Test public void aFileChangedDuringSaveAsIsNotWrittenOver() throws Exception {
        for (boolean changed : new boolean[]{false, true}) {
            String url = savedCalculator();
            byte[] first = document(url);
            press('3');
            assertEquals(1, (int) ui(NativeLib::onFileSave));
            press('4');
            Bitmap last = lcd();
            android.content.IntentFilter filter = new android.content.IntentFilter(Intent.ACTION_CREATE_DOCUMENT);
            filter.addCategory(Intent.CATEGORY_OPENABLE);
            filter.addDataType("*/*");
            Instrumentation.ActivityMonitor window = instrumentation.addMonitor(filter, null, true);
            java.lang.reflect.Method start = activity.getClass().getDeclaredMethod("OnFileSaveAs");
            start.setAccessible(true);
            ui(() -> start.invoke(activity));
            instrumentation.removeMonitor(window);
            Activity old = activity;
            Instrumentation.ActivityMonitor monitor = instrumentation.addMonitor(old.getClass().getName(), null, false);
            ui(() -> { newRun(); old.recreate(); return null; });
            activity = monitor.waitForActivityWithTimeout(30000);
            instrumentation.removeMonitor(monitor);
            assertTrue("VOID: the activity was not replaced", activity != null && activity != old);
            awaitCalculator(otherFace());
            if (changed) replace(url, first);
            byte[] there = document(url);
            java.lang.reflect.Method result = activity.getClass().getDeclaredMethod("onActivityResult", int.class, int.class, Intent.class);
            result.setAccessible(true);
            int request = activity.getClass().getField("INTENT_GETSAVEFILENAME").getInt(null);
            ui(() -> result.invoke(activity, request, Activity.RESULT_CANCELED, null));
            assertEquals("VOID: Cancel did not keep the name", url, ui(NativeLib::getCurrentFilename));
            EmuApplication.getSettings().putBoolean("settings_autosave", true);
            leave();
            assertEquals("the file is " + (changed ? "" : "not ") + "as the other app left it", changed, java.util.Arrays.equals(there, document(url)));
            comeBack();
            if (changed) {
                awaitKept("changed during Save As");
                answerKept(android.content.DialogInterface.BUTTON_NEGATIVE);
            } else org.junit.Assert.assertNull("nothing to tell", kept());
            close();
            launch(null);
            awaitCalculator(otherFace());
            await("the calculator is kept", () -> picture().sameAs(last));
            close();
            UnsavedState.discard(instrumentation.getTargetContext());
        }
    }

    /** A file saved by 1.0 has no note: it is taken when the file is opened. */
    @Test public void aFileWithoutANoteOpensAndIsSavedAsAlways() throws Exception {
        String url = savedCalculator();
        close();
        byte[] first = document(url);
        newRun();
        instrumentation.getTargetContext().getSharedPreferences("state-content-" + Family.id(), android.content.Context.MODE_PRIVATE).edit().clear().commit();
        launch(null);
        awaitCalculator(otherFace());
        assertEquals(url, ui(NativeLib::getCurrentFilename));
        press('3');
        EmuApplication.getSettings().putBoolean("settings_autosave", true);
        leave();
        assertFalse("it is saved", java.util.Arrays.equals(first, document(url)));
        assertEquals(url, ui(NativeLib::getCurrentFilename));
        comeBack();
        org.junit.Assert.assertNull("nothing to tell", kept());
    }

    /** After a cut save alone the next one simply writes the whole. */
    @Test public void theNextSaveAfterACutOneIsWhole() throws Exception {
        String url = savedCalculator();
        press('3');
        provider("cut", url, 300);
        assertEquals("VOID: the save was not cut", 0, (int) ui(NativeLib::onFileSave));
        provider("whole", url, 0);
        assertEquals(1, (int) ui(NativeLib::onFileSave));
        assertEquals(url, ui(NativeLib::getCurrentFilename));
        assertFalse("the copy is gone", NativeLib.hasStateFileRecovery(url));
        SystemClock.sleep(1000);
        org.junit.Assert.assertNull("nothing to tell", kept());
    }

    /** What cannot be read may have been changed. */
    @Test public void aFileThatCannotBeReadIsNotWrittenOver() throws Exception {
        String url = savedCalculator();
        byte[] first = document(url);
        press('3');
        Bitmap typed = lcd();
        provider("write-only", url, 0);
        EmuApplication.getSettings().putBoolean("settings_autosave", true);
        leave();
        comeBack();
        provider("whole", url, 0);
        org.junit.Assert.assertArrayEquals("not written to", first, document(url));
        awaitKept("file unreadable");
        answerKept(android.content.DialogInterface.BUTTON_NEGATIVE);
        leave();
        comeBack();
        org.junit.Assert.assertNull("told once", kept());
        close();
        launch(null);
        awaitCalculator(otherFace());
        await("the calculator that was open is kept", () -> picture().sameAs(typed));
    }

    /** Not a check: how long a save takes, for a comparison with other versions. */
    @Test public void howLongASaveTakes() throws Exception {
        String url = savedCalculator();
        long[] times = new long[40];
        for (int i = 0; i < times.length; i++) {
            press(i % 2 == 0 ? '3' : '4');
            times[i] = ui(() -> {
                long start = System.nanoTime();
                assertEquals(1, NativeLib.onFileSave());
                return (System.nanoTime() - start) / 1000;
            });
        }
        java.util.Arrays.sort(times);
        android.util.Log.i("TestResult", Family.id() + " save of " + document(url).length + " bytes: median " + times[20] + " us, 4th longest " + times[36] + " us");
    }

    /** The private file cannot be opened, as with a faceplate in a folder that is out of reach. Another calculator must not take its place. */
    @Test public void aCalculatorThatCannotBeOpenedIsSetAside() throws Exception {
        launch(otherFace());
        awaitCalculator(otherFace());
        if (Family.is48()) press(117);
        press('1', '2', '3');
        Bitmap typed = lcd();
        close();
        ui(() -> { NativeLib.onFileClose(); return null; });
        java.io.File place = UnsavedState.file(instrumentation.getTargetContext()), directory = place.getParentFile();
        byte[] good = java.nio.file.Files.readAllBytes(place.toPath()), bad = good.clone();
        java.util.Arrays.fill(bad, 0, 64, (byte) 0x5a);
        java.nio.file.Files.write(place.toPath(), bad);
        launch(null);
        SystemClock.sleep(3000);
        assertFalse("VOID: the damaged file was opened", ui(NativeLib::isDocumentAvailable));
        Intent fresh = new Intent("org.emuplus.action.NEW_FACE").putExtra("script", otherFace());
        ui(() -> { instrumentation.callActivityOnNewIntent(activity, fresh); return null; });
        awaitCalculator(otherFace());
        java.io.File aside = null;
        for (java.io.File file : directory.listFiles())
            if (java.util.Arrays.equals(bad, java.nio.file.Files.readAllBytes(file.toPath()))) aside = file;
        org.junit.Assert.assertNotNull("the only copy of the first calculator is still there", aside);
        awaitKept("set aside");

        String url = "content://" + LocalFileProvider.AUTHORITY + "/aside-" + System.nanoTime();
        android.content.IntentFilter filter = new android.content.IntentFilter(Intent.ACTION_CREATE_DOCUMENT);
        filter.addCategory(Intent.CATEGORY_OPENABLE);
        filter.addDataType("*/*");
        Instrumentation.ActivityMonitor window = instrumentation.addMonitor(filter,
                new Instrumentation.ActivityResult(Activity.RESULT_OK, new Intent().setData(android.net.Uri.parse(url))), true);
        answerKept(android.content.DialogInterface.BUTTON_POSITIVE);
        instrumentation.removeMonitor(window);
        SystemClock.sleep(1500);
        org.junit.Assert.assertArrayEquals("saved as a file", bad, document(url));
        assertFalse("and no longer in the app", aside.exists());

        // The folder is there again: another one is set aside, and opens
        close();
        ui(() -> { NativeLib.onFileClose(); return null; });
        java.nio.file.Files.write(place.toPath(), bad);
        launch(null);
        SystemClock.sleep(3000);
        ui(() -> { instrumentation.callActivityOnNewIntent(activity, fresh); return null; });
        awaitCalculator(otherFace());
        awaitKept("set aside again");
        for (java.io.File file : directory.listFiles())
            if (java.util.Arrays.equals(bad, java.nio.file.Files.readAllBytes(file.toPath()))) aside = file;
        java.nio.file.Files.write(aside.toPath(), good);
        ui(() -> { NativeLib.onFileClose(); return null; });       // so that nothing asks to save the new one
        answerKept(android.content.DialogInterface.BUTTON_NEUTRAL);
        awaitCalculator(otherFace());
        await("it is back", () -> picture().sameAs(typed));
        assertEquals("without a file", "", ui(NativeLib::getCurrentFilename));
        assertFalse("it has its place again", aside.exists());
        assertTrue(place.isFile());
    }
}
