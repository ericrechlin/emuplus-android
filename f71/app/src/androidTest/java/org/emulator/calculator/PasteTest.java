// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import android.view.accessibility.AccessibilityNodeInfo;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertTrue;
import static org.junit.Assert.assertNull;

import android.app.Instrumentation;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Intent;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.emulator.seventy.one.MainActivity;
import org.junit.After;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.util.concurrent.Callable;
import java.util.List;
import java.util.concurrent.FutureTask;

/** Paste on the HP-71B: a running command is not broken off, the screen does not stand still, and at the cursor the text is there. */
@RunWith(AndroidJUnit4.class)
public class PasteTest {
    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();
    private MainActivity activity;

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    private String screen() throws Exception {
        String text = ui(LargeScreen::screenText);
        return text == null ? "" : text;
    }

    private String last() throws Exception {
        String[] lines = screen().split("\n");
        for (int i = lines.length - 1; i >= 0; i--) if (!lines[i].trim().isEmpty()) return lines[i].trim();
        return "";
    }

    private boolean comes(String line, long ms) throws Exception {
        for (long end = SystemClock.uptimeMillis() + ms; SystemClock.uptimeMillis() < end; SystemClock.sleep(50))
            if (last().equalsIgnoreCase(line)) return true;
        return false;
    }

    private void type(String text) throws Exception {
        for (char c : text.toCharArray()) {
            VirtualKeyMapper.MappedKey key = VirtualKeyMapper.resolve(c);
            assertNotNull("a key for " + c, key);
            ui(() -> NativeLib.keyTap(key.vk, key.shift));
            SystemClock.sleep(150);
        }
    }

    /** Types a line until it stands on the screen: on a busy device a key can be lost. */
    private void line(String text) throws Exception {
        for (int i = 0; i < 4; i++) {
            type(text);
            if (comes(">" + text, 3000)) return;
            clear();
        }
        throw new AssertionError("could not type " + text + "; screen:\n" + screen());
    }

    private void clear() throws Exception {
        // a slow computer: the calculator does not see every short tap
        for (int i = 0; i < 5 && (i == 0 || !last().equals(">")); i++) {
            ui(() -> NativeLib.keyTap(0x1B, false));   // ON, ATTN
            SystemClock.sleep(800);
        }
    }

    private void clipboard(String text) throws Exception {
        ui(() -> { activity.getSystemService(ClipboardManager.class).setPrimaryClip(ClipData.newPlainText("", text)); return null; });
    }

    /** Edit, Paste. Returns the longest time the UI thread did not answer in the next 5 seconds. */
    private long paste() throws Exception {
        Handler main = new Handler(Looper.getMainLooper());
        main.post(() -> activity.sendMenuItemCommand(20));
        long longest = 0;
        for (long end = SystemClock.uptimeMillis() + 5000; SystemClock.uptimeMillis() < end; SystemClock.sleep(20)) {
            long asked = SystemClock.uptimeMillis();
            FutureTask<Long> answer = new FutureTask<>(SystemClock::uptimeMillis);
            main.post(answer);
            longest = Math.max(longest, answer.get() - asked);
        }
        return longest;
    }

    private void shot(String name) throws Exception {
        TestDisplay.save(activity, "paste-" + name, instrumentation.getUiAutomation().takeScreenshot());
    }

    @After public void finish() throws Exception {
        if (activity == null) return;
        ui(() -> { activity.finish(); return null; });
        SystemClock.sleep(2000);
        UnsavedState.discard(instrumentation.getTargetContext());
        EmuApplication.getSettings().putString("lastDocument", "");
    }

