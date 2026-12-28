// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.calculator;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertTrue;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Intent;
import android.os.SystemClock;
import android.util.Log;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.After;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.DataInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.util.Random;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/** The calculator is saved again and again while it works: nothing on its stack is lost, and it does not stop. Not for the HP-71B (PasteTest). */
@RunWith(AndroidJUnit4.class)
public class SaveInUseTest {
    private static final String TAG = "TestResult";
    private final Instrumentation test = InstrumentationRegistry.getInstrumentation();
    private final Random random = new Random(1);
    private Activity activity;
    private File saved;
    private int asleep, working, refused;
    private boolean waitForStart = true;
    private volatile boolean loops;
    private volatile int spin;

    private <T> T ui(Callable<T> work) throws Exception {
        FutureTask<T> task = new FutureTask<>(work);
        test.runOnMainSync(task);
        return task.get();
    }

    @After public void close() throws Exception {
        loops = false;
        if (activity == null) return;
        ui(() -> { activity.finish(); return null; });
        for (int i = 0; i < 150 && !activity.isDestroyed(); i++) SystemClock.sleep(100);
        assertTrue(activity.isDestroyed());
        UnsavedState.discard(test.getTargetContext());
        EmuApplication.getSettings().putString("lastDocument", "");
        assertTrue(saved == null || !saved.exists() || saved.delete());
    }

