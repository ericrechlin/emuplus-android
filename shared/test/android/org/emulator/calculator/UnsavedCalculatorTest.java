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
}
