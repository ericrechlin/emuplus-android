// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.net.Uri;
import android.os.SystemClock;
import android.view.View;
import android.view.ViewGroup;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.emulator.forty.eight.MainActivity;
import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.BufferedReader;
import java.io.File;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.lang.reflect.Method;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.util.Arrays;
import java.util.HashMap;
import java.util.Map;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/**
 * An HP 50g and an HP 49G with a Flash ROM file of the user: what is stored in port 2 is in that file as soon as the
 * calculator is kept or saved, so that an app that Android ends then starts again with it.
 */
@RunWith(AndroidJUnit4.class)
public class FlashRomTest {
    /** 123 STO :2:A, and RCL :2:A, in algebraic mode, as a new calculator has it. */
    private static final int[] STORE = {92, 93, 94, 32, 81, 103, 93, 110, 71, 11, 105},
            RECALL = {81, 32, 81, 103, 93, 110, 71, 11, 105},
            STORE_B = {92, 94, 32, 81, 103, 93, 110, 71, 12, 105},      // 13 into :2:B
            RECALL_B = {81, 32, 81, 103, 93, 110, 71, 12, 105};
    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();
    private final Map<Integer, int[]> keys = new HashMap<>();
    private MainActivity activity;
    private File flash, state;
    private boolean reset;      // at the last start

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    private void await(String what, Callable<Boolean> condition) throws Exception {
        long deadline = SystemClock.uptimeMillis() + 30000;
        while (!ui(condition)) {
            assertTrue(what, SystemClock.uptimeMillis() < deadline);
            SystemClock.sleep(100);
        }
    }

    private static Uri uri(File file) {
        return Uri.parse("content://" + LocalFileProvider.AUTHORITY + "/" + file.getName());
    }

    @Before public void start() {
        flash = LocalFileProvider.file(instrumentation.getTargetContext(), "flash.49g");
        state = LocalFileProvider.file(instrumentation.getTargetContext(), "flash-state.e48");
        flash.delete();
        state.delete();
        UnsavedState.discard(instrumentation.getTargetContext());
    }

    @After public void finish() throws Exception {
        close();
        EmuApplication.getSettings().putString("settings_flash_port2", null);
        EmuApplication.getSettings().putString("lastDocument", "");
        UnsavedState.discard(instrumentation.getTargetContext());
        flash.delete();
        state.delete();
    }

    private void close() throws Exception {
        if (activity == null) return;
        MainActivity closing = activity;
        activity = null;
        ui(() -> { closing.finish(); return null; });
        await("the app is closed", closing::isDestroyed);
        ui(NativeLib::onFileClose);
    }

    private void launch(String kml) throws Exception {
        Intent intent = new Intent().setClassName(instrumentation.getTargetContext().getPackageName(), MainActivity.class.getName())
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        if (kml != null) intent.setAction("org.emuplus.action.NEW_FACE").putExtra("script", kml);
        activity = (MainActivity) instrumentation.startActivitySync(intent);
        await("a calculator is open", NativeLib::isDocumentAvailable);
        SystemClock.sleep(6000);
    }

