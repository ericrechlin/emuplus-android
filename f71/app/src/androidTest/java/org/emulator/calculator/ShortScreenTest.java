// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotEquals;
import static org.junit.Assert.assertTrue;

import android.net.Uri;
import android.util.Log;
import android.widget.TextView;

import androidx.lifecycle.Lifecycle;
import androidx.test.core.app.ActivityScenario;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.emulator.seventy.one.MainActivity;
import org.emulator.seventy.one.R;
import org.junit.Assume;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.List;

/**
 * A file whose Large Screen ends too early: the calculator opens without the name of the file, and nothing
 * writes to that file. The whole file and one without a screen, as 1.0 wrote it, keep their name.
 * The test replaces the open calculator, so it needs -e allowNewDocument true.
 */
@RunWith(AndroidJUnit4.class)
public class ShortScreenTest {
    private static final String TAG = "ShortScreen";
    private static final byte[] SCREEN = "Emu71+ Screen\u0001\0".getBytes(StandardCharsets.ISO_8859_1);

    private static List<?> windows() throws ReflectiveOperationException {
        Class<?> global = Class.forName("android.view.WindowManagerGlobal");
        Field field = global.getDeclaredField("mViews");
        field.setAccessible(true);
        return new java.util.ArrayList<>((List<?>) field.get(global.getMethod("getInstance").invoke(null)));
    }

    /** The text of all open messages; each is answered with its first button. */
    private static String answerMessages() throws InterruptedException {
        StringBuilder text = new StringBuilder();
        for (int i = 0; i < 10; i++) {
            InstrumentationRegistry.getInstrumentation().runOnMainSync(() -> {
                try {
                    for (Object v : windows()) {
                        android.view.View window = (android.view.View) v, message = window.findViewById(android.R.id.message);
                        if (!(message instanceof TextView) || !message.isShown()) continue;
                        android.view.View button = window.findViewById(android.R.id.button1);
                        if (button == null || !button.isShown()) button = window.findViewById(android.R.id.button2);
                        if (button == null || !button.isShown()) continue;
                        text.append(((TextView) message).getText()).append('\n');
                        button.performClick();
                        break;
                    }
                } catch (ReflectiveOperationException e) { throw new AssertionError(e); }
            });
            Thread.sleep(250);
        }
        return text.toString();
    }

    private static void write(MainActivity a, String url, byte[] data) throws IOException {
        try (OutputStream out = a.getContentResolver().openOutputStream(Uri.parse(url), "rwt")) { out.write(data); }
    }

    private static byte[] read(MainActivity a, String url) throws IOException {
        try (InputStream in = a.getContentResolver().openInputStream(Uri.parse(url)); ByteArrayOutputStream out = new ByteArrayOutputStream()) {
            byte[] b = new byte[4096];
            for (int n; (n = in.read(b)) != -1; ) out.write(b, 0, n);
            return out.toByteArray();
        }
    }

    private static int screenAt(byte[] state) {
        for (int i = state.length - SCREEN.length; i >= 0; i--)
            if (Arrays.equals(SCREEN, Arrays.copyOfRange(state, i, i + SCREEN.length))) return i;
        throw new AssertionError("the file has no Large Screen");
    }

    /** As File, Open and the start of the app do it. */
    private static String open(String url) throws InterruptedException {
        SavedState.onMain(a -> {
            Method m = MainActivity.class.getDeclaredMethod("onFileOpen", String.class, android.content.Intent.class, String.class);
            m.setAccessible(true);
            m.invoke(a, url, null, null);
        });
        return answerMessages();
    }

    private static String name() {
        final String[] name = {null};
        SavedState.onMain(a -> { assertTrue("a calculator is open", NativeLib.isDocumentAvailable()); name[0] = NativeLib.getCurrentFilename(); });
        return name[0];
    }

    private static String shownName() {
        final String[] name = {""};
        SavedState.onMain(a -> {
            TextView v = a.findViewById(R.id.nav_header_subtitle);
            if (v != null) name[0] = v.getText().toString();
        });
        return name[0];
    }

    private static String lastDocument() { return EmuApplication.getSettings().getString("lastDocument", ""); }

    private static void type(String text) throws InterruptedException {
        for (char c : text.toCharArray()) {
            SavedState.onMain(a -> {
                VirtualKeyMapper.MappedKey k = VirtualKeyMapper.resolve(c);
                assertTrue("key " + (int) c, k != null && NativeLib.keyTap(k.vk, k.shift));
            });
            Thread.sleep(150);
        }
        Thread.sleep(700);
    }

