// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.

package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import android.app.Instrumentation;
import android.content.Intent;
import android.os.SystemClock;
import android.util.Log;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.InputStream;

/**
 * The 48 sees a RAM card in Port 2: the card file is plugged in through the settings, as the Port 2 File dialog does,
 * and the calculator reports a card in Port 2, writable. Unplugging removes it.
 */
@RunWith(AndroidJUnit4.class)
public class Port2CardTest {
    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();

    private byte[] read(String uri) throws Exception {
        try (InputStream in = instrumentation.getTargetContext().getContentResolver().openInputStream(android.net.Uri.parse(uri))) {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buffer = new byte[8192];
            for (int n; (n = in.read(buffer)) > 0; ) out.write(buffer, 0, n);
            return out.toByteArray();
        }
    }

    private static int differences(byte[] a, byte[] b) {
        int n = Math.abs(a.length - b.length);
        for (int i = 0; i < Math.min(a.length, b.length); i++) if (a[i] != b[i]) n++;
        return n;
    }

    private byte[] state(String name) throws Exception {
        File file = LocalFileProvider.file(instrumentation.getTargetContext(), name);
        String uri = "content://" + LocalFileProvider.AUTHORITY + "/" + file.getName();
        final int[] result = new int[1];
        instrumentation.runOnMainSync(() -> result[0] = NativeLib.onFileSaveAs(uri));
        assertEquals("Save As " + name, 1, result[0]);
        return read(uri);
    }

    private void settings(boolean plugged, String card) throws Exception {
        Settings settings = EmuApplication.getSettings();
        instrumentation.runOnMainSync(() -> {
            settings.putBoolean("settings_port2en", plugged);
            settings.putBoolean("settings_port2wr", true);
            settings.putString("settings_port2load", card);
            // what the app does when these settings change
            NativeLib.setConfiguration("settings_port2", 1, plugged ? 1 : 0, 1, card);
        });
        SystemClock.sleep(2500);
    }

    // The provider keeps its files in its own package's folder: the card is written through it, as the app reads it.
    private void makeCard(String uri) throws Exception {
        try (java.io.OutputStream out = instrumentation.getTargetContext().getContentResolver().openOutputStream(android.net.Uri.parse(uri))) {
            out.write(new byte[65536]);
        }
    }

    private File copy(String card, String kind) {
        return new File(instrumentation.getTargetContext().getNoBackupFilesDir(), "card-" + StateFile.key(card) + kind);
    }

    /** What the calculator has changed on the card, as the app keeps it until the card file has it: plugged in, the card is that. */
    private byte[] change(String card) throws Exception {
        byte[] before = read(card), now = before.clone();
        now[0] ^= 5;
        now[70] ^= 6;
        now[now.length - 2] ^= 7;
        java.nio.file.Files.write(copy(card, ".base").toPath(), before);
        java.nio.file.Files.write(copy(card, ".new").toPath(), now);
        return now;
    }

