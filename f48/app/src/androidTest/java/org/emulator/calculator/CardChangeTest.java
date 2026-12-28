// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.calculator;

import android.app.Instrumentation;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Intent;
import android.os.SystemClock;
import android.view.accessibility.AccessibilityNodeInfo;
import androidx.fragment.app.DialogFragment;
import androidx.fragment.app.Fragment;
import androidx.preference.PreferenceFragmentCompat;
import androidx.preference.TwoStatePreference;
import androidx.test.platform.app.InstrumentationRegistry;
import org.emulator.forty.eight.MainActivity;
import org.junit.After;
import org.junit.Test;
import java.io.File;
import java.nio.file.Files;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;
import static org.junit.Assert.*;

public class CardChangeTest {
    private final Instrumentation runner = InstrumentationRegistry.getInstrumentation();
    private MainActivity activity;
    private Settings settings;

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        runner.runOnMainSync(task);
        return task.get();
    }

    private void start() throws Exception {
        UnsavedState.discard(runner.getTargetContext());
        Intent launch = new Intent("org.emuplus.action.NEW_FACE").putExtra("script", "real48gx-adaptive.kml")
                .setClass(runner.getTargetContext(), MainActivity.class)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        activity = (MainActivity) runner.startActivitySync(launch);
        settings = EmuApplication.getSettings();
        for (int i = 0; i < 300 && !ui(NativeLib::isDocumentAvailable); i++) SystemClock.sleep(100);
        assertEquals('G', (int) ui(NativeLib::getCurrentModel));
        SystemClock.sleep(5000);
        rests();            // on a busy phone a new calculator takes longer until it asks whether to recover the memory
        TypedKeys.press(activity, 150, 1500, 117);
        rests();
    }

    @After public void close() throws Exception {
        if (activity != null) ui(() -> { activity.finish(); return null; });
    }

    private void shot(String name) throws Exception {
        TestDisplay.save(activity, name, runner.getUiAutomation().takeScreenshot());
    }

    private AccessibilityNodeInfo button(String text) {
        long end = SystemClock.uptimeMillis() + 8000;
        do {
            AccessibilityNodeInfo root = runner.getUiAutomation().getRootInActiveWindow();
            if (root != null)
                for (AccessibilityNodeInfo n : root.findAccessibilityNodeInfosByText(text))
                    if (n.isVisibleToUser() && text.equalsIgnoreCase(String.valueOf(n.getText()))) return n;
            SystemClock.sleep(150);
        } while (SystemClock.uptimeMillis() < end);
        return null;
    }

    private String top() throws Exception {
        return ui(() -> {
            ClipboardManager clip = activity.getSystemService(ClipboardManager.class);
            clip.setPrimaryClip(ClipData.newPlainText("", "empty"));
            NativeLib.onStackCopy();
            return clip.getPrimaryClip().getItemAt(0).getText().toString().trim();
        });
    }

    private void stack() throws Exception {
        rests();            // a card that was just put in or changed starts the calculator again
        TypedKeys.press(activity, 160, 750, '1', 13, '2', 13, '3', 13);
        rests();
        assertEquals("3", top());
        shot("three");
    }

    private void checkStack() throws Exception {
        for (String value : new String[]{"3", "2", "1"}) {
            rests();
            assertEquals(value, top());
            touch(904, 1548);
            rests();
            shot("drop-" + value);
        }
    }

    private static int keys, keysAgain;     // of all tests of the class

    private android.graphics.Bitmap face() throws Exception {
        return ui(() -> TypedKeys.view(activity).getBitmap().copy(android.graphics.Bitmap.Config.ARGB_8888, false));
    }

    private void touch(int x, int y) throws Exception {
        android.graphics.Bitmap face = face();
        TypedKeys.touch(activity, x * face.getWidth() / 1045, y * face.getHeight() / 2326, 160, 1200);
        // On a busy phone about one key in a hundred is not seen by the calculator, as in 1.0. Each key here changes the display.
        boolean again = ui(NativeLib::isResting) && face.sameAs(face());
        keys++;
        if (again) {
            keysAgain++;
            android.util.Log.w("TestResult", "the key at " + x + "," + y + " was not seen");
            TypedKeys.touch(activity, x * face.getWidth() / 1045, y * face.getHeight() / 2326, 160, 1200);
        }
        android.util.Log.i("TestResult", "KEYS pressed again: " + keysAgain + " of " + keys);    // tools/device-tests shows the last one
    }

    private String asset(String name) throws Exception {
        try (java.io.InputStream in = activity.getAssets().open("calculators/" + name);
             java.util.Scanner s = new java.util.Scanner(in, "ISO-8859-1")) {
            return s.useDelimiter("\\A").next();
        }
    }

    @Test public void cancellingNewOnAFaceKeepsPortOne() throws Exception {
        start();
        // Give the first softkey on a private copy of this face the KML command FILE_NEW.
        String body = asset("real48gx-adaptive-body.kmi").replaceFirst("OutIn 1 16", "OnDown\nMenuItem 1\nEnd");
        assertTrue(body.contains("MenuItem 1"));
        String script = asset("real48gx-adaptive.kml").replace("Include \"real48gx-adaptive-body.kmi\"", body);
        // Keep the script beside the extracted includes, face and firmware.
        String folder = ui(NativeLib::getEmuDirectory);
        File kml = new File(folder, "face-new.kml");
        Files.write(kml.toPath(), script.getBytes("ISO-8859-1"));
        int changed = ui(() -> NativeLib.onViewScript(kml.getName(), folder));
        assertTrue(ui(NativeLib::getKMLLog), changed > 0);
        ui(() -> {
            settings.putBoolean("settings_port1en", true);
            settings.putBoolean("settings_port1wr", false);
            NativeLib.setConfiguration("settings_port1", 1, 1, 0, null);
            return null;
        });
        SystemClock.sleep(4000);
        assertTrue(ui(NativeLib::getPort1Plugged));
        assertFalse(ui(NativeLib::getPort1Writable));
        stack();
        touch(144, 937);
        shot("new");
        assertNotNull("save question from the faceplate", button("Yes"));
        runner.getUiAutomation().performGlobalAction(android.accessibilityservice.AccessibilityService.GLOBAL_ACTION_BACK);
        SystemClock.sleep(2500);
        shot("cancel-new");
        assertFalse("New must not write-enable the current card", ui(NativeLib::getPort1Writable));
        assertTrue(ui(NativeLib::getPort1Plugged));
        assertFalse(settings.getBoolean("settings_port1wr", true));
        checkStack();
    }

    private DialogFragment edit() throws Exception {
        java.lang.reflect.Method open = MainActivity.class.getDeclaredMethod("OnSettings");
        open.setAccessible(true);
        ui(() -> open.invoke(activity));
        for (int i = 0; i < 100; i++) {
            DialogFragment d = ui(() -> (DialogFragment) activity.getSupportFragmentManager()
                    .findFragmentByTag("SettingsFragment"));
            if (d != null && ui(() -> list(d) != null)) return d;
            SystemClock.sleep(100);
        }
        throw new AssertionError("Settings did not open");
    }

    private PreferenceFragmentCompat list(DialogFragment d) {
        for (Fragment f : d.getChildFragmentManager().getFragments())
            if (f instanceof PreferenceFragmentCompat && f.isAdded() && f.getView() != null)
                return (PreferenceFragmentCompat) f;
        return null;
    }

    private void switches(DialogFragment d, String... keys) throws Exception {
        ui(() -> {
            for (String key : keys) {
                TwoStatePreference p = list(d).findPreference("settings_" + key);
                p.setChecked(!p.isChecked());
            }
            return null;
        });
    }

    private void done(DialogFragment d) throws Exception {
        ui(() -> { d.requireDialog().onBackPressed(); return null; });
        SystemClock.sleep(500);
    }

    private void answer(String label) throws Exception {
        AccessibilityNodeInfo change = button("Change Card");
        shot("question-" + label);
        assertNotNull("Ask before changing the card", change);
        AccessibilityNodeInfo cancel = button("Cancel");
        assertNotNull(cancel);
        assertTrue("Cancel has focus", cancel.isFocused());
        assertTrue((label.equals("Cancel") ? cancel : change).performAction(AccessibilityNodeInfo.ACTION_CLICK));
        SystemClock.sleep(600);
    }

    private void card(int first) throws Exception {
        settings.putString("settings_port2load", image(first, 128));
    }

    private String image(int first, int kb) throws Exception {
        String url = "content://" + LocalFileProvider.AUTHORITY + "/card-" + System.nanoTime();
        byte[] bytes = new byte[kb * 2048];
        bytes[0] = (byte) first;
        try (java.io.OutputStream out = activity.getContentResolver().openOutputStream(android.net.Uri.parse(url))) {
            out.write(bytes);
        }
        return url;
    }

    private void home(boolean inserted) throws Exception {
        File saved = UnsavedState.file(activity);
        long before = android.system.Os.stat(saved.getPath()).st_ino;
        assertTrue(runner.getUiAutomation().performGlobalAction(android.accessibilityservice.AccessibilityService.GLOBAL_ACTION_HOME));
        for (int i = 0; i < 100 && before == android.system.Os.stat(saved.getPath()).st_ino; i++) SystemClock.sleep(100);
        assertNotEquals(before, android.system.Os.stat(saved.getPath()).st_ino);
        byte[] bytes = Files.readAllBytes(saved.toPath());
        int n = bytes.length, count = 256 * (bytes[n-6] & 255) + (bytes[n-5] & 255);
        org.json.JSONObject tail = new org.json.JSONObject(new String(bytes, n-6-count, count, "UTF-8"));
        assertEquals("Home wrote only the mounted Port 2", inserted, tail.optBoolean("settings_port2en"));
        assertEquals(inserted, ui(NativeLib::getPort2Plugged));
        ui(() -> {
            activity.startActivity(new Intent(activity, MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_REORDER_TO_FRONT));
            return null;
        });
        SystemClock.sleep(2000);
    }

    @Test public void cancelKeepsBothPortsAndTheStack() throws Exception {
        start();
        stack();
        card(0);
        DialogFragment d = edit();
        switches(d, "port1wr", "port2en", "port2wr");
        home(false);
        done(d);
        assertNotNull("Ask before changing the card", button("Change Card"));
        try {
            assertTrue(runner.getUiAutomation().setRotation(android.app.UiAutomation.ROTATION_FREEZE_90));
            SystemClock.sleep(1800);
            shot("turned");
            assertTrue(ui(NativeLib::getPort1Writable));
            assertFalse(ui(NativeLib::getPort2Plugged));
            assertFalse(settings.getBoolean("settings_port2en", false));
        } finally {
            runner.getUiAutomation().setRotation(android.app.UiAutomation.ROTATION_UNFREEZE);
            SystemClock.sleep(1600);
        }
        answer("Cancel");
        assertTrue(ui(NativeLib::getPort1Writable));
        assertFalse(ui(NativeLib::getPort2Plugged));
        assertTrue(settings.getBoolean("settings_port1wr", false));
        assertFalse(settings.getBoolean("settings_port2en", false));
        checkStack();
    }

    @Test public void changeThenResetToCommon() throws Exception {
        start();
        stack();
        card(9); // Different CRC even with both sides read-only.
        DialogFragment d = edit();
        switches(d, "port2en");
        done(d);
        answer("Change Card");
        for (int i = 0; i < 60 && !ui(NativeLib::getPort2Plugged); i++) SystemClock.sleep(100);
        assertTrue(ui(NativeLib::getPort2Plugged));
        SystemClock.sleep(3500);
        shot("changed");
        assertEquals("empty", top());
        String file = settings.getString("settings_port2load", "");
        DialogFragment again = edit();
        ui(() -> {
            androidx.appcompat.widget.Toolbar bar = again.requireView().findViewById(
                    activity.getResources().getIdentifier("my_toolbar", "id", activity.getPackageName()));
            assertTrue(bar.getMenu().performIdentifierAction(activity.getResources().getIdentifier(
                    "menu_settings_reset_to_common", "id", activity.getPackageName()), 0));
            return null;
        });
        SystemClock.sleep(800);
        home(true);
        done(again);
        answer("Cancel");
        assertTrue(ui(NativeLib::getPort2Plugged));
        assertEquals(file, settings.getString("settings_port2load", ""));
    }

    @Test public void blankReadOnlyCardStillNeedsPermission() throws Exception {
        start();
        stack();
        card(0);
        DialogFragment d = edit();
        switches(d, "port2en");
        done(d);
        answer("Cancel");
        assertFalse(ui(NativeLib::getPort2Plugged));
        checkStack();
        stack();
        d = edit();
        switches(d, "port2en");
        done(d);
        answer("Change Card");
        SystemClock.sleep(4000);
        assertTrue(ui(NativeLib::getPort2Plugged));
        assertFalse(ui(NativeLib::getPort2Writable));
        shot("blank-mounted");
        assertEquals("empty", top());
    }

    @Test public void identicalFileAndUnreadableFile() throws Exception {
        start();
        card(0);
        DialogFragment d = edit();
        switches(d, "port2en");
        done(d);
        answer("Change Card");
        SystemClock.sleep(3500);
        assertTrue(ui(NativeLib::getPort2Plugged));
        stack();
        String first = settings.getString("settings_port2load", "");
        String second = image(0, 128), larger = image(0, 256);
        assertNotEquals(first, second);
        for (String url : new String[]{second, second + "-missing", larger}) {
            DialogFragment dialog = edit();
            ui(() -> {
                java.lang.reflect.Field f = dialog.getClass().getDeclaredField("cards");
                f.setAccessible(true);
                Object cards = f.get(dialog);
                java.lang.reflect.Method choose = cards.getClass().getDeclaredMethod("choose", String.class);
                choose.setAccessible(true);
                return choose.invoke(cards, url);
            });
            done(dialog);
            if (url.equals(larger)) {
                // The size is the only difference. Both fingerprints are zero.
                answer("Change Card");
                SystemClock.sleep(4000);
                shot("larger");
                assertEquals(larger, settings.getString("settings_port2load", ""));
                assertEquals("empty", top());
                break;
            }
            SystemClock.sleep(2400);
            shot(url.equals(second) ? "same" : "missing");
            assertTrue(ui(NativeLib::getPort2Plugged));
            assertEquals(second, settings.getString("settings_port2load", ""));
            assertEquals("3", top());
            if (!url.equals(second)) {
                checkStack();
                stack();
            }
        }
    }

    private void confirmed(int first, int second, String file) throws Exception {
        long start = SystemClock.uptimeMillis();
        int result = -2;
        // After 5 seconds the app says that the calculator is busy, as with the restart after the first card
        // on a slow phone. The user chooses the card again.
        for (int again = 0; again < 8 && result == -2; again++) {
            long asked = SystemClock.uptimeMillis();
            result = ui(() -> NativeLib.changeCards(first, second, file, true, true));
            while (result == -2 && SystemClock.uptimeMillis() - asked < 5000) {
                SystemClock.sleep(50);
                result = ui(() -> NativeLib.changeCards(first, second, file, true, false));
            }
            if (result == -2) android.util.Log.w("TestResult", "Ports " + first + "/" + second + ": the calculator is busy");
        }
        android.util.Log.i("TestResult", "Ports " + first + "/" + second + " result " + result
                + " after " + (SystemClock.uptimeMillis()-start) + " ms");
        if (result != 0) shot("card-failed");
        assertEquals(0, result);
    }

    private void execute(String commands) throws Exception {
        ui(() -> {
            StackPaste.paste(activity, commands);
            return null;
        });
        for (int i = 0; i < 600 && ui(StackPaste::isWaiting); i++) SystemClock.sleep(20);
        SystemClock.sleep(1000);
        rests();
        touch(296, 1096); // PRG
        rests();
        touch(449, 937);  // TYPE
        rests();
        touch(144, 937);  // STR->
        SystemClock.sleep(1100);
    }

    /** A slow phone: a key that comes while the calculator still works on the one before can be missed. */
    private void rests() throws Exception {
        long begin = SystemClock.uptimeMillis(), end = begin + 20000, since = 0;
        while (since == 0 || SystemClock.uptimeMillis() - since < 400) {
            assertTrue("the calculator rests", SystemClock.uptimeMillis() < end);
            if (!ui(NativeLib::isResting)) since = 0;
            else if (since == 0) since = SystemClock.uptimeMillis();
            SystemClock.sleep(20);
        }
        long waited = SystemClock.uptimeMillis() - begin;
        if (waited > 1500) android.util.Log.i("TestResult", "the calculator was busy for " + waited + " ms");
    }

    /** The program drops what was pasted while it waited: that is no reason for the message that nothing was pasted. */
    @Test public void pasteWhileAProgramWaits() throws Exception {
        start();
        execute("9 8 6 WAIT DROP2 5");
        int refused = ui(StackPaste::refused);
        long begin = SystemClock.uptimeMillis();
        ui(() -> { StackPaste.paste(activity, "3"); return null; });
        while (ui(StackPaste::isWaiting) && SystemClock.uptimeMillis() - begin < 12000) SystemClock.sleep(20);
        long took = SystemClock.uptimeMillis() - begin;
        SystemClock.sleep(8000);
        shot("paste-in-program");
        String level = ui(() -> {
            NativeLib.onStackCopy();
            return activity.clipboardPasteText().trim();
        });
        android.util.Log.i("TestResult", "pasted after " + took + " ms, then on level 1: " + level);
        assertEquals("no message", refused, (int) ui(StackPaste::refused));
        assertTrue("the program ended, or the paste came after it: " + level, level.equals("5") || level.equals("3"));
    }

    /** A program that works for six seconds, whatever the speed of the phone: the paste comes after it. */
    @Test public void pasteWhileAProgramWorks() throws Exception {
        start();
        execute("TICKS 49152 + WHILE DUP TICKS > REPEAT END DROP 5");
        assertFalse("the program works", ui(NativeLib::isResting));
        int refused = ui(StackPaste::refused);
        long begin = SystemClock.uptimeMillis();
        ui(() -> { StackPaste.paste(activity, "3"); return null; });
        while (ui(StackPaste::isWaiting) && SystemClock.uptimeMillis() - begin < 12000) SystemClock.sleep(20);
        android.util.Log.i("TestResult", "pasted after " + (SystemClock.uptimeMillis() - begin) + " ms");
        assertEquals("no message", refused, (int) ui(StackPaste::refused));
        SystemClock.sleep(1000);
        shot("paste-after-program");
        assertEquals("the paste came after the program", "3", top());
        execute("DROP");                    // removes the 3 and nothing else
        assertEquals("the program ended before", "5", top());
    }

    /** A paste that waits is not made into the calculator that comes in the place of this one. */
    private void pasteThenReplace(String how, Callable<Object> replace) throws Exception {
        execute("TICKS 196608 + WHILE DUP TICKS > REPEAT END DROP 5");      // 24 s, longer than a paste waits
        assertFalse("the program works", ui(NativeLib::isResting));
        int refused = ui(StackPaste::refused);
        ui(() -> {
            StackPaste.paste(activity, "3");
            assertTrue("VOID: the paste does not wait", StackPaste.isWaiting());
            return replace.call();
        });
        SystemClock.sleep(3000);
        rests();
        shot("replaced");
        assertEquals(how + ": the paste is in the other calculator", "7", top());
        assertEquals(how + ": the user is told", refused + 1, (int) ui(StackPaste::refused));
    }

    @Test public void pasteIsNotForTheBackup() throws Exception {
        start();
        TypedKeys.press(activity, 160, 750, '7', 13);
        rests();
        assertEquals("7", top());
        ui(() -> { NativeLib.onBackupSave(); return null; });
        pasteThenReplace("Restore Backup", () -> NativeLib.restoreBackup());
    }

    @Test public void pasteIsNotForTheFileOpenedAgain() throws Exception {
        start();
        TypedKeys.press(activity, 160, 750, '7', 13);
        rests();
        assertEquals("7", top());
        String file = "content://" + LocalFileProvider.AUTHORITY + "/paste-again-" + System.nanoTime();
        activity.getContentResolver().openOutputStream(android.net.Uri.parse(file), "rwt").close();
        assertEquals("saved", 1, (int) ui(() -> NativeLib.onFileSaveAs(file)));
        String folder = settings.getString("settings_kml_folder_embedded", null);
        pasteThenReplace("Open", () -> {
            NativeLib.onFileClose();
            int opened = NativeLib.onFileOpen(file, folder);
            assertTrue("VOID: not opened: " + opened, opened > 0);
            return null;
        });
    }

    /** Port 1 is write-protected, and at the next start no copy can be made: after Cancel the open calculator is still protected. */
    @Test public void portOneStaysProtectedAfterCancel() throws Exception {
        start();
        String file = "content://" + LocalFileProvider.AUTHORITY + "/protected-" + System.nanoTime();
        activity.getContentResolver().openOutputStream(android.net.Uri.parse(file), "rwt").close();
        ui(() -> {
            settings.putBoolean("settings_port1en", true);
            settings.putBoolean("settings_port1wr", false);
            NativeLib.setConfiguration("settings_port1", 1, 1, 0, null);
            return null;
        });
        rests();
        assertFalse(ui(NativeLib::getPort1Writable));
        assertEquals("saved", 1, (int) ui(() -> NativeLib.onFileSaveAs(file)));
        java.lang.reflect.Method note = MainActivity.class.getDeclaredMethod("saveLastDocument", String.class);
        note.setAccessible(true);
        ui(() -> note.invoke(activity, file));
        MainActivity first = activity;
        close();
        for (int i = 0; i < 100 && !first.isDestroyed(); i++) SystemClock.sleep(100);
        assertTrue(first.isDestroyed());
        File blocker = new File(runner.getTargetContext().getNoBackupFilesDir(), "previous-" + Family.id() + ".state");
        File entry = new File(blocker, "occupied");
        assertTrue(blocker.mkdir() && entry.createNewFile());
        try {
            activity = (MainActivity) runner.startActivitySync(new Intent().setClass(runner.getTargetContext(), MainActivity.class)
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
            AccessibilityNodeInfo cancel = button("Cancel");
            assertNotNull("VOID: no question", cancel);
            assertTrue(cancel.performAction(AccessibilityNodeInfo.ACTION_CLICK));
            SystemClock.sleep(3000);
            shot("protected");
            assertTrue(ui(NativeLib::isDocumentAvailable));
            assertTrue("Port 1 is there", ui(NativeLib::getPort1Plugged));
            assertFalse("Port 1 is still write-protected", ui(NativeLib::getPort1Writable));
        } finally {
            entry.delete();
            blocker.delete();
            settings.putString("lastDocument", "");
        }
    }

    @Test public void cardAliasWithAutosave() throws Exception { cardAlias(true); }
    @Test public void cardAliasWithoutAutosave() throws Exception { cardAlias(false); }

    private void cardAlias(boolean autosave) throws Exception {
        start();
        settings.putBoolean("settings_autosave", autosave);
        String file = image(0, 128);
        // LocalFileProvider uses the last path segment, so these are two names for one file.
        String alias = file.replace("/card-", "/other/card-");
        assertNotEquals(file, alias);
        settings.putString("settings_port2load", file);
        DialogFragment d = edit();
        switches(d, "port2en", "port2wr");
        done(d);
        answer("Change Card");
        SystemClock.sleep(4000);
        assertTrue(ui(NativeLib::getPort2Writable));
        execute("731 :2:A STO");
        shot("stored");
        execute(":2:A RCL");
        shot("before-alias");
        assertEquals("STO in Port 2", "731", top());
        touch(904, 1548);
        try (java.io.InputStream in = activity.getContentResolver().openInputStream(android.net.Uri.parse(alias))) {
            byte[] original = new byte[128 * 2048];
            new java.io.DataInputStream(in).readFully(original);
            assertArrayEquals("STO is live and has not yet been saved", new byte[original.length], original);
        }
        confirmed(-1, 3, alias);
        settings.putString("settings_port2load", alias);
        SystemClock.sleep(4000);
        execute(":2:A RCL");
        shot("alias");
        assertEquals("RCL after choosing the second address", "731", top());
        touch(904, 1548);
        String state = file + ".e48";
        String folder = ui(NativeLib::getEmuDirectory);
        ui(() -> {
            java.lang.reflect.Method save = MainActivity.class.getDeclaredMethod("saveDocument", Intent.class, Runnable.class);
            save.setAccessible(true);
            save.invoke(activity, new Intent().setData(android.net.Uri.parse(state)), null);
            assertEquals(state, NativeLib.getCurrentFilename());
            NativeLib.onFileClose();
            settings.clearEmbeddedStateSettings();
            settings.loadFromStateFile(activity, state);
            assertEquals(alias, settings.getString("settings_port2load", ""));
            assertEquals(autosave, settings.getBoolean("settings_autosave", !autosave));
            // This provider has no DocumentFile query. Use the normal native open after resolving the folder.
            java.lang.reflect.Method open = MainActivity.class.getDeclaredMethod("onFileOpenNative", String.class, String.class);
            open.setAccessible(true);
            return open.invoke(activity, state, folder);
        });
        SystemClock.sleep(3500);
        assertEquals(state, ui(NativeLib::getCurrentFilename));
        assertTrue(ui(NativeLib::getPort2Writable));
        execute(":2:A RCL");
        shot("reopened");
        assertEquals("RCL after save and reopen", "731", top());
    }

    @Test public void twoChangesLeaveTheHomeVariable() throws Exception {
        rapidChanges(false);
    }

    @Test public void insertThenRemoveLeavesTheHomeVariable() throws Exception {
        rapidChanges(true);
    }

    private void rapidChanges(boolean second) throws Exception {
        start();
        TypedKeys.press(activity, 150, 600, '7', '3', '1', 13);
        touch(144, 1246); // '
        touch(144, 1699); // alpha
        touch(144, 937);  // A
        TypedKeys.press(activity, 150, 700, 13);
        touch(296, 1246); // STO
        touch(602, 1096); // VAR
        touch(144, 937);
        shot("stored-A");
        assertEquals("731", top());
        if (second) {
            confirmed(-1, 1, image(0, 128));
            confirmed(-1, 0, "");
        } else {
            confirmed(1, -1, "");
            confirmed(3, -1, "");
        }
        SystemClock.sleep(4000);
        shot("after-two");
        assertTrue(ui(NativeLib::getPort1Writable));
        assertFalse(ui(NativeLib::getPort2Plugged));
        assertEquals("empty", top());
        touch(602, 1096);
        touch(144, 937);
        shot("recalled-A");
        assertEquals("731", top());
    }

    @Test public void busyCalculatorKeepsRunning() throws Exception {
        start();
        touch(144, 1850);
        TypedKeys.press(activity, 130, 500, 109, 118, 118);
        for (char c : "DO TICKS DROP UNTIL KEY END DROP ".toCharArray())
            TypedKeys.press(activity, 120, 360, c);
        TypedKeys.press(activity, 130, 600, 118, '5', '7', '9', 13);
        shot("loop");
        TypedKeys.press(activity, 150, 900, 'O'); // EVAL
        DialogFragment d = edit();
        switches(d, "port1wr");
        done(d);
        answer("Change Card");
        SystemClock.sleep(5000);
        shot("busy");
        assertTrue(ui(NativeLib::getPort1Writable));
        assertTrue(settings.getBoolean("settings_port1wr", false));
        TypedKeys.press(activity, 150, 3000, '8');
        shot("loop-finished");
        assertEquals("579", top());
    }
}
