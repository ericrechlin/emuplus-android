// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.calculator;

import android.app.Instrumentation;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Intent;
import android.os.SystemClock;
import android.view.accessibility.AccessibilityNodeInfo;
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
        TypedKeys.press(activity, 150, 1500, 117);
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
        TypedKeys.press(activity, 160, 750, '1', 13, '2', 13, '3', 13);
        assertEquals("3", top());
        shot("three");
    }

    private void checkStack() throws Exception {
        for (String value : new String[]{"3", "2", "1"}) {
            assertEquals(value, top());
            touch(904, 1548);
            shot("drop-" + value);
        }
    }

    private void touch(int x, int y) throws Exception {
        android.graphics.Bitmap face = ui(() -> TypedKeys.view(activity).getBitmap());
        TypedKeys.touch(activity, x * face.getWidth() / 1045, y * face.getHeight() / 2326, 160, 1200);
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

}