    private void open(String model) throws Exception {
        UnsavedState.discard(test.getTargetContext());
        String family = Family.is28() ? "twenty.eight" : Family.is42() ? "forty.two" : "forty.eight";
        activity = test.startActivitySync(new Intent("org.emuplus.action.NEW_FACE").putExtra("script", "real" + model + "-adaptive.kml")
                .setClassName(test.getTargetContext().getPackageName(), "org.emulator." + family + ".MainActivity")
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
        for (int i = 0; i < 300 && !ui(NativeLib::isDocumentAvailable); i++) SystemClock.sleep(100);
        saved = new File(activity.getFilesDir(), "in-use.state");
        if (!waitForStart) return;
        SystemClock.sleep(4000);
        if (Family.is48()) TypedKeys.press(activity, 150, 1500, 117);   // "Try To Recover Memory?": NO
    }

    private void save() throws Exception {
        assertTrue("saved", ui(() -> NativeLib.keepState(saved.getAbsolutePath())));
        if (!Family.is48()) return;
        byte[] head = new byte[8192];
        try (DataInputStream in = new DataInputStream(new FileInputStream(saved))) {
            in.readFully(head);
        }
        java.nio.ByteBuffer state = java.nio.ByteBuffer.wrap(head).order(java.nio.ByteOrder.LITTLE_ENDIAN);
        if (state.getInt(24 + state.getInt(16) + 240) == 0) working++; else asleep++;     // Shutdn of the CHIPSET
    }

    private void paste(String text) throws Exception {
        ui(() -> {
            StackPaste.paste(activity, text);
            return null;
        });
        for (int i = 0; i < 600 && ui(StackPaste::isWaiting); i++) SystemClock.sleep(20);
    }

    private String copyOnce() throws Exception {
        ClipboardManager clipboard = activity.getSystemService(ClipboardManager.class);
        return ui(() -> {
            clipboard.setPrimaryClip(ClipData.newPlainText("", "no copy"));
            NativeLib.onStackCopy();
            return clipboard.getPrimaryClip().getItemAt(0).getText().toString().trim();
        });
    }

    /** Copy Stack gives up when the calculator works for more than 1.5 s, or when its stack is empty. Only the first one passes. */
    private String copy() throws Exception {
        String level = copyOnce();
        if (!level.equals("no copy")) return level;
        TestDisplay.save(activity, "no-copy-" + ++refused, test.getUiAutomation().takeScreenshot());
        int again = 0;
        for (; again < 20 && level.equals("no copy"); again++) {
            SystemClock.sleep(1000);
            level = copyOnce();
        }
        TestDisplay.save(activity, "no-copy-" + refused + "-then", test.getUiAutomation().takeScreenshot());
        Log.i(TAG, "no copy " + refused + ": after " + again + " more tries " + level);
        return level;
    }

    private void drop() throws Exception {
        if (Family.is48()) {
            TypedKeys.press(activity, 130, 900, 8);
            return;
        }
        android.graphics.Bitmap face = ui(() -> TypedKeys.view(activity).getBitmap());
        TypedKeys.touch(activity, 1336 * face.getWidth() / 1552, 810 * face.getHeight() / 1288, 130, 900);
    }

    /** A paste, a save at some moment of it, and the next paste: all of them are on the stack. */
    private void pastes(String model) throws Exception {
        open(model);
        for (int round = 0; round < 5; round++) {
            for (int i = 1; i <= 12; i++) {
                paste(String.valueOf(100 * round + i));
                SystemClock.sleep(random.nextInt(60));
                save();
            }
            SystemClock.sleep(1000);
            for (int i = 12; i > 0; i--) {
                String level = copy();
                for (int again = 0; again < 3 && level.equals(String.valueOf(100 * round + i + 1)); again++) {   // a slow computer: the last drop was not seen
                    drop();
                    level = copy();
                }
                assertEquals("round " + round, String.valueOf(100 * round + i), level);
                drop();
            }
        }
        Log.i(TAG, model + ": 60 pastes with a save after each; saved asleep " + asleep + ", working " + working);
    }

    /** The calculator has rested for a second; false: not within two minutes. */
    private boolean rests() throws Exception {
        long end = SystemClock.uptimeMillis() + 120000, since = 0;
        while (SystemClock.uptimeMillis() < end) {
            if (!ui(NativeLib::isResting)) since = 0;
            else if (since == 0) since = SystemClock.uptimeMillis();
            else if (SystemClock.uptimeMillis() - since > 1000) return true;
            SystemClock.sleep(50);
        }
        return false;
    }

    private static String model() { return Family.is28() ? "28c" : Family.is42() ? "28s" : "48gx"; }

    /** Is it on the stack, or was the user told that it is not? */
    private boolean arrives(String text) throws Exception {
        int before = ui(StackPaste::refused);
        long start = SystemClock.uptimeMillis();
        paste(text);
        boolean told = ui(StackPaste::refused) != before;
        Log.i(TAG, "paste " + text.substring(0, Math.min(20, text.length())) + (told ? " refused with the message" : " made") + " after " + (SystemClock.uptimeMillis() - start) + " ms");
        assertTrue("no paste waits on", !ui(StackPaste::isWaiting));
        return !told;
    }

    private void onTheStack(java.util.List<String> expected) throws Exception {
        for (int i = expected.size() - 1; i >= -1; i--) {
            String wanted = i < 0 ? "no copy" : expected.get(i), above = i + 1 < expected.size() ? expected.get(i + 1) : null, level = null;
            // a slow phone: the last drop was not seen, or not yet
            for (int again = 0; again < 6; again++) {
                assertTrue("the calculator rests", rests());
                level = copyOnce();
                if (!level.equals(above) || level.equals(wanted)) break;
                drop();
            }
            assertEquals("of " + expected, wanted, level);
            if (i >= 0) drop();
        }
    }

    /** Other work for every processor of the phone, from now to the end of the test. */
    private void busy() {
        loops = true;
        for (int i = Runtime.getRuntime().availableProcessors() + 2; i > 0; i--) new Thread(() -> { while (loops) spin++; }).start();
    }

    /** With other work on all processors of the phone: a paste arrives, or the user is told. */
    @Test public void pastesOnABusyPhone() throws Exception {
        busy();
        open(model());
        assertTrue("the calculator has started", rests());
        if (Family.is48()) {        // the key of open() can have come too early
            TypedKeys.press(activity, 150, 1500, 117);
            assertTrue("the question is answered", rests());
        }
        java.util.List<String> made = new java.util.ArrayList<>();
        for (int i = 1; i <= 12; i++) if (arrives(String.valueOf(i))) made.add(String.valueOf(i));
        TestDisplay.save(activity, "busy-phone", test.getUiAutomation().takeScreenshot());
        onTheStack(made);
        assertTrue("most pastes arrive: " + made, made.size() >= 10);
    }

    /** At once after the start, when the display can still be blank. */
    @Test public void pasteWhileItStarts() throws Exception {
        busy();
        waitForStart = false;
        open(model());
        boolean made = arrives("77");
        TestDisplay.save(activity, "starting", test.getUiAutomation().takeScreenshot());
        assertTrue("the calculator has started", rests());
        if (Family.is48()) {
            assertTrue("the user is told at the question Try To Recover Memory?", !made && !arrives("78"));
            TypedKeys.press(activity, 150, 1500, 117);
            assertTrue("the question is answered", rests());
        }
        TestDisplay.save(activity, "started", test.getUiAutomation().takeScreenshot());
        onTheStack(made ? java.util.Collections.singletonList("77") : java.util.Collections.emptyList());
    }

    /** Nothing is said after a paste that arrives, whatever the calculator shows or does. */
    @Test public void noMessageAfterAPaste() throws Exception {
        for (String model : Family.is28() ? new String[]{"28c"} : Family.is42() ? new String[]{"42s", "28s"} : new String[]{"48gx", "48sx"}) {
            open(model);
            assertTrue("the calculator has started", rests());
            // the HP-42S has four levels, all of them in use at the end; the same number is in X each time
            for (int i = 0; i < 6; i++) {
                assertTrue(model + ": the same number, " + i, arrives("77"));
                assertEquals("77", copy());
            }
            TypedKeys.press(activity, 150, 800, '1', '2');
            assertTrue(model + ": while a number is typed", arrives("77"));
            TypedKeys.press(activity, 150, 1200, '5', 13);
            assertTrue(model + ": after ENTER", arrives("5"));
            assertEquals("5", copy());
            TypedKeys.press(activity, 150, 1200, 109);      // -, which leaves its arguments for LASTARG and UNDO
            assertTrue(model + ": after an operation", arrives("77"));
            assertEquals("77", copy());
            ui(() -> { activity.finish(); return null; });
            for (int i = 0; i < 150 && !activity.isDestroyed(); i++) SystemClock.sleep(100);
        }
    }

    /** More than the free memory: the user is told, and the stack stays. */
    /** Pasted and dropped again and again: at some paste the memory has to be tidied up first. What is on the stack stays. */
    @Test public void pastesUntilTheMemoryIsTidiedUp() throws Exception {
        org.junit.Assume.assumeFalse(Family.is71());
        open(model());
        assertTrue("the calculator has started", rests());
        assertTrue(arrives("77"));
        assertEquals("77", copy());
        char[] text = new char[Family.is28() ? 300 : 20000];
        java.util.Arrays.fill(text, 'A');
        String string = new String(text);
        for (int i = 0; i < (Family.is28() ? 12 : 16); i++) {
            assertTrue("paste " + i + " is made", arrives(string));
            assertTrue("the calculator rests", rests());
            String level = copy();
            assertTrue("paste " + i + " is on the stack: " + level.length(), level.contains(string));
            drop();
            assertTrue("the calculator rests", rests());
            assertEquals("after paste " + i, "77", copy());
        }
        onTheStack(java.util.Collections.singletonList("77"));
    }

    @Test public void noRoomForAPaste() throws Exception {
        org.junit.Assume.assumeFalse(Family.is71());
        open(model());
        assertTrue("the calculator has started", rests());
        assertTrue(arrives("77"));
        char[] text = new char[300000];
        java.util.Arrays.fill(text, 'A');
        assertTrue("the user is told", !arrives(new String(text)));
        TestDisplay.save(activity, "no-room", test.getUiAutomation().takeScreenshot());
        assertEquals("the stack is as it was", "77", copy());
        onTheStack(java.util.Collections.singletonList("77"));
    }

    @Test public void pastes() throws Exception { pastes(Family.is28() ? "28c" : Family.is42() ? "28s" : "48gx"); }
    @Test public void pastesOnThe48sx() throws Exception { pastes("48sx"); }

    /** A program that reads the clock all the time. A clock that is set while the ROM reads it makes the calculator start anew. */
    @Test public void theClockIsRead() throws Exception {
        open("48gx");
        for (String level : new String[]{"1", "2", "3"}) TypedKeys.press(activity, 130, 450, level.charAt(0), 13);
        android.graphics.Bitmap face = ui(() -> TypedKeys.view(activity).getBitmap());
        TypedKeys.touch(activity, 144 * face.getWidth() / 1045, 1850 * face.getHeight() / 2326, 150, 550);     // alpha, twice
        TypedKeys.press(activity, 130, 480, 109, 118, 118);
        for (char c : "DO TICKS DROP UNTIL KEY END DROP ".toCharArray()) TypedKeys.press(activity, 100, 330, c);
        TypedKeys.press(activity, 130, 520, 118, '5', '7', '9', 13);
        SystemClock.sleep(1000);
        TypedKeys.press(activity, 120, 900, 'O');               // EVAL
        asleep = working = 0;
        for (int i = 0; i < 200; i++) {
            save();
            SystemClock.sleep(5 + random.nextInt(17));
        }
        Log.i(TAG, "200 saves in a loop that reads the clock; asleep " + asleep + ", working " + working);
        assertTrue("the program ran", working > 100);
        TypedKeys.press(activity, 100, 3000, '8');              // ends the loop
        String[] levels = new String[4];
        for (int i = 0; i < 4; i++) {
            levels[i] = copy();
            drop();
        }
        assertArrayEquals(new String[]{"579", "3", "2", "1"}, levels);
    }

    /** The calculator goes to sleep after each key. A save at that very moment must not wait for a key that nobody presses. */
    @Test public void keysAndSaves() throws Exception {
        open(Family.is28() ? "28c" : Family.is42() ? "10b" : "48gx");
        long longest = 0;
        for (int i = 0; i < 400; i++) {
            TypedKeys.press(activity, 20 + random.nextInt(30), random.nextInt(60), '1' + i % 9);
            long start = SystemClock.uptimeMillis();
            save();
            longest = Math.max(longest, SystemClock.uptimeMillis() - start);
        }
        Log.i(TAG, "400 keys with a save after each, the longest took " + longest + " ms");
        assertTrue("a save took " + longest + " ms", longest < 5000);
    }
}