    private void open() throws Exception {
        UnsavedState.discard(instrumentation.getTargetContext());
        Instrumentation.ActivityMonitor started = instrumentation.addMonitor(MainActivity.class.getName(), null, false);
        instrumentation.getTargetContext().startActivity(new Intent("org.emuplus.action.NEW_FACE").putExtra("script", "real71b-terminal.kml")
                .setClassName(instrumentation.getTargetContext().getPackageName(), MainActivity.class.getName())
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
        activity = (MainActivity) instrumentation.waitForMonitorWithTimeout(started, 60000);
        assertNotNull("the app is open", activity);
        for (int i = 0; i < 600 && !ui(() -> NativeLib.isDocumentAvailable() && LargeScreen.isActive()); i++) SystemClock.sleep(100);
        SystemClock.sleep(8000);
        clear();
    }

    /** The user selected one text, but another app replaces it before the paste worker can start. */
    private void pasteSelection(String selected, String replacement) throws Exception {
        clipboard(selected);
        String original = ui(activity::clipboardPasteText);
        assertEquals(selected, original);
        clipboard(replacement);
        assertEquals(replacement, ui(activity::clipboardPasteText));
        ui(() -> {
            java.lang.reflect.Field field = MainActivity.class.getDeclaredField("hpilTools");
            field.setAccessible(true);
            Object tools = field.get(activity);
            java.lang.reflect.Method paste = tools.getClass().getDeclaredMethod("paste", String.class);
            paste.setAccessible(true);
            paste.invoke(tools, original);
            return null;
        });
    }

    @Test public void pasteChecksAndTypesOnlyTheOriginalSelection() throws Exception {
        open();
        pasteSelection("123", "999");
        assertTrue("the first line is pasted", comes(">123", 5000));
        clear();
        pasteSelection("12\u2033", "999");
        String refused = message(5000);
        assertNotNull("the first line must be refused", refused);
        assertTrue(refused, refused.contains("U+2033"));
        ok();
        assertEquals("no replacement text pasted", ">", last());
        pasteSelection("12\0X", "999");
        String one = message(5000);
        assertNotNull(one);
        assertTrue(one, one.startsWith("The text has") && one.contains("U+0000"));
        ok();
        pasteSelection("10 A=1\n20 B=2\0X", "999");
        String two = message(5000);
        assertNotNull(two);
        assertTrue(two, two.startsWith("Line 2 of the text") && two.contains("U+0000"));
        ok();
        assertEquals("no partial input", ">", last());
    }

    @Test public void aRunningCommandGoesOnAndAtTheCursorTheTextIsThere() throws Exception {
        open();
        clipboard("111+222");

        // at the cursor
        long still = paste();
        shot("1-line");
        assertEquals("pasted at the cursor", ">111+222", last());
        android.util.Log.i("TestResult", "71B paste at the cursor: the screen stood still for " + still + " ms at most");
        type("\n");
        assertTrue("the pasted line gives its result; screen:\n" + screen(), comes("333", 5000) || screen().contains("333"));
        clear();

        // while a command runs, which ends by itself after 12 s
        line("WAIT 12 @ DISP 700+77");
        type("\n");
        SystemClock.sleep(1000);
        long busy = paste();
        shot("2-busy");
        String told = message(5000);
        assertEquals("The calculator is busy: nothing was pasted. Paste again when the cursor blinks.", told);
        ok();
        android.util.Log.i("TestResult", "71B paste while a command runs: the screen stood still for " + busy + " ms at most");
        assertFalse("nothing was pasted; screen:\n" + screen(), screen().contains(">111+222\n111+222"));
        assertFalse("the command still runs after the paste; screen:\n" + screen(), screen().matches("(?s).*\\n *777\\s.*"));
        for (int i = 0; i < 300 && !screen().matches("(?s).*\\n *777\\s.*"); i++) SystemClock.sleep(100);
        shot("3-after");
        assertTrue("the command was not broken off; screen:\n" + screen(), screen().matches("(?s).*\\n *777\\s.*"));
        assertTrue("the app answered while Paste waited: " + busy + " ms", busy < 1200);      // a pause for the copy waits 300 ms for the calculator

        // and then it can be pasted
        clear();
        paste();
        assertEquals("pasted after the command", ">111+222", last());
        shot("4-line");

        // the text goes in on its own thread: no other calculator is opened meanwhile
        clear();
        ui(() -> { activity.sendMenuItemCommand(20); assertTrue("the paste is on its way", LoadGuard.running()); return null; });
        for (int i = 0; i < 100 && ui(LoadGuard::running); i++) SystemClock.sleep(50);
        assertFalse("the paste has ended", ui(LoadGuard::running));
    }

    private void load(android.net.Uri file) throws Exception {
        ui(() -> {
            java.lang.reflect.Field field = MainActivity.class.getDeclaredField("hpilTools");
            field.setAccessible(true);
            Object tools = field.get(activity);
            java.lang.reflect.Method load = tools.getClass().getDeclaredMethod("runLoad", java.util.List.class);
            load.setAccessible(true);
            load.invoke(tools, java.util.Collections.singletonList(file));
            return null;
        });
    }

    /** The program is in, but the calculator cannot be saved: the user is told now, and the next start says what it opens. */
    @Test public void aLoadThatCannotBeSavedIsTold() throws Exception {
        open();
        android.content.ContentResolver files = instrumentation.getTargetContext().getContentResolver();
        android.net.Uri program = android.net.Uri.parse("content://" + LocalFileProvider.AUTHORITY + "/load-" + System.nanoTime() + ".txt");
        try (java.io.OutputStream out = files.openOutputStream(program, "wt")) {
            out.write("10 DISP 1\n".getBytes());
        }
        String name = "loaded-" + System.nanoTime() + ".e71";
        android.net.Uri state = android.net.Uri.parse("content://" + LocalFileProvider.AUTHORITY + "/" + name);
        try (java.io.OutputStream out = files.openOutputStream(state, "wt")) {
            out.write(0);
        }
        assertEquals(1, (int) ui(() -> NativeLib.onFileSaveAs(state.toString())));
        EmuApplication.getSettings().putString("lastDocument", state.toString());
        UnsavedState.discardWhenNoted(instrumentation.getTargetContext());
        android.os.Bundle none = new android.os.Bundle();
        none.putLong("bytes", 0);
        try {
            load(program);
            assertTrue("the load is on its way", ui(LoadGuard::running));
            files.call(state, "cut", name, none);
            StringBuilder told = new StringBuilder();
            for (String text; (text = message(told.length() == 0 ? 60000 : 3000)) != null; ok()) told.append(text).append("\n");
            assertTrue(told.toString(), told.toString().contains(name + " could not be saved. The calculator is still open"));
            Instrumentation.ActivityMonitor started = instrumentation.addMonitor(MainActivity.class.getName(), null, false);
            instrumentation.getTargetContext().startActivity(new Intent()
                    .setClassName(instrumentation.getTargetContext().getPackageName(), MainActivity.class.getName())
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
            activity = (MainActivity) instrumentation.waitForMonitorWithTimeout(started, 60000);
            assertNotNull("the app is open", activity);
            told.setLength(0);
            for (String text; (text = message(told.length() == 0 ? 60000 : 3000)) != null; ok()) told.append(text).append("\n");
            assertTrue(told.toString(), told.toString().contains("opens from the copy that Emu+ kept"));
            assertEquals("it still has its file", state.toString(), ui(NativeLib::getCurrentFilename));
            clear();
            line("LIST 10");
            type("\n");
            assertTrue("the program is there; screen:\n" + screen(), comes("10 DISP 1", 8000));
        } finally {
            files.call(state, "whole", name, null);
        }
    }

    /** Load Program cannot load now. It must say so without a touch of the calculator. */
    @Test public void aRefusedLoadLeavesTheRunningCommandAlone() throws Exception {
        open();
        android.net.Uri file = android.net.Uri.parse("content://" + LocalFileProvider.AUTHORITY + "/load-" + System.nanoTime() + ".txt");
        try (java.io.OutputStream out = instrumentation.getTargetContext().getContentResolver().openOutputStream(file, "wt")) {
            out.write("10 DISP 1\n".getBytes());
        }
        line("WAIT 15 @ DISP 700+44");
        type("\n");
        SystemClock.sleep(1500);
        load(file);
        String told = message(10000);
        assertNotNull("the user is told", told);
        assertTrue(told, told.contains("Nothing was loaded"));
        ok();
        for (int i = 0; i < 400 && !screen().matches("(?s).*\\n *744\\s.*"); i++) SystemClock.sleep(100);
        shot("refused-load");
        assertTrue("the command was not broken off; screen:\n" + screen(), screen().matches("(?s).*\\n *744\\s.*"));
    }

    /** The text of the message on the screen, null when there is none. */
    private String message(long ms) {
        for (long end = SystemClock.uptimeMillis() + ms; ; SystemClock.sleep(200)) {
            AccessibilityNodeInfo root = instrumentation.getUiAutomation().getRootInActiveWindow();
            if (root != null && !root.findAccessibilityNodeInfosByViewId("android:id/button1").isEmpty()) {
                List<AccessibilityNodeInfo> text = root.findAccessibilityNodeInfosByViewId("android:id/message");
                if (!text.isEmpty()) return String.valueOf(text.get(0).getText());
            }
            if (SystemClock.uptimeMillis() >= end) return null;
        }
    }

    private void ok() {
        AccessibilityNodeInfo root = instrumentation.getUiAutomation().getRootInActiveWindow();
        assertTrue("OK", root.findAccessibilityNodeInfosByViewId("android:id/button1").get(0).performAction(AccessibilityNodeInfo.ACTION_CLICK));
        SystemClock.sleep(1000);
    }

    /** Pastes the text until its lines are in, or a message says why not. */
    private String pasteText(String text) throws Exception {
        clipboard(text);
        ui(() -> { activity.sendMenuItemCommand(20); return null; });
        long begin = SystemClock.uptimeMillis();
        while (ui(LoadGuard::running) && SystemClock.uptimeMillis() < begin + 300000) SystemClock.sleep(100);
        android.util.Log.i("TestResult", "71B paste of " + text.length() + " characters: " + (SystemClock.uptimeMillis() - begin) + " ms");
        String told = message(1500);
        if (told != null) {
            android.util.Log.i("TestResult", "71B paste told: " + told);
            ok();
        }
        return told;
    }

    private void command(String text, String... shows) throws Exception {
        line(text);
        type("\n");
        boolean all = false;
        for (int i = 0; i < 100 && !all; i++) {
            SystemClock.sleep(100);
            String after = screen().substring(screen().lastIndexOf(">" + text) + 1);
            all = true;
            for (String show : shows) all &= after.contains(show);
        }
        assertTrue(text + " shows " + java.util.Arrays.toString(shows) + "; screen:\n" + screen(), all);
        clear();
    }

    private void newProgram() throws Exception {
        line("PURGE");
        type("\n");
        SystemClock.sleep(1500);
        clear();
    }

    @Test public void aNewCalculatorHasTheDate() throws Exception {
        open();
        String before = new java.text.SimpleDateFormat("yy/MM/dd", java.util.Locale.ROOT).format(new java.util.Date());
        line("DATE$");
        type("\n");
        SystemClock.sleep(2000);
        shot("0-date");
        String now = new java.text.SimpleDateFormat("yy/MM/dd", java.util.Locale.ROOT).format(new java.util.Date());
        assertTrue("the date of the phone, " + now + "; screen:\n" + screen(), screen().contains("\n" + now) || screen().contains("\n" + before));
        clear();
    }

    private void saveDuring(String command, String end, int seconds) throws Exception {
        java.io.File saved = new java.io.File(activity.getCacheDir(), "wait.e71");
        line(command);
        type("\n");
        long start = SystemClock.uptimeMillis();
        int saves = 0;
        boolean ended = false;
        while (!ended && SystemClock.uptimeMillis() - start < 60000) {
            // the calculator is left alone for the last part: a save must not hide that it stands still
            if (SystemClock.uptimeMillis() - start < (seconds - 1) * 1000L) {
                assertTrue("saved", ui(() -> NativeLib.keepState(saved.getPath())));
                saves++;
            }
            SystemClock.sleep(170);
            ended = screen().matches("(?s).*\\n *" + end + "\\s.*");
        }
        long took = SystemClock.uptimeMillis() - start;
        assertTrue(saved.delete());
        android.util.Log.i("TestResult", "71B " + command + ": " + took + " ms with " + saves + " saves");
        assertTrue(command + " ended; screen:\n" + screen(), ended);
        assertTrue(command + " took " + took + " ms", took > (seconds - 1) * 1000L);
        clear();
    }

    /** The end of a WAIT is a time of the calculator's clock: a save in between leaves both alone. */
    @Test public void aWaitEndsThoughTheCalculatorIsSaved() throws Exception {
        open();
        saveDuring("WAIT 6 @ DISP 735", "735", 6);
        newProgram();
        line("10 FOR I=1 TO 12 @ WAIT .5 @ NEXT I @ DISP 731");
        type("\n");
        SystemClock.sleep(1500);
        saveDuring("RUN", "731", 6);
    }

    /** Android makes the screen anew, as after a change of the language: the calculator is closed and opened again. */
    @Test public void aWaitEndsThoughTheCalculatorIsOpenedAgain() throws Exception {
        open();
        line("WAIT 9 @ DISP 736");
        type("\n");
        SystemClock.sleep(1500);
        Instrumentation.ActivityMonitor started = instrumentation.addMonitor(MainActivity.class.getName(), null, false);
        ui(() -> { activity.recreate(); return null; });
        activity = (MainActivity) instrumentation.waitForMonitorWithTimeout(started, 60000);
        assertNotNull("the app is open again", activity);
        for (int i = 0; i < 400 && !screen().matches("(?s).*\\n *736\\s.*"); i++) SystemClock.sleep(100);
        assertTrue("the command ended; screen:\n" + screen(), screen().matches("(?s).*\\n *736\\s.*"));
    }

    @Test public void severalLinesGoInOneByOneAndWhatDoesNotIsTold() throws Exception {
        open();
        String three = "10 DISP \"HELLO\"\r\n20 DISP 6*7\r\n30 END\r\n";
        for (String end : new String[]{"\r\n", "\n", "\r"}) {
            newProgram();
            assertNull("three lines", pasteText(three.replace("\r\n", end)));
            command("LIST", "10 DISP \"HELLO\"", "20 DISP 6*7", "30 END");
            command("RUN", "HELLO", "42");
        }
        shot("6-three");

        newProgram();
        StringBuilder hundred = new StringBuilder("1 A=0\r\n");
        for (int n = 10; n <= 980; n += 10) hundred.append(n).append(" A=A+1\r\n");
        assertNull("100 lines", pasteText(hundred.append("990 DISP A\r\n").toString()));
        command("RUN", "98");
        shot("7-hundred");

        newProgram();
        StringBuilder x = new StringBuilder();
        while (x.length() < 90) x.append('X');
        String told = pasteText("10 A=1\r\n20 DISP \"" + x + "\"\r\n30 B=2\r\n");
        assertTrue("too long: " + told, told != null && told.startsWith("Line 2 of the text has ") && told.endsWith("Nothing was pasted."));
        assertEquals("nothing went in", ">", last());

        told = pasteText("10 A=1\r\n20 DISP )(\r\n30 DISP A\r\n");
        shot("8-wrong");
        assertTrue("refused: " + told, told != null && told.startsWith("Pasting stopped at line 2 of the text")
                && told.endsWith("The lines after it were not typed."));
        clear();
        command("LIST", "10 A=1");
        assertFalse("line 30 was not typed; screen:\n" + screen(), screen().contains("30 DISP A"));

        // a character that the HP-71B does not have is named, whole, and nothing goes in
        clear();
        told = pasteText("10 A=1\r\n20 DISP \u201cHELLO\u201d\r\n");
        assertEquals("Line 2 of the text has a character that the HP-71B does not take: \"\u201c\" (U+201C). Nothing was pasted.", told);
        assertEquals("The text has a character that the HP-71B does not take: \"\u0131\" (U+0131). Nothing was pasted.", pasteText("DISP \u0131"));
        assertEquals("The text has a character that the HP-71B does not take: \"\u00e9\" (U+00E9). Nothing was pasted.", pasteText("DISP '\u00e9'"));
        assertEquals("The text has a character that the HP-71B does not take: \"\ud83d\ude00\" (U+1F600). Nothing was pasted.", pasteText("DISP '\ud83d\ude00'"));
        assertEquals("nothing went in", ">", last());
        assertNull("a tab and a no-break space are blanks", pasteText("DISP\t6*7,\u00a08"));
        assertEquals(">DISP 6*7, 8", last());

        // the first line works for longer than Paste waits: told as busy, the second is not typed
        clear();
        x.setLength(66);
        told = pasteText("WAIT 20 @ DISP \"" + x.toString().replace('X', 'W') + "\"\r\nDISP 1\r\n");
        shot("9-slow");
        assertEquals("Pasting stopped at line 1 of the text: the HP-71B is still busy with it. The lines after it were not typed.", told);
        for (int i = 0; i < 200 && !screen().contains("\n" + x.toString().replace('X', 'W')); i++) SystemClock.sleep(100);
        assertTrue("the line that ran has gone on to its end; screen:\n" + screen(), screen().contains("\n" + x.toString().replace('X', 'W')));
        assertFalse("DISP 1 was not typed; screen:\n" + screen(), screen().contains("DISP 1"));

        // a command with output between the lines: the output stands there without the prompt, so it stops and says so
        clear();
        // DISP reserves a space for the sign of a positive number. The message quotes the display.
        told = pasteText("DISP 5\r\n10 A=1\r\n");
        assertEquals("Pasting stopped at line 1 of the text: the HP-71B shows \" 5\". The lines after it were not typed.", told);
        assertFalse("line 10 was not typed; screen:\n" + screen(), screen().endsWith("10 A=1"));

        // one line, with and without its end: the END LINE is the user's
        for (String one : new String[]{"DISP 6*7", "DISP 6*7\r\n"}) {
            clear();
            assertNull("one line", pasteText(one));
            assertEquals("in the command line", ">DISP 6*7", last());
        }
        assertNotNull("several lines into a begun line are told", pasteText(three));
        assertEquals("and the line is as it was", ">DISP 6*7", last());
        clear();
    }

    /** Simulate the time between the loader showing progress and finishing its current line. */
    @Test public void cancelKeepsKeysAwayUntilTheLoaderStops() throws Exception {
        open();
        ui(() -> { activity.showLoadProgress("Line 1"); return null; });
        try {
            AccessibilityNodeInfo cancel = null;
            long end = SystemClock.uptimeMillis() + 15000;
            while (cancel == null && SystemClock.uptimeMillis() < end) {
                SystemClock.sleep(100);
                cancel = cancelButton();
            }
            assertNotNull("Cancel is available", cancel);
            assertTrue("Cancel", cancel.performAction(AccessibilityNodeInfo.ACTION_CLICK));
            SystemClock.sleep(1000);
            cancel = cancelButton();
            assertNotNull("the progress dialog stays until the current line finishes", cancel);
            assertFalse("Cancel works only once", cancel.isEnabled());
            shot("10-cancel");
        } finally {
            ui(() -> { activity.hideLoadProgress(); return null; });
        }
        SystemClock.sleep(1000);
        assertNull("the dialog closes when the loader stops", cancelButton());
    }

    private AccessibilityNodeInfo cancelButton() {
        AccessibilityNodeInfo root = instrumentation.getUiAutomation().getRootInActiveWindow();
        List<AccessibilityNodeInfo> found = root == null ? null : root.findAccessibilityNodeInfosByViewId("android:id/button2");
        return found == null || found.isEmpty() ? null : found.get(0);
    }
}
