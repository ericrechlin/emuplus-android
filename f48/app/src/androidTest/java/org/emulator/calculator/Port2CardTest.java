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

    private android.app.Activity activity;

    private void launch(boolean forget) throws Exception {
        if (forget) EmuApplication.getSettings().putString("lastDocument", "");
        Intent launch = new Intent().setClassName(instrumentation.getTargetContext().getPackageName(), "org.emulator.forty.eight.MainActivity");
        launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        activity = instrumentation.startActivitySync(launch);
        long deadline = SystemClock.uptimeMillis() + 30000;
        while (!NativeLib.isDocumentAvailable() && SystemClock.uptimeMillis() < deadline) SystemClock.sleep(100);
        assertTrue(NativeLib.isDocumentAvailable());
        SystemClock.sleep(2500);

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

    /** The Port 2 choice is saved with the calculator's state file: after the activity is gone and comes back, the card is still there. */
    @Test public void cardSurvivesRestart() throws Exception {
        launch(true);
        File card = LocalFileProvider.file(instrumentation.getTargetContext(), "card-" + System.nanoTime() + ".bin");
        String cardUri = "content://" + LocalFileProvider.AUTHORITY + "/" + card.getName();
        makeCard(cardUri);
        File stateFile = LocalFileProvider.file(instrumentation.getTargetContext(), "p2-state-" + System.nanoTime() + ".e48");
        String stateUri = "content://" + LocalFileProvider.AUTHORITY + "/" + stateFile.getName();
        // the calculator has a state file, as after Save As in the app
        final int[] result = new int[1];
        instrumentation.runOnMainSync(() -> {
            result[0] = NativeLib.onFileSaveAs(stateUri);
            EmuApplication.getSettings().putString("lastDocument", stateUri);
        });
        assertEquals(1, result[0]);
        settings(true, cardUri);
        assertTrue("the card is not plugged", NativeLib.getPort2Plugged());
        // leaving the app saves the state file (onPause), the way the system does when it ends the process
        instrumentation.runOnMainSync(() -> activity.finish());
        SystemClock.sleep(3000);
        launch(false);
        boolean after = NativeLib.getPort2Plugged(), writable = NativeLib.getPort2Writable();
        Log.i("Port2Card", "after the restart: card plugged " + after + ", writable " + writable);
        assertTrue("the card is gone after the restart", after);
        assertTrue("the card is not writable after the restart", writable);
        Log.i("Port2Card", "RESULT PASS restart");
    }
}