    private Object call(String method, Class<?>[] types, Object... arguments) throws Exception {
        java.lang.reflect.Method found = activity.getClass().getDeclaredMethod(method, types);
        found.setAccessible(true);
        java.util.concurrent.FutureTask<Object> task = new java.util.concurrent.FutureTask<>(() -> found.invoke(activity, arguments));
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    private String newCard(byte[] content) throws Exception {
        String card = "content://" + LocalFileProvider.AUTHORITY + "/card-" + System.nanoTime() + ".bin";
        put(card, content);
        return card;
    }

    private void put(String card, byte[] content) throws Exception {
        try (java.io.OutputStream out = instrumentation.getTargetContext().getContentResolver().openOutputStream(android.net.Uri.parse(card), "wt")) {
            out.write(content);
        }
    }

    /** Answering No before Open discards edits in the outgoing calculator, even if both use the same card. */
    @Test public void anotherCalculatorReadsTheCardFile() throws Exception {
        launch(true);
        byte[] original = new byte[65536];
        String card = "content://" + LocalFileProvider.AUTHORITY + "/document-" + System.nanoTime() + ".bin";
        put(card, original);
        settings(true, card);
        state("other-" + System.nanoTime() + ".e48");
        String other = NativeLib.getCurrentFilename();
        settings(false, "");
        state("first-" + System.nanoTime() + ".e48");
        byte[] changed = change(card);
        settings(true, card);
        assertTrue(NativeLib.getPort2Writable());
        EmuApplication.getSettings().putBoolean("settings_autosave", false);
        try {
            // Open after the user declined to save. The regular safety copy must not leak into the new calculator.
            call("onFileOpen", new Class<?>[]{String.class, Intent.class, String.class}, other, null, null);
            assertEquals(other, NativeLib.getCurrentFilename());
            assertTrue(NativeLib.getPort2Writable());
            assertEquals(card, NativeLib.getPort2File());
            assertTrue(differences(changed, original) > 0);
            state("after-" + System.nanoTime() + ".e48");
            org.junit.Assert.assertArrayEquals("only the card file belongs to the other calculator", original, read(card));
        } finally {
            EmuApplication.getSettings().putBoolean("settings_autosave", true);
            settings(false, "");
        }
    }

    /** What the calculator has changed goes into the card file with a save to its file, not with a private copy. */
    @Test public void changesGoIntoTheCardWithASave() throws Exception {
        launch(true);
        byte[] original = new byte[65536];
        String card = newCard(original);
        byte[] changed = change(card);
        settings(true, card);
        assertTrue(NativeLib.getPort2Plugged() && NativeLib.getPort2Writable());
        java.util.concurrent.FutureTask<Boolean> keep = new java.util.concurrent.FutureTask<>(
                () -> NativeLib.keepState(UnsavedState.file(instrumentation.getTargetContext()).getAbsolutePath()));
        instrumentation.runOnMainSync(keep);
        assertTrue(keep.get());
        org.junit.Assert.assertArrayEquals("the card file is as it was", original, read(card));
        org.junit.Assert.assertArrayEquals("the change is kept", changed, java.nio.file.Files.readAllBytes(copy(card, ".new").toPath()));
        state("p2-changed-" + System.nanoTime());
        org.junit.Assert.assertArrayEquals("the card file has it", changed, read(card));
        assertTrue("no copy is left", !copy(card, ".new").exists() && !copy(card, ".base").exists() && !copy(card, ".cut").exists());
        settings(false, "");
    }

    /** No room for a private copy: the card file stays as it is, and the user is told; later it gets everything. */
    @Test public void aCardIsNotWrittenWithoutACopy() throws Exception {
        launch(true);
        byte[] original = new byte[65536];
        String card = newCard(original);
        byte[] changed = change(card);
        settings(true, card);
        assertTrue(copy(card, ".new").delete());
        File block = copy(card, ".new.tmp"), inside = new File(block, "x");
        assertTrue(block.mkdir() && inside.createNewFile());
        state("p2-no-copy-" + System.nanoTime());
        org.junit.Assert.assertArrayEquals("the card file is as it was", original, read(card));
        assertTrue("the app knows", NativeLib.takePort2CardFailure());
        assertTrue(inside.delete() && block.delete());
        state("p2-copy-" + System.nanoTime());
        org.junit.Assert.assertArrayEquals("the card file has it", changed, read(card));
        settings(false, "");
    }

    /** Bytes that look like the beginning of ours, but no write of ours was cut short. */
    @Test public void aCardThatOnlyLooksCutShortIsNotOurs() throws Exception {
        launch(true);
        String card = newCard(new byte[65536]);
        byte[] changed = change(card), foreign = new byte[65536];
        foreign[0] = changed[0];
        put(card, foreign);
        settings(true, card);
        File aside = CardFile.aside(instrumentation.getTargetContext());
        assertTrue("ours is set aside", aside != null && aside.delete());
        state("p2-looks-cut-" + System.nanoTime());
        org.junit.Assert.assertArrayEquals(foreign, read(card));
        settings(false, "");
    }

    /** A sync app writes another card into the file, in place, before the calculator is saved: nothing is written over it. */
    @Test public void aCardThatAnotherAppChangedIsNotWrittenOver() throws Exception {
        launch(true);
        byte[] original = new byte[65536], foreign = original.clone();
        String card = newCard(original);
        byte[] changed = change(card);
        settings(true, card);
        foreign[4711] = 42;
        put(card, foreign);
        android.content.IntentFilter filter = new android.content.IntentFilter(Intent.ACTION_CREATE_DOCUMENT);
        filter.addCategory(Intent.CATEGORY_OPENABLE);
        filter.addDataType("*/*");
        Instrumentation.ActivityMonitor picker = instrumentation.addMonitor(filter, null, true);
        call("OnFileSaveAs", new Class<?>[0]);
        instrumentation.removeMonitor(picker);
        assertEquals("VOID: no window", 1, picker.getHits());
        org.junit.Assert.assertArrayEquals("Save As, before the answer", foreign, read(card));
        call("onActivityResult", new Class<?>[]{int.class, int.class, Intent.class}, 2, android.app.Activity.RESULT_CANCELED, null);
        String state = card + ".e48";
        call("saveDocument", new Class<?>[]{Intent.class, Runnable.class}, new Intent().setData(android.net.Uri.parse(state)), null);
        assertTrue("the state was saved", read(state).length > 1000);
        org.junit.Assert.assertArrayEquals("the card of the other app is still there", foreign, read(card));
        SystemClock.sleep(1000);
        TestDisplay.save(activity, "card-changed", instrumentation.getUiAutomation().takeScreenshot());
        assertTrue("the user is told", CardFile.isChanged());
        String free = newCard(new byte[0]);
        call("saveCardAs", new Class<?>[]{android.net.Uri.class, Intent.class}, android.net.Uri.parse(free), new Intent().setData(android.net.Uri.parse(free)));
        SystemClock.sleep(1500);
        org.junit.Assert.assertArrayEquals("our card is in the new file", changed, read(free));
        assertEquals("and the calculator uses that", free, EmuApplication.getSettings().getString("settings_port2load", ""));
        assertTrue(NativeLib.getPort2Plugged() && NativeLib.getPort2Writable() && !CardFile.isChanged());
        org.junit.Assert.assertArrayEquals(foreign, read(card));
        settings(false, "");
    }

    /** The same while the app was not running. */
    @Test public void aCardChangedBeforeTheStartIsNotWrittenOver() throws Exception {
        launch(true);
        String card = newCard(new byte[65536]);
        byte[] changed = change(card), foreign = new byte[65536];
        foreign[4711] = 42;
        put(card, foreign);
        settings(true, card);
        File aside = CardFile.aside(instrumentation.getTargetContext());
        assertTrue("ours is set aside", aside != null);
        org.junit.Assert.assertArrayEquals(changed, java.nio.file.Files.readAllBytes(aside.toPath()));
        state("p2-foreign-" + System.nanoTime());
        org.junit.Assert.assertArrayEquals(foreign, read(card));
        String free = newCard(new byte[0]);
        call("saveCardAs", new Class<?>[]{android.net.Uri.class, Intent.class}, android.net.Uri.parse(free), new Intent().setData(android.net.Uri.parse(free)));
        org.junit.Assert.assertArrayEquals("saved as a file", changed, read(free));
        assertTrue("and no longer in the app", CardFile.aside(instrumentation.getTargetContext()) == null);
        settings(false, "");
    }

    private android.app.Activity activity;

    private void launch(boolean forget) throws Exception {
        if (forget) {
            EmuApplication.getSettings().putString("lastDocument", "");
            // nor the calculator another test left unsaved: it may be a model without card slots
            UnsavedState.discard(instrumentation.getTargetContext());
        }
        Intent launch = new Intent().setClassName(instrumentation.getTargetContext().getPackageName(), "org.emulator.forty.eight.MainActivity");
        launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        activity = instrumentation.startActivitySync(launch);
        long deadline = SystemClock.uptimeMillis() + 30000;
        while (!NativeLib.isDocumentAvailable() && SystemClock.uptimeMillis() < deadline) SystemClock.sleep(100);
        assertTrue(NativeLib.isDocumentAvailable());
        SystemClock.sleep(2500);

    }

    @Test public void failedCardWriteStopsCloseUntilRetry() throws Exception {
        launch(true);
        String name = "card-" + System.nanoTime() + ".bin", card = "content://" + LocalFileProvider.AUTHORITY + "/" + name;
        byte[] original = new byte[65536];
        original[1234] = 7;
        original[65535] = 9;
        try (java.io.OutputStream out = activity.getContentResolver().openOutputStream(android.net.Uri.parse(card))) {
            out.write(original);
        }
        android.os.Bundle bytes = new android.os.Bundle();
        bytes.putLong("bytes", 100);
        byte[] changed = change(card);
        instrumentation.getTargetContext().getContentResolver().call(android.net.Uri.parse(card), "cut", name, bytes);
        settings(true, card);
        assertTrue(NativeLib.getPort2Plugged() && NativeLib.getPort2Writable());
        java.lang.reflect.Method save = activity.getClass().getDeclaredMethod("saveDocument", Intent.class, Runnable.class);
        save.setAccessible(true);
        Intent target = new Intent().setData(android.net.Uri.parse(card + ".e48"));
        Runnable close = () -> NativeLib.onFileClose();
        for (boolean retry : new boolean[]{false, true}) {
            java.util.concurrent.FutureTask<Object> task = new java.util.concurrent.FutureTask<>(
                    () -> save.invoke(activity, retry ? null : target, close));
            instrumentation.runOnMainSync(task);
            task.get();
            if (!retry) {
                assertTrue("the state was saved", read(target.getDataString()).length > 1000);
                assertTrue("the card write failed", differences(original, read(card)) != 0);
                assertTrue("the calculator and live card are still open", NativeLib.isDocumentAvailable() && NativeLib.getPort2Plugged());
                instrumentation.getTargetContext().getContentResolver().call(android.net.Uri.parse(card), "whole", name, bytes);
            }
        }
        assertTrue("retry closed the calculator", !NativeLib.isDocumentAvailable());
        org.junit.Assert.assertArrayEquals("retry wrote the whole card", changed, read(card));
    }

    /** Save As opens its window with the card safe in the private copy, also when the card file refuses to be written. */
    @Test public void saveAsKeepsTheCardBeforeThePicker() throws Exception {
        launch(true);
        byte[] original = new byte[65536];
        String card = newCard(original);
        byte[] changed = change(card);
        android.os.Bundle bytes = new android.os.Bundle();
        bytes.putLong("bytes", 100);
        android.net.Uri uri = android.net.Uri.parse(card);
        activity.getContentResolver().call(uri, "cut", uri.getLastPathSegment(), bytes);
        settings(true, card);
        assertTrue(NativeLib.getPort2Plugged() && NativeLib.getPort2Writable());
        android.content.IntentFilter filter = new android.content.IntentFilter(Intent.ACTION_CREATE_DOCUMENT);
        filter.addCategory(Intent.CATEGORY_OPENABLE);
        filter.addDataType("*/*");
        Instrumentation.ActivityMonitor picker = instrumentation.addMonitor(filter, null, true);
        try {
            call("OnFileSaveAs", new Class<?>[0]);
            assertEquals("the window opens", 1, picker.getHits());
        } finally {
            instrumentation.removeMonitor(picker);
        }
        org.junit.Assert.assertArrayEquals("the card file is as it was", original, read(card));
        org.junit.Assert.assertArrayEquals("the card is kept", changed, java.nio.file.Files.readAllBytes(copy(card, ".new").toPath()));
        activity.getContentResolver().call(uri, "whole", uri.getLastPathSegment(), bytes);
        settings(false, "");
    }

    @Test public void cardIsSeen() throws Exception {
        launch(true);
        File card = LocalFileProvider.file(instrumentation.getTargetContext(), "card-" + System.nanoTime() + ".bin");
        String cardUri = "content://" + LocalFileProvider.AUTHORITY + "/" + card.getName();
        makeCard(cardUri);   // a 32 KB card, as the dialog makes it

        settings(false, "");
        boolean beforePlugged = NativeLib.getPort2Plugged();
        byte[] without = state("p2-without-" + System.nanoTime());
        settings(true, cardUri);
        boolean plugged = NativeLib.getPort2Plugged(), writable = NativeLib.getPort2Writable();
        byte[] with = state("p2-with-" + System.nanoTime());
        settings(false, "");
        boolean after = NativeLib.getPort2Plugged();
        Log.i("Port2Card", "ports possible " + NativeLib.isPortExtensionPossible() + "; Port 2 plugged: before " + beforePlugged + ", with the card " + plugged + " (writable " + writable
                + "), after unplugging " + after + "; the saved state is " + without.length + " and " + with.length + " bytes");
        assertTrue("no card in Port 2 to start with", !beforePlugged);
        assertTrue("the calculator does not see the card", plugged);
        assertTrue("the card is not writable", writable);
        assertTrue("the card is still there after unplugging", !after);
        Log.i("Port2Card", "RESULT PASS");
    }

    /** A provider refuses the write when the user protects the card, then accepts a retry on the same descriptor. */
    @Test public void refusingTheWriteKeepsTheLiveCard() throws Exception {
        launch(true);
        String name = "card-" + System.nanoTime() + ".bin";
        android.net.Uri card = android.net.Uri.parse("content://" + LocalFileProvider.AUTHORITY + "/" + name);
        byte[] original = new byte[65536];
        original[1234] = 7;
        original[original.length - 1] = 9;
        try (java.io.OutputStream out = activity.getContentResolver().openOutputStream(card)) {
            out.write(original);
        }
        android.os.Bundle limit = new android.os.Bundle();
        limit.putLong("bytes", 100);
        android.content.ContentResolver files = activity.getContentResolver();
        byte[] changed = change(card.toString());
        files.call(card, "cut", name, limit);
        settings(true, card.toString());
        assertTrue("the card is writable", NativeLib.getPort2Writable());
        Settings prefs = EmuApplication.getSettings();
        java.lang.reflect.Method apply = activity.getClass().getDeclaredMethod("updateFromPreferences", String.class, boolean.class);
        apply.setAccessible(true);
        try {
            protect(prefs, apply);
            TestDisplay.save(activity, "port2-refused", instrumentation.getUiAutomation().takeScreenshot());
            assertTrue("the provider refused a write", read(card.toString())[0] != 0);
            assertTrue("the card stays writable", NativeLib.getPort2Writable());
            assertTrue("the setting is restored", prefs.getBoolean("settings_port2wr", false));
            assertEquals(card.toString(), prefs.getString("settings_port2load", ""));
        } finally {
            files.call(card, "whole", name, null);
        }
        protect(prefs, apply);
        assertTrue("the card is now protected", NativeLib.getPort2Plugged() && !NativeLib.getPort2Writable());
        org.junit.Assert.assertArrayEquals("the live copy repaired the entire card", changed, read(card.toString()));
        settings(false, "");
    }

    private void protect(Settings prefs, java.lang.reflect.Method apply) throws Exception {
        java.util.concurrent.FutureTask<Void> change = new java.util.concurrent.FutureTask<>(() -> {
            prefs.putBoolean("settings_port2wr", false);
            apply.invoke(activity, "settings_port2", true);
            return null;
        });
        instrumentation.runOnMainSync(change);
        change.get();
        SystemClock.sleep(800);
    }

    /** Without Auto Save, and with room for the calculator but not for its card, Android ends the app: the next start says so. */
    @Test public void aCardThatCouldNotBeKeptIsToldAtTheNextStart() throws Exception {
        launch(true);
        String name = "p2-not-kept-" + System.nanoTime();
        state(name);
        call("saveLastDocument", new Class<?>[]{String.class}, NativeLib.getCurrentFilename());
        byte[] original = new byte[65536];
        String card = "content://" + LocalFileProvider.AUTHORITY + "/document-" + System.nanoTime() + ".bin";
        put(card, original);
        change(card);
        settings(true, card);
        File block = copy(card, ".new.tmp"), inside = new File(block, "x");
        assertTrue(copy(card, ".new").delete() && block.mkdir() && inside.createNewFile());
        EmuApplication.getSettings().putBoolean("settings_autosave", false);
        try {
            android.app.Activity closing = activity;
            instrumentation.runOnMainSync(closing::finish);
            for (int i = 0; i < 300 && !closing.isDestroyed(); i++) SystemClock.sleep(100);
            assertTrue("VOID: the app is not closed", closing.isDestroyed());
            assertTrue("the calculator is kept", UnsavedState.file(instrumentation.getTargetContext()).isFile());
            org.junit.Assert.assertArrayEquals("the card file is left alone", original, read(card));
            launch(false);
            java.lang.reflect.Field text = FailedSave.class.getDeclaredField("atStart"), box = FailedSave.class.getDeclaredField("box");
            text.setAccessible(true);
            box.setAccessible(true);
            for (int i = 0; i < 100 && box.get(null) == null; i++) SystemClock.sleep(100);
            String told = (String) text.get(null);
            assertTrue("told at the start: " + told, told != null && told.contains(name) && told.contains("could not be saved"));
            instrumentation.runOnMainSync(() -> {
                try { ((androidx.appcompat.app.AlertDialog) box.get(null)).getButton(-1).performClick(); }
                catch (IllegalAccessException e) { throw new AssertionError(e); }
            });
        } finally {
            EmuApplication.getSettings().putBoolean("settings_autosave", true);
            inside.delete();
            block.delete();
            settings(false, "");
            EmuApplication.getSettings().putString("lastDocument", "");
            UnsavedState.discard(instrumentation.getTargetContext());
        }
    }

    /** The file of the card refuses to be written: the app must know, and must not once the file takes it again. */
    @Test public void refusedCardIsNoticed() throws Exception {
        launch(true);
        String name = "card-" + System.nanoTime() + ".bin", card = "content://" + LocalFileProvider.AUTHORITY + "/" + name;
        makeCard(card);
        change(card);
        java.lang.reflect.Method failed = activity.getClass().getDeclaredMethod("port2CardFailed");
        failed.setAccessible(true);
        for (boolean refuse : new boolean[]{true, false}) {
            android.os.Bundle bytes = new android.os.Bundle();
            bytes.putLong("bytes", 100);
            instrumentation.getTargetContext().getContentResolver()
                    .call(android.net.Uri.parse(card), refuse ? "cut" : "whole", name, bytes);
            if (refuse) settings(true, card);
            assertTrue("the card is plugged and writable", NativeLib.getPort2Plugged() && NativeLib.getPort2Writable());
            state("p2-refused-" + System.nanoTime());
            final Object[] said = new Object[1];
            final Throwable[] failure = new Throwable[1];
            instrumentation.runOnMainSync(() -> {
                try { said[0] = failed.invoke(activity); } catch (Throwable e) { failure[0] = e; }
            });
            assertTrue("asking the app: " + failure[0], failure[0] == null);
            assertEquals("the app says that the card is not written", refuse, said[0]);
            assertTrue("it says so once for each save", !NativeLib.takePort2CardFailure());
        }
        settings(false, "");
        state("p2-none-" + System.nanoTime());
        assertTrue("no card, no message", !NativeLib.takePort2CardFailure());
    }

    /**
     * The Port 2 choice is saved with the calculator's state file, as the app does it for Save As and when it leaves
     * the screen: after the card is unplugged, opening the state file plugs it again.
     */
    @Test public void cardIsKeptInTheStateFile() throws Exception {
        launch(true);
        File card = LocalFileProvider.file(instrumentation.getTargetContext(), "card-" + System.nanoTime() + ".bin");
        String cardUri = "content://" + LocalFileProvider.AUTHORITY + "/" + card.getName();
        makeCard(cardUri);
        File stateFile = LocalFileProvider.file(instrumentation.getTargetContext(), "p2-state-" + System.nanoTime() + ".e48");
        String stateUri = "content://" + LocalFileProvider.AUTHORITY + "/" + stateFile.getName();
        settings(true, cardUri);
        assertTrue("the card is not plugged", NativeLib.getPort2Plugged());
        // Save As, the way the app does it (the state, then the settings embedded behind it)
        final Throwable[] failure = new Throwable[1];
        instrumentation.runOnMainSync(() -> {
            try {
                java.lang.reflect.Method save = activity.getClass().getDeclaredMethod("saveDocument", Intent.class, Runnable.class);
                save.setAccessible(true);
                save.invoke(activity, new Intent().setData(android.net.Uri.parse(stateUri)), null);
            } catch (Throwable e) { failure[0] = e; }
        });
        assertTrue("Save As failed: " + failure[0], failure[0] == null);
        settings(false, "");
        assertTrue("the card is still plugged", !NativeLib.getPort2Plugged());
        // open it again as onFileOpen() does: the settings embedded in the state file first, then the state itself.
        // (onFileOpen() also asks the document provider whether the card file exists; this test's provider has no
        // such query, so the existence check is left out.)
        instrumentation.runOnMainSync(() -> {
            try {
                Settings settings = EmuApplication.getSettings();
                settings.setIsDefaultSettings(false);
                settings.clearEmbeddedStateSettings();
                settings.loadFromStateFile(instrumentation.getTargetContext(), stateUri);
                assertEquals("settings_port2en in the state file", true, settings.getBoolean("settings_port2en", false));
                assertEquals("settings_port2load in the state file", cardUri, settings.getString("settings_port2load", ""));
                java.lang.reflect.Method open = activity.getClass().getDeclaredMethod("onFileOpenNative", String.class, String.class);
                open.setAccessible(true);
                open.invoke(activity, stateUri, null);
            } catch (Throwable e) { failure[0] = e; }
        });
        assertTrue("Open failed: " + failure[0], failure[0] == null);
        SystemClock.sleep(3000);
        boolean after = NativeLib.getPort2Plugged(), writable = NativeLib.getPort2Writable();
        Log.i("Port2Card", "after opening the state file: card plugged " + after + ", writable " + writable);
        assertTrue("the card is gone after opening the state file", after);
        assertTrue("the card is not writable after opening the state file", writable);
        Log.i("Port2Card", "RESULT PASS state file");
    }
}
