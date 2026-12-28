// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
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
import org.emulator.forty.eight.R;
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
    // Files of the provider. It belongs to the test app and so do its files: they are reached through it only.
    private static final String FLASH = "flash.49g", STATE = "flash-state.e48", FLASH2 = "flash-2.49g";
    private boolean reset;      // at the last start
    private java.nio.ByteBuffer pixels;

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

    private static Uri uri(String file) {
        return Uri.parse("content://" + LocalFileProvider.AUTHORITY + "/" + file);
    }

    private android.content.ContentResolver resolver() {
        return instrumentation.getTargetContext().getContentResolver();
    }

    private boolean exists(String file) {
        return resolver().call(uri(file), "exists", file, null).getBoolean("exists");
    }

    private byte[] read(String file) throws Exception {
        assertTrue(file + " is there", exists(file));       // to open it would make it
        try (InputStream in = resolver().openInputStream(uri(file))) {
            return all(in);
        }
    }

    private static byte[] all(InputStream in) throws Exception {
        java.io.ByteArrayOutputStream all = new java.io.ByteArrayOutputStream();
        byte[] buffer = new byte[65536];
        for (int n; (n = in.read(buffer)) > 0; ) all.write(buffer, 0, n);
        return all.toByteArray();
    }

    private void write(String file, byte[] bytes) throws Exception {
        try (java.io.OutputStream out = resolver().openOutputStream(uri(file), "rwt")) {
            out.write(bytes);
        }
        assertTrue("VOID: " + file + " was not written", Arrays.equals(bytes, read(file)));
    }

    private void delete(String file) {
        resolver().delete(uri(file), null, null);
        assertFalse("VOID: " + file + " was not removed", exists(file));
    }

    @Before public void start() throws Exception {
        for (String file : new String[]{FLASH, STATE, FLASH2}) {
            provider(file, "whole", 0);
            delete(file);
        }
        UnsavedState.discard(instrumentation.getTargetContext());
        forgetMessage();
    }

    @After public void finish() throws Exception {
        close();
        EmuApplication.getSettings().putString("settings_flash_port2", null);
        EmuApplication.getSettings().putString("lastDocument", "");
        UnsavedState.discard(instrumentation.getTargetContext());
        for (String file : new String[]{FLASH, STATE, FLASH2}) {
            provider(file, "whole", 0);
            delete(file);
        }
        forgetMessage();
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
        if (kml == null) assertEquals("VOID: this start is without the Flash ROM file", uri(FLASH).toString(),
                EmuApplication.getSettings().getString("settings_flash_port2", null));
    }

    // As a finger, through the view: past it nothing would pass a release on that waits for the calculator, and an arrow repeats.
    private long down(int[] at) throws Exception {
        return ui(() -> {
            long now = SystemClock.uptimeMillis();
            assertTrue("a key is there", TypedKeys.view(activity).touchKeys.down(0, at[0], at[1]));
            return now;
        });
    }

    private long up(int[] at) throws Exception {
        return ui(() -> { long now = SystemClock.uptimeMillis(); TypedKeys.view(activity).touchKeys.up(0, at[0], at[1]); return now; });
    }

    private void press(int... numbers) throws Exception {
        for (int number : numbers) {
            int[] at = keys.get(number);
            down(at);
            SystemClock.sleep(150);
            up(at);
            SystemClock.sleep(350);
        }
        SystemClock.sleep(2500);
    }

    /** The pictures the display goes through in 1.2 s when nothing is pressed: one, or two with a blinking cursor. */
    private java.util.List<Long> still() throws Exception {
        for (int i = 0; i < 25; i++) {
            java.util.List<Long> seen = new java.util.ArrayList<>();
            for (int j = 0; j < 12; j++) {
                long now = sum();
                if (!seen.contains(now)) seen.add(now);
                SystemClock.sleep(100);
            }
            if (seen.size() <= 2) return seen;
        }
        shot("VOID-restless");
        throw new AssertionError("VOID: the display does not stand still");
    }

    private long sum() throws Exception {
        return ui(() -> {
            Bitmap now = screen(activity.getWindow().getDecorView()).getBitmap();
            if (pixels == null || pixels.capacity() < now.getByteCount()) pixels = java.nio.ByteBuffer.allocateDirect(now.getByteCount());
            pixels.clear();
            now.copyPixelsToBuffer(pixels);
            pixels.flip();
            java.util.zip.CRC32 sum = new java.util.zip.CRC32();
            sum.update(pixels);
            return sum.getValue();
        });
    }

    /** Keys that must each change the display: a key the busy device lost is a fault of the test and named as one. */
    private java.util.List<Long> type(int... numbers) throws Exception {
        for (int number : numbers) {
            java.util.List<Long> before = still();
            int[] at = keys.get(number);
            long asked = SystemClock.uptimeMillis();
            long[] when = new long[2];
            when[0] = down(at);
            SystemClock.sleep(150);
            when[1] = up(at);
            android.util.Log.i("FlashRomTest", "key " + number + " held " + (when[1] - when[0]) + " ms, down after " + (when[0] - asked) + " ms");
            boolean changed = false;
            for (int i = 0; i < 50 && !changed; i++) {
                SystemClock.sleep(100);
                changed = !before.contains(sum());
            }
            if (changed) continue;
            shot("VOID-key-lost");
            throw new AssertionError("VOID: key " + number + " changed nothing");
        }
        return still();
    }

    /** ENTER is the last key. The line typed before it is in a picture; the display with it is returned. */
    private java.util.List<Long> line(String name, int... numbers) throws Exception {
        java.util.List<Long> typed = type(Arrays.copyOf(numbers, numbers.length - 1));
        shot("typed-" + name);
        type(numbers[numbers.length - 1]);
        shot("entered-" + name);
        return typed;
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

    private File[] own() {
        return instrumentation.getTargetContext().getNoBackupFilesDir().listFiles(File::isFile);
    }

    /** What Android leaves when it ends the app in the background: the files as they are at that moment, and nothing written later. */
    private void killedInTheBackground() throws Exception {
        Map<File, byte[]> then = new HashMap<>();
        for (File file : own()) then.put(file, Files.readAllBytes(file.toPath()));
        Map<String, byte[]> documents = new HashMap<>();
        for (String file : new String[]{FLASH, STATE}) if (exists(file)) documents.put(file, read(file));
        String last = EmuApplication.getSettings().getString("lastDocument", "");
        close();
        field("flashKeptHere").setBoolean(null, false);     // a new process knows only the files
        for (File file : own()) if (!then.containsKey(file)) assertTrue(file.delete());
        for (Map.Entry<File, byte[]> file : then.entrySet()) Files.write(file.getKey().toPath(), file.getValue());
        provider(STATE, "whole", 0);
        for (Map.Entry<String, byte[]> file : documents.entrySet())     // one that is as it was may be read-only
            if (!exists(file.getKey()) || !Arrays.equals(file.getValue(), read(file.getKey()))) write(file.getKey(), file.getValue());
        EmuApplication.getSettings().putString("lastDocument", last);
        launch(null);
    }

    private void provider(String file, String method, long bytes) {
        android.os.Bundle extras = new android.os.Bundle();
        extras.putLong("bytes", bytes);
        resolver().call(uri(file), method, file, extras);
    }

    /** F6 is CLEAR in the menu a new calculator shows. */
    private void clear() throws Exception {
        press(101);
        press(16);
        still();
    }

    /** The result is in the lowest rows that an entered line changes on the empty stack; both must show the same there. */
    private static boolean sameResult(Bitmap empty, Bitmap stored, Bitmap recalled) {
        int width = empty.getWidth();
        int[] a = new int[width], b = new int[width], c = new int[width];
        boolean found = false;
        for (int y = empty.getHeight() - 1; y >= 0; y--) {
            empty.getPixels(a, 0, width, 0, y, width, 1);
            stored.getPixels(b, 0, width, 0, y, width, 1);
            recalled.getPixels(c, 0, width, 0, y, width, 1);
            if (Arrays.equals(a, b)) {
                if (found) return true;
                if (!Arrays.equals(a, c)) return false;     // the menu below it: a message has one of its own
                continue;
            }
            found = true;
            if (!Arrays.equals(b, c)) return false;
        }
        return false;
    }

    /** Stores a number, clears the stack and recalls it; done once more it must give this picture again. */
    private Bitmap storeAndRecall(int[] store, int[] recall) throws Exception {
        clear();
        shot("before-store");
        Bitmap empty = ui(this::picture);
        line("store", store);
        Bitmap stored = ui(this::picture);
        clear();
        java.util.List<Long> typed = line("recall", recall);
        if (!sameResult(empty, stored, ui(this::picture))) {        // once more, and tools/device-tests names it: it may be the calculator
            android.util.Log.w("FlashRomTest", "LOOK AT THIS: the recall was TYPED WRONG, once more; the times of its keys are above (the clock of the phone, not of the calculator)");
            press(101);
            clear();
            typed = line("recall-2nd", recall);
        }
        Bitmap recalled = ui(this::picture);
        assertTrue("VOID: the recall does not show the number that was stored", sameResult(empty, stored, recalled));
        clear();
        java.util.List<Long> again = line("recall-again", recall);
        assertFalse("VOID: the line was not typed as before", java.util.Collections.disjoint(typed, again));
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
        clear();
        line("recall-then", recall);
        assertTrue("the object is in port 2", ui(() -> picture().sameAs(recalled)));
    }

    /** A new calculator with a Flash ROM file of its own, which Android has ended and started again once. */
    private void prepare(String face, boolean withFile) throws Exception {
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
        byte[] firmware;
        try (InputStream in = (InputStream) rom.invoke(activity)) {
            firmware = all(in);
        }
        write(FLASH, firmware);
        Method load = MainActivity.class.getDeclaredMethod("loadFlashROM", Uri.class, Intent.class);
        load.setAccessible(true);
        ui(() -> load.invoke(activity, uri(FLASH), null));
        SystemClock.sleep(4000);
        assertEquals("VOID: the size of the ROM", face.contains("49g") ? 1 << 22 : 1 << 21, firmware.length);     // the one of the 49G has a nibble in each byte
        assertEquals("VOID: the Flash ROM file is not loaded", uri(FLASH).toString(), EmuApplication.getSettings().getString("settings_flash_port2", null));
        assertTrue("VOID: the calculator opened another file than the test wrote", Arrays.equals(firmware, read(FLASH)));
        if (withFile) {
            write(STATE, new byte[0]);
            assertEquals(1, (int) ui(() -> NativeLib.onFileSaveAs(uri(STATE).toString())));
            EmuApplication.getSettings().putString("lastDocument", uri(STATE).toString());
            assertTrue("VOID: the calculator is saved elsewhere", read(STATE).length > 0);
        }
        // One start with the file, as a user has it: from then on the state is one of this ROM with the patch of its script.
        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });
        killedInTheBackground();
    }

    private Bitmap storeAndComeBack(String face, boolean withFile) throws Exception {
        String name = face.substring(4, 7) + (withFile ? "-file" : "-unsaved");
        prepare(face, withFile);
        byte[] before = read(FLASH);
        Bitmap recalled = storeAndRecall(STORE, RECALL);
        shot(name + "-1");

        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });
        byte[] after = read(FLASH);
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

    /** After the first object in port 2 the calculator may start anew once: port 2 and the variables stay, the stack is empty. */
    private void isResetOnceAtMost(String face) throws Exception {
        Bitmap recalled = storeAndComeBack(face, false);
        startsAsItWas(recalled);
    }

    private void startsAsItWas(Bitmap recalled) throws Exception {
        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });
        killedInTheBackground();
        isThere(recalled, RECALL);
        assertFalse("the calculator was reset at a later start too", reset);
    }

    @Test public void hp50gIsResetOnceAtMost() throws Exception { isResetOnceAtMost("real50g-adaptive"); }
    @Test public void hp49gIsResetOnceAtMost() throws Exception { isResetOnceAtMost("real49g-adaptive"); }

    /** The user's file cannot be written at all: the next start opens the private copy of the new state, with its flash memory. */
    @Test public void aRefusedSaveKeepsTheNewPair() throws Exception {
        storeAndComeBack("real50g-adaptive", true);
        assertEquals("both are saved", 1, (int) ui(NativeLib::onFileSave));
        byte[] before = read(FLASH), state = read(STATE);
        Bitmap recalled = storeAndRecall(STORE_B, RECALL_B);
        provider(STATE, "cut", 0);
        assertEquals("the save fails", 0, (int) ui(NativeLib::onFileSave));
        assertFalse("the Flash ROM file belongs to the private copy", Arrays.equals(before, read(FLASH)));
        provider(STATE, "whole", 0);
        assertTrue("the user's file is as it was", Arrays.equals(state, read(STATE)));
        killedInTheBackground();
        shot("refused");
        isThere(recalled, RECALL_B);
        assertFalse("the calculator is the one of the refused save", reset);
    }

    /** The user's file is half written: the next start opens the copy of the new state, so the flash memory is the new one too. */
    @Test public void aSaveCutShortKeepsTheNewPair() throws Exception { cutShort(false); }

    /** The copy of an earlier save cut short is still there when a later one is refused: the later state is opened, with its flash memory. */
    @Test public void aRefusedSaveAfterAnEarlierCopyKeepsTheNewestPair() throws Exception { cutShort(true); }

    private void cutShort(boolean thenRefused) throws Exception {
        storeAndComeBack("real50g-adaptive", true);
        Bitmap recalled = storeAndRecall(STORE_B, RECALL_B);
        int[] recall = RECALL_B;
        byte[] before = read(FLASH);
        provider(STATE, "cut", 1000);
        assertEquals("the save fails", 0, (int) ui(NativeLib::onFileSave));
        assertFalse("the Flash ROM file has the changes", Arrays.equals(before, read(FLASH)));
        if (thenRefused) {
            byte[] withCopy = read(FLASH);
            recall = new int[]{81, 32, 81, 103, 93, 110, 71, 13, 105};
            recalled = storeAndRecall(new int[]{93, 94, 32, 81, 103, 93, 110, 71, 13, 105}, recall);      // 23 into :2:C
            provider(STATE, "cut", 0);
            assertEquals("the later save fails too", 0, (int) ui(NativeLib::onFileSave));
            assertFalse("the Flash ROM file belongs to the later copy", Arrays.equals(withCopy, read(FLASH)));
        }
        killedInTheBackground();
        shot(thenRefused ? "earlier-copy" : "cut-short");
        isThere(recalled, recall);
        assertFalse("the calculator is the one of the last save", reset);
    }

    // ---- saves in the middle of the use
    private void save() throws Exception {
        Method save = MainActivity.class.getDeclaredMethod("saveDocument", Intent.class, Runnable.class);
        save.setAccessible(true);
        ui(() -> save.invoke(activity, null, null));
        SystemClock.sleep(2000);
    }

    private void leaveAndReturn() throws Exception {
        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });
        SystemClock.sleep(500);
        ui(() -> { instrumentation.callActivityOnResume(activity); return null; });
        SystemClock.sleep(2000);
    }

    private void same(String what, Bitmap before) throws Exception {
        boolean same = ui(() -> picture().sameAs(before));
        if (!same) shot("reset-" + what.replace(' ', '-'));
        assertTrue(what + ": the display is as it was", same);
    }

    private Bitmap fortyFive() throws Exception {
        clear();
        line("45", 82, 83, 105);
        return ui(this::picture);
    }

    /** Three times by hand and three times by leaving the app, first with nothing in port 2, then with an object; the app killed after each. */
    private void savesDoNotReset(String face) throws Exception {
        prepare(face, true);
        Bitmap shown = null;
        for (int i = 1; i <= 3; i++) {
            shown = fortyFive();
            save();
            same("port 2 empty, save " + i, shown);
            shown = fortyFive();
            leaveAndReturn();
            same("port 2 empty, leaving " + i, shown);
        }
        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });
        killedInTheBackground();
        same("port 2 empty, second start", shown);
        Bitmap recalled = storeAndRecall(STORE, RECALL);
        for (int i = 1; i <= 3; i++) {
            save();
            same("an object, save " + i, recalled);
            leaveAndReturn();
            same("an object, leaving " + i, recalled);
        }
        assertNull("nothing to complain of", told());
        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });
        killedInTheBackground();
        shot(face.substring(4, 7) + "-saves");
        isThere(recalled, RECALL);
        startsAsItWas(recalled);
    }

    @Test public void hp50gSavesDoNotReset() throws Exception { savesDoNotReset("real50g-adaptive"); }
    @Test public void hp49gSavesDoNotReset() throws Exception { savesDoNotReset("real49g-adaptive"); }

    // ---- a Flash ROM file that cannot be written
    private static java.lang.reflect.Field field(String name) throws Exception {
        java.lang.reflect.Field field = MainActivity.class.getDeclaredField(name);
        field.setAccessible(true);
        return field;
    }

    /** The message about the Flash ROM file that is on the screen, null when there is none. */
    private String told() throws Exception {
        return ui(() -> {
            android.app.Dialog dialog = (android.app.Dialog) field("flashMessage").get(activity);
            if (dialog == null || !dialog.isShowing()) return null;
            return ((android.widget.TextView) dialog.findViewById(android.R.id.message)).getText().toString();
        });
    }

    private void close(String what) throws Exception {
        String text = told();
        assertNotNull(what + ": the user is told", text);
        assertTrue(text, text.contains(FLASH));
        shot("not-written-" + what);
        answer(android.content.DialogInterface.BUTTON_NEGATIVE);         // Cancel, or Discard after a start
    }

    /** As in a program that has just been started. */
    private void newSession() throws Exception {
        field("flashTold").setBoolean(null, false);
    }

    private void forgetMessage() throws Exception {
        instrumentation.getTargetContext().getSharedPreferences("flash_rom", android.content.Context.MODE_PRIVATE).edit().clear().commit();
        new File(instrumentation.getTargetContext().getNoBackupFilesDir(), "flash-not-written.49g").delete();
        newSession();
    }

    private void cannotBeWritten(boolean opensForWriting) throws Exception {
        prepare("real50g-adaptive", true);
        if (opensForWriting) provider(FLASH, "cut", 0);
        else provider(FLASH, "read-only", 0);
        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });
        killedInTheBackground();
        assertNull("nothing was stored yet", told());
        byte[] rom = read(FLASH), before = read(STATE);
        Bitmap recalled = storeAndRecall(STORE, RECALL);
        save();
        assertFalse("the calculator is saved", Arrays.equals(before, read(STATE)));
        close("by-hand");
        for (int i = 0; i < 3; i++) {
            save();
            assertNull("told once", told());
        }
        same("a save without the flash memory", recalled);
        newSession();
        leaveAndReturn();
        close("at-the-return");
        newSession();
        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });
        killedInTheBackground();
        close("at-the-next-start");
        boolean kept = ui(() -> picture().sameAs(recalled));
        android.util.Log.i("FlashRomTest", "after the start without the object: " + (kept ? "the display is as it was left" : "the calculator was RESET"));
        shot("not-written-then");
        assertTrue("the file is as it was", Arrays.equals(rom, read(FLASH)));
        provider(FLASH, "whole", 0);
        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });      // told in this session already
        killedInTheBackground();
        newSession();
        assertNull("the file can be written again: nothing at the start", told());
        storeAndRecall(STORE, RECALL);
        save();
        assertNull("the file can be written again", told());
        assertFalse(Arrays.equals(rom, read(FLASH)));
    }

    @Test public void aReadOnlyFlashFileIsToldOnce() throws Exception { cannotBeWritten(false); }
    @Test public void aFailedFlashWriteIsToldOnce() throws Exception { cannotBeWritten(true); }

    private void answer(int button) throws Exception {
        ui(() -> ((androidx.appcompat.app.AlertDialog) field("flashMessage").get(activity)).getButton(button).performClick());
        SystemClock.sleep(1500);
    }

    /** "Save as File" in the message; the system's window gives this file. */
    private void saveAsFile(String file) throws Exception {
        android.content.IntentFilter filter = new android.content.IntentFilter(Intent.ACTION_CREATE_DOCUMENT);
        filter.addCategory(Intent.CATEGORY_OPENABLE);
        filter.addDataType("*/*");
        write(file, new byte[0]);
        Instrumentation.ActivityMonitor window = instrumentation.addMonitor(filter,
                new Instrumentation.ActivityResult(android.app.Activity.RESULT_OK, new Intent().setData(uri(file))), true);
        try {
            answer(android.content.DialogInterface.BUTTON_POSITIVE);
            assertEquals("the window for the new file", 1, window.getHits());
            SystemClock.sleep(6000);
        } finally {
            instrumentation.removeMonitor(window);
        }
    }

    private void menu(String method) throws Exception {
        Method item = MainActivity.class.getDeclaredMethod(method);
        item.setAccessible(true);
        ui(() -> item.invoke(activity));
        SystemClock.sleep(1500);
    }

    private void tap(int text) throws Exception {
        String label = instrumentation.getTargetContext().getString(text);
        for (int i = 0; i < 100; i++) {
            android.view.accessibility.AccessibilityNodeInfo root = instrumentation.getUiAutomation().getRootInActiveWindow();
            if (root != null) for (android.view.accessibility.AccessibilityNodeInfo node : root.findAccessibilityNodeInfosByText(label))
                if (label.equalsIgnoreCase(String.valueOf(node.getText())) && node.performAction(android.view.accessibility.AccessibilityNodeInfo.ACTION_CLICK)) {
                    SystemClock.sleep(2500);
                    return;
                }
            SystemClock.sleep(100);
        }
        throw new AssertionError("no button " + label);
    }

    private Bitmap storedWithReadOnlyFile() throws Exception {
        prepare("real50g-adaptive", true);
        provider(FLASH, "read-only", 0);
        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });
        killedInTheBackground();
        assertNull("nothing was stored yet", told());
        return storeAndRecall(STORE, RECALL);
    }

    /** File, Close and Yes, then Open and New: the calculator with the only copy of port 2 stays until it is saved or given up. */
    @Test public void keptAtClose() throws Exception {
        Bitmap recalled = storedWithReadOnlyFile();
        menu("OnFileClose");
        tap(R.string.message_yes);
        assertTrue("Close: the calculator with the only copy of port 2 stays open", ui(NativeLib::isDocumentAvailable));
        same("Close", recalled);
        assertNotNull("Close: the user is told", told());
        shot("kept-at-close");
        answer(android.content.DialogInterface.BUTTON_NEGATIVE);
        assertTrue("Cancel", ui(NativeLib::isDocumentAvailable));

        EmuApplication.getSettings().putBoolean("settings_autosave", true);
        android.content.IntentFilter filter = new android.content.IntentFilter(Intent.ACTION_OPEN_DOCUMENT);
        filter.addCategory(Intent.CATEGORY_OPENABLE);
        filter.addDataType("*/*");
        Instrumentation.ActivityMonitor window = instrumentation.addMonitor(filter, null, true);
        menu("OnFileOpen");
        instrumentation.removeMonitor(window);
        assertEquals("Open waits for the answer", 0, window.getHits());
        assertNotNull("Open: the user is told again", told());
        answer(android.content.DialogInterface.BUTTON_NEGATIVE);

        Intent fresh = new Intent("org.emuplus.action.NEW_FACE").putExtra("script", "real48gx-adaptive.kml");
        ui(() -> { instrumentation.callActivityOnNewIntent(activity, fresh); return null; });
        SystemClock.sleep(2000);
        assertEquals("New waits for the answer", 'Q', (int) ui(NativeLib::getCurrentModel));
        assertNotNull("New: the user is told again", told());
        answer(android.content.DialogInterface.BUTTON_NEGATIVE);
        same("after Open and New", recalled);

        menu("resetToDefaultWhenSaved");
        assertNotNull("Reset Flash ROM: the user is told again", told());
        answer(android.content.DialogInterface.BUTTON_NEGATIVE);

        menu("OnFileClose");
        tap(R.string.message_yes);
        saveAsFile(FLASH2);
        assertFalse("saved, then closed", ui(NativeLib::isDocumentAvailable));
        Method open = MainActivity.class.getDeclaredMethod("onFileOpen", String.class, Intent.class, String.class);
        open.setAccessible(true);
        ui(() -> open.invoke(activity, uri(STATE).toString(), null, null));
        SystemClock.sleep(6000);
        assertEquals("the calculator names its new file", uri(FLASH2).toString(), EmuApplication.getSettings().getString("settings_flash_port2", null));
        isThere(recalled, RECALL);
        // it may restart this once, after the first object went into port 2; isThere() notes that
    }

    /** No room for a private copy: the Flash ROM file stays as it is, port 2 stays in memory, and later the file gets it. */
    @Test public void aFlashFileIsNotWrittenWithoutACopy() throws Exception {
        prepare("real50g-adaptive", true);
        byte[] rom = read(FLASH);
        File block = new File(instrumentation.getTargetContext().getNoBackupFilesDir(), "flash-not-written.49g.part"), inside = new File(block, "x");
        assertTrue(block.mkdir() && inside.createNewFile());
        try {
            Bitmap recalled = storeAndRecall(STORE, RECALL);
            save();
            assertTrue("the file is as it was", Arrays.equals(rom, read(FLASH)));
            assertNotNull("the user is told", told());
            answer(android.content.DialogInterface.BUTTON_NEGATIVE);
            same("without a copy", recalled);
        } finally {
            inside.delete();
            block.delete();
        }
        save();
        assertFalse("the file has it", Arrays.equals(rom, read(FLASH)));
    }

    /** Android ends the app before the user could answer: the next start has the copy. */
    @Test public void keptWhenTheAppEnds() throws Exception {
        Bitmap recalled = storedWithReadOnlyFile();
        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });
        // Back in the app, and then there is no room for another copy: the first one is still there
        File copy = new File(instrumentation.getTargetContext().getNoBackupFilesDir(), "flash-not-written.49g"), next = new File(copy.getPath() + ".tmp");
        assertTrue("there is a copy", copy.isFile());
        ui(() -> { instrumentation.callActivityOnResume(activity); return null; });
        SystemClock.sleep(1500);
        if (told() != null) answer(android.content.DialogInterface.BUTTON_NEGATIVE);
        assertTrue("the copy stays while the file does not have it", copy.isFile());
        assertTrue(next.mkdir());
        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });
        assertTrue("the copy stays when the next one fails", copy.isFile());
        next.delete();
        newSession();
        killedInTheBackground();
        String text = told();
        assertNotNull("told at the start", text);
        assertTrue(text, text.contains("copy"));
        shot("kept-at-start");
        saveAsFile(FLASH2);
        isThere(recalled, RECALL);
        assertNull(told());
        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });
        assertFalse("nothing is left behind", new File(instrumentation.getTargetContext().getNoBackupFilesDir(), "flash-not-written.49g").exists());
    }

    /** Android makes the window anew in the same process, for the dark mode or another font size: the copy is all that is left. */
    @Test public void keptWhenTheWindowIsMadeAnew() throws Exception {
        Bitmap recalled = storedWithReadOnlyFile();
        MainActivity old = activity;
        Instrumentation.ActivityMonitor started = instrumentation.addMonitor(MainActivity.class.getName(), null, false);
        ui(() -> { old.recreate(); return null; });
        activity = (MainActivity) instrumentation.waitForMonitorWithTimeout(started, 30000);
        instrumentation.removeMonitor(started);
        assertTrue("VOID: no new window", activity != null && activity != old);
        await("a calculator is open", NativeLib::isDocumentAvailable);
        SystemClock.sleep(6000);
        assertTrue("the copy is there", new File(instrumentation.getTargetContext().getNoBackupFilesDir(), "flash-not-written.49g").isFile());
        String text = told();
        assertNotNull("the user is asked", text);
        assertTrue(text, text.contains("copy"));
        saveAsFile(FLASH2);
        isThere(recalled, RECALL);
    }

    /** As in the list of faceplates: its files are laid out in a folder of their own first. */
    private int changeFace(String face) throws Exception {
        Method list = MainActivity.class.getDeclaredMethod("extractKMLScripts");
        list.setAccessible(true);
        list.invoke(activity);
        for (Object item : (Iterable<?>) field("kmlScripts").get(activity)) {
            java.lang.reflect.Field name = item.getClass().getDeclaredField("filename"), folder = item.getClass().getDeclaredField("folder");
            name.setAccessible(true);
            folder.setAccessible(true);
            if (!face.equals(name.get(item))) continue;
            Method prepare = MainActivity.class.getDeclaredMethod("prepareSkin", item.getClass());
            prepare.setAccessible(true);
            if ((Boolean) prepare.invoke(activity, item)) return NativeLib.onViewScript(face, (String) folder.get(item));
        }
        throw new AssertionError("VOID: no " + face);
    }

    /** Another faceplate, Reset and Load before any save: none of them may let go of the only copy. */
    private void keptBeforeAnySave(String provider) throws Exception {
        prepare("real50g-adaptive", true);
        if (provider.equals("cut-in-the-middle")) provider(FLASH, "proxy", 0);
        else provider(FLASH, provider, 0);
        ui(() -> { instrumentation.callActivityOnPause(activity); return null; });
        killedInTheBackground();
        assertNull("nothing was stored yet", told());
        byte[] rom = read(FLASH);
        Bitmap recalled = storeAndRecall(STORE, RECALL);
        if (provider.equals("cut-in-the-middle")) {
            File copy = new File(instrumentation.getTargetContext().getCacheDir(), "flash-now");
            Method write = NativeLib.class.getDeclaredMethod("writeFlashCopy", String.class);
            ui(() -> write.invoke(null, copy.getPath()));
            byte[] now = Files.readAllBytes(copy.toPath());
            int first = 0;
            while (now[first] == rom[first]) first++;
            assertTrue("VOID: " + first, copy.delete() && first > 0);
            provider(FLASH, "cut", first + 1);
        }

        Method again = null;
        for (Method method : MainActivity.class.getDeclaredMethods()) if (method.getName().equals("loadFlashForFace")) again = method;
        if (again == null) again = MainActivity.class.getDeclaredMethod("updateFromPreferences", String.class, boolean.class);
        again.setAccessible(true);
        Method flash = again;
        ui(() -> flash.getParameterTypes().length == 0 ? flash.invoke(activity) : flash.invoke(activity, "settings_flash_port2", true));
        for (int round = 0; round < 2; round++) {
            for (String face : new String[]{"real50g-adaptive-compact.kml", "real50g-adaptive.kml"}) {
                assertEquals(face + ": " + ui(NativeLib::getKMLLog), 1, (int) ui(() -> changeFace(face)));
                SystemClock.sleep(3000);
            }
            isThere(recalled, RECALL);
            assertFalse("changing the faceplate keeps the stack, even the first time", reset);
        }
        assertEquals("a faceplate that cannot be read: the one before stays", -1,
                (int) ui(() -> NativeLib.onViewScript("not-there.kml", NativeLib.getEmuDirectory())));
        SystemClock.sleep(3000);
        isThere(recalled, RECALL);

        // Restore Backup asks first
        ui(() -> { NativeLib.onBackupSave(); return null; });
        menu("OnBackupRestore");
        tap(R.string.nav_restore_backup);
        assertNotNull("Restore Backup: the user is told", told());
        answer(android.content.DialogInterface.BUTTON_NEGATIVE);
        same("Restore Backup, Cancel", recalled);

        // Every way into the core that lets go of the flash memory is shut, whoever calls it
        String folder = ui(NativeLib::getEmuDirectory);
        assertEquals("Close", 0, (int) ui(NativeLib::onFileClose));
        assertEquals("New", 0, (int) ui(() -> NativeLib.onFileNew("real48gx-adaptive.kml", folder)));
        assertTrue("Open", ui(() -> NativeLib.onFileOpen(uri(STATE).toString(), folder)) <= 0);
        assertFalse("Load", ui(() -> NativeLib.onLoadFlashROM(uri(FLASH).toString())));
        assertFalse("Reset", ui(() -> NativeLib.onLoadFlashROM("")));
        // and Restore keeps it also when it is carried out
        ui(() -> { NativeLib.onBackupRestore(); return null; });
        SystemClock.sleep(3000);
        clear();
        line("recall-after-restore", RECALL);
        assertTrue("the object is in port 2 after Restore Backup", ui(() -> picture().sameAs(recalled)));

        menu("resetToDefaultWhenSaved");
        assertNotNull("Reset: the user is told", told());
        answer(android.content.DialogInterface.BUTTON_NEGATIVE);
        Method guard = MainActivity.class.getDeclaredMethod("whenFlashSaved", Runnable.class);
        guard.setAccessible(true);
        boolean[] loaded = {false};
        ui(() -> guard.invoke(activity, (Runnable) () -> loaded[0] = true));
        assertFalse("Load waits for the answer", loaded[0]);
        assertNotNull("Load: the user is told", told());
        answer(android.content.DialogInterface.BUTTON_NEGATIVE);
        clear();
        line("recall-at-last", RECALL);
        assertTrue("the object is still in port 2", ui(() -> picture().sameAs(recalled)));
        assertEquals("with the same file", uri(FLASH).toString(), EmuApplication.getSettings().getString("settings_flash_port2", null));

        if (!provider.equals("read-only")) {            // it can be written again: the next try takes everything
            provider(FLASH, "whole", 0);
            if (provider.equals("cut-in-the-middle")) {
                ui(() -> guard.invoke(activity, (Runnable) () -> loaded[0] = true));
                assertTrue("nothing to ask any more", loaded[0]);
                assertNull(told());
            }
        }
    }

    /** A sync app changed the document while this calculator was open. Leave both versions available. */
    @Test public void changedFlashFileIsLeftAlone() throws Exception {
        prepare("real50g-adaptive", true);
        byte[] synced = read(FLASH);
        Bitmap recalled = storeAndRecall(STORE, RECALL);
        synced[100] ^= 1;
        write(FLASH, synced);
        save();
        assertTrue("another app’s ROM is unchanged", Arrays.equals(synced, read(FLASH)));
        assertTrue("the object is still in memory", ui(() -> NativeLib.isFlashOnlyInMemory(false)));
        assertNotNull("the user can save a separate copy", told());
        saveAsFile(FLASH2);
        assertTrue("the other file stays intact", Arrays.equals(synced, read(FLASH)));
        isThere(recalled, RECALL);
    }

    @Test public void keptWithAReadOnlyFile() throws Exception { keptBeforeAnySave("read-only"); }
    @Test public void keptWhenNothingCanBeWritten() throws Exception { keptBeforeAnySave("cut"); }
    @Test public void keptWhenAWriteIsCutShort() throws Exception { keptBeforeAnySave("cut-in-the-middle"); }
}