    private void press(int... numbers) throws Exception {
        for (int number : numbers) {
            int[] at = keys.get(number);
            assertTrue("key " + number, ui(() -> NativeLib.buttonDown(at[0], at[1])));
            SystemClock.sleep(150);
            ui(() -> { NativeLib.buttonUp(at[0], at[1]); return null; });
            SystemClock.sleep(350);
        }
        SystemClock.sleep(2500);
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

    private Bitmap picture() {
        return screen(activity.getWindow().getDecorView()).getBitmap().copy(Bitmap.Config.ARGB_8888, false);
    }

    private void shot(String name) throws Exception {
        TestDisplay.save(activity, "flash-" + name, instrumentation.getUiAutomation().takeScreenshot());
    }

    private Map<File, byte[]> files() throws Exception {
        Map<File, byte[]> files = new HashMap<>();
        for (File folder : new File[]{flash.getParentFile(), instrumentation.getTargetContext().getNoBackupFilesDir()})
            for (File file : folder.listFiles()) if (file.isFile()) files.put(file, Files.readAllBytes(file.toPath()));
        return files;
    }

    /** What Android leaves when it ends the app in the background: the files as they are at that moment, and nothing written later. */
    private void killedInTheBackground() throws Exception {
        Map<File, byte[]> then = files();
        String last = EmuApplication.getSettings().getString("lastDocument", "");
        close();
        for (File file : files().keySet()) if (!then.containsKey(file)) file.delete();
        for (Map.Entry<File, byte[]> file : then.entrySet()) Files.write(file.getKey().toPath(), file.getValue());
        EmuApplication.getSettings().putString("lastDocument", last);
        provider("whole", 0);
        launch(null);
    }

    private void provider(String method, long bytes) {
        android.os.Bundle extras = new android.os.Bundle();
        extras.putLong("bytes", bytes);
        instrumentation.getTargetContext().getContentResolver().call(uri(state), method, state.getName(), extras);
    }

    /** Stores a number and recalls it so often that one more changes nothing: this picture. */
    private Bitmap storeAndRecall(int[] store, int[] recall) throws Exception {
        press(101);
        press(store);
        for (int i = 0; i < 6; i++) press(recall);
        Bitmap recalled = ui(this::picture);
        press(recall);
        assertTrue("one more recall shows the same", ui(() -> picture().sameAs(recalled)));
        return recalled;
    }

    /** The object is in port 2. A calculator that was reset has an empty stack; that is noted, and a question of its own. */
    private void isThere(Bitmap recalled, int[] recall) throws Exception {
        reset = true;
        for (int i = 0; i < 100 && reset; i++) {
            reset = !ui(() -> picture().sameAs(recalled));
            SystemClock.sleep(100);
        }
        android.util.Log.i("FlashRomTest", reset ? "the calculator was RESET at the start" : "the display is as it was left");
        press(101);
        for (int i = 0; i < 7; i++) press(recall);
        shot("recalled-" + SystemClock.uptimeMillis());
        assertTrue("the object is in port 2", ui(() -> picture().sameAs(recalled)));
    }

    private Bitmap storeAndComeBack(String face, boolean withFile) throws Exception {
        String name = face.substring(4, 7) + (withFile ? "-file" : "-unsaved");
        try (BufferedReader in = new BufferedReader(new InputStreamReader(
                instrumentation.getTargetContext().getAssets().open("calculators/" + face + ".face")))) {
            for (String text; (text = in.readLine()) != null; ) {
                String[] part = text.split(" +");
                if (part[0].equals("key")) keys.put(Integer.parseInt(part[1]), new int[]{
                        (int) (Float.parseFloat(part[2]) + Float.parseFloat(part[4]) / 2), (int) (Float.parseFloat(part[3]) + Float.parseFloat(part[5]) / 2)});
            }
        }
        launch(face + ".kml");
        press(16);                      // "Try To Recover Memory?": NO
        SystemClock.sleep(3000);
        press(16, 101);
        Method rom = MainActivity.class.getDeclaredMethod("openCurrentRom");
        rom.setAccessible(true);
        try (InputStream in = (InputStream) rom.invoke(activity)) {
            Files.copy(in, flash.toPath(), StandardCopyOption.REPLACE_EXISTING);
        }
        Method load = MainActivity.class.getDeclaredMethod("loadFlashROM", Uri.class, Intent.class);
        load.setAccessible(true);
        ui(() -> load.invoke(activity, uri(flash), null));
        SystemClock.sleep(4000);
        if (withFile) {
            assertTrue(state.createNewFile());
            assertEquals(1, (int) ui(() -> NativeLib.onFileSaveAs(uri(state).toString())));
            EmuApplication.getSettings().putString("lastDocument", uri(state).toString());
        }
        // One start with the file, as a user has it: from then on the state is one of this ROM with the patch of its script.
        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });
        killedInTheBackground();
        byte[] before = Files.readAllBytes(flash.toPath());
        Bitmap recalled = storeAndRecall(STORE, RECALL);
        shot(name + "-1");

        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });
        byte[] after = Files.readAllBytes(flash.toPath());
        assertEquals(before.length, after.length);
        assertFalse("what is in port 2 is in the Flash ROM file", Arrays.equals(before, after));
        killedInTheBackground();
        shot(name + "-2");
        isThere(recalled, RECALL);
        return recalled;
    }

    @Test public void hp50gNeverSaved() throws Exception { storeAndComeBack("real50g-adaptive", false); }
    @Test public void hp50gWithAFile() throws Exception { storeAndComeBack("real50g-adaptive", true); }
    @Test public void hp49gNeverSaved() throws Exception { storeAndComeBack("real49g-adaptive", false); }

    /** The first object in port 2: the stack is still there too. */
    @Test public void hp50gIsNotReset() throws Exception {
        storeAndComeBack("real50g-adaptive", false);
        assertFalse("the calculator was reset", reset);
    }

    @Test public void hp49gIsNotReset() throws Exception {
        storeAndComeBack("real49g-adaptive", false);
        assertFalse("the calculator was reset", reset);
    }

    /** The user's file cannot be written at all: the state in it stays the old one, and so does the flash memory. */
    @Test public void aRefusedSaveKeepsTheOldPair() throws Exception {
        Bitmap old = storeAndComeBack("real50g-adaptive", true);
        assertEquals("both are saved", 1, (int) ui(NativeLib::onFileSave));
        byte[] before = Files.readAllBytes(flash.toPath());
        storeAndRecall(STORE_B, RECALL_B);
        provider("cut", 0);
        assertEquals("the save fails", 0, (int) ui(NativeLib::onFileSave));
        assertTrue("the Flash ROM file is as it was", Arrays.equals(before, Files.readAllBytes(flash.toPath())));
        killedInTheBackground();
        shot("refused");
        isThere(old, RECALL);
    }

    /** The user's file is half written: the next start opens the copy of the new state, so the flash memory is the new one too. */
    @Test public void aSaveCutShortKeepsTheNewPair() throws Exception { cutShort(false); }

    /** The copy of an earlier save cut short is still there when a later one is refused: that copy is opened, with its flash memory. */
    @Test public void aRefusedSaveKeepsThePairOfAnEarlierCopy() throws Exception { cutShort(true); }

    private void cutShort(boolean thenRefused) throws Exception {
        storeAndComeBack("real50g-adaptive", true);
        Bitmap recalled = storeAndRecall(STORE_B, RECALL_B);
        byte[] before = Files.readAllBytes(flash.toPath());
        provider("cut", 1000);
        assertEquals("the save fails", 0, (int) ui(NativeLib::onFileSave));
        assertFalse("the Flash ROM file has the changes", Arrays.equals(before, Files.readAllBytes(flash.toPath())));
        if (thenRefused) {
            byte[] withCopy = Files.readAllBytes(flash.toPath());
            storeAndRecall(new int[]{93, 94, 32, 81, 103, 93, 110, 71, 13, 105},      // 23 into :2:C
                    new int[]{81, 32, 81, 103, 93, 110, 71, 13, 105});
            provider("cut", 0);
            assertEquals("the later save fails too", 0, (int) ui(NativeLib::onFileSave));
            assertTrue("the Flash ROM file still fits the copy", Arrays.equals(withCopy, Files.readAllBytes(flash.toPath())));
        }
        killedInTheBackground();
        shot(thenRefused ? "earlier-copy" : "cut-short");
        isThere(recalled, RECALL_B);
    }
}
