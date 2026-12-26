// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertTrue;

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
        ui(() -> NativeLib.keyTap(0x1B, false));       // ON, ATTN
        SystemClock.sleep(800);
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

    @Test public void aRunningCommandGoesOnAndAtTheCursorTheTextIsThere() throws Exception {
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
        android.util.Log.i("TestResult", "71B paste while a command runs: the screen stood still for " + busy + " ms at most");
        assertFalse("nothing was pasted; screen:\n" + screen(), screen().contains(">111+222\n111+222"));
        assertFalse("the command still runs after the paste; screen:\n" + screen(), screen().matches("(?s).*\\n *777\\s.*"));
        for (int i = 0; i < 300 && !screen().matches("(?s).*\\n *777\\s.*"); i++) SystemClock.sleep(100);
        shot("3-after");
        assertTrue("the command was not broken off; screen:\n" + screen(), screen().matches("(?s).*\\n *777\\s.*"));
        assertTrue("the app answered while Paste waited: " + busy + " ms", busy < 700);

        // and then it can be pasted
        clear();
        paste();
        assertEquals("pasted after the command", ">111+222", last());
        shot("4-line");

        // another calculator is opened before the wait has ended: the text was not for it
        clear();
        assertTrue("a new calculator", ui(() -> {
            activity.sendMenuItemCommand(20);
            return NativeLib.onFileNew("real71b-terminal.kml", null);
        }) != 0);
        SystemClock.sleep(8000);
        shot("5-another");
        assertFalse("nothing was pasted into the new calculator; screen:\n" + screen(), screen().contains("111+222"));
    }
}