    private static boolean onScreen(String want, long ms) throws InterruptedException {
        final String[] text = {""};
        for (long end = System.currentTimeMillis() + ms; System.currentTimeMillis() < end; Thread.sleep(250)) {
            SavedState.onMain(a -> text[0] = String.valueOf(LargeScreen.screenText()));
            if (text[0].contains(want)) return true;
        }
        Log.i(TAG, "not on the screen: " + want + "\n" + text[0]);
        return false;
    }

    @Test
    public void incompleteScreenLeavesTheFileAlone() throws Exception {
        Assume.assumeTrue("true".equals(InstrumentationRegistry.getArguments().getString("allowNewDocument")));
        final String[] url = new String[4];
        final byte[][] data = new byte[3][];
        try (ActivityScenario<MainActivity> scenario = ActivityScenario.launch(MainActivity.class)) {
            Thread.sleep(1500);
            answerMessages();
            SavedState.onMain(a -> {
                Method m = MainActivity.class.getDeclaredMethod("newFileFromKML", String.class, String.class, boolean.class);
                m.setAccessible(true);
                m.invoke(a, "real71b-terminal.kml", null, false);
            });
            answerMessages();
            assertTrue("the firmware has started", onScreen("Memory Lost", 30000));
            type("Q=4711\n");
            type("Q+1\n");
            assertTrue("the first result", onScreen("4712", 10000));
            SavedState.onMain(a -> {
                for (int i = 0; i < 4; i++) url[i] = SavedState.newFile(a, new String[]{"whole.e71", "short.e71", "noscreen.e71", "saved-as.e71"}[i]);
                assertEquals("saved", 1, NativeLib.onFileSaveAs(url[0]));
                data[0] = read(a, url[0]);
                int at = screenAt(data[0]), size = ByteBuffer.wrap(data[0], at + SCREEN.length, 4).order(ByteOrder.LITTLE_ENDIAN).getInt();
                int end = at + SCREEN.length + 4 + size;
                assertTrue("the screen is in the file", size > 0 && end <= data[0].length);
                data[1] = Arrays.copyOf(data[0], end - 1);
                data[2] = Arrays.copyOf(data[0], at);
                write(a, url[1], data[1]);
                write(a, url[2], data[2]);
                Log.i(TAG, "whole " + data[0].length + ", screen at " + at + " with " + size + " bytes");
            });

            // controls: the whole file, and one without a screen
            assertFalse(open(url[0]).contains("incomplete"));
            assertEquals(url[0], name());
            assertEquals(url[0], lastDocument());
            assertTrue("the screen of the whole file", onScreen("4712", 5000));
            assertFalse(open(url[2]).contains("incomplete"));
            assertEquals(url[2], name());
            assertEquals(url[2], lastDocument());

            String said = open(url[1]);
            Log.i(TAG, "short: " + said);
            assertTrue("the warning: " + said, said.contains("Large Screen in this file is incomplete"));
            assertEquals("no name in the core", "", name());
            assertFalse("the name is shown: " + shownName(), shownName().contains("short.e71"));
            assertNotEquals("not the last document", url[1], lastDocument());
            type("Q+2\n");
            assertTrue("the memory is whole", onScreen("4713", 10000));

            // to the background, where the automatic save runs, and back
            scenario.moveToState(Lifecycle.State.CREATED);
            Thread.sleep(1000);
            scenario.moveToState(Lifecycle.State.RESUMED);
            Thread.sleep(1000);
            answerMessages();
            assertEquals("no name after the background", "", name());
            SavedState.onMain(a -> assertArrayEquals("the file after the background", data[1], read(a, url[1])));
        }

        // a new start brings the calculator back, still without a name
        try (ActivityScenario<MainActivity> scenario = ActivityScenario.launch(MainActivity.class)) {
            Thread.sleep(2000);
            String said = answerMessages();
            assertFalse("no warning at the new start: " + said, said.contains("incomplete"));
            assertEquals("no name after the new start", "", name());
            assertTrue("the work after the new start", onScreen("4713", 10000));
            SavedState.onMain(a -> assertArrayEquals("the file after the new start", data[1], read(a, url[1])));

            SavedState.onMain(a -> assertEquals("saved as", 1, NativeLib.onFileSaveAs(url[3])));
            assertFalse(open(url[3]).contains("incomplete"));
            assertEquals(url[3], name());
            assertTrue("the screen of the new file", onScreen("4713", 10000));
            type("Q+3\n");
            assertTrue("the memory of the new file", onScreen("4714", 10000));
            SavedState.onMain(a -> {
                assertArrayEquals("the file at the end", data[1], read(a, url[1]));
                NativeLib.onFileClose();
            });
        }
    }
}
