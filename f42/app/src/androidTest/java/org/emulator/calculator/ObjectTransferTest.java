// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.calculator;

import static org.junit.Assert.*;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.content.IntentFilter;
import android.net.Uri;
import android.os.SystemClock;
import android.view.accessibility.AccessibilityNodeInfo;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.emulator.forty.two.MainActivity;
import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.lang.reflect.Method;
import java.util.Arrays;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

@RunWith(AndroidJUnit4.class)
public class ObjectTransferTest {
    private final Instrumentation test = InstrumentationRegistry.getInstrumentation();
    private MainActivity activity;
    private Uri program;

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        test.runOnMainSync(task);
        return task.get();
    }

    @Before public void start() throws Exception {
        UnsavedState.discard(test.getTargetContext());
        EmuApplication.getSettings().putString("lastDocument", "");
        Intent launch = new Intent(test.getTargetContext(), MainActivity.class)
                .setAction("org.emuplus.action.NEW_FACE").putExtra("script", "real42s-adaptive.kml")
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        activity = (MainActivity) test.startActivitySync(launch);
        SystemClock.sleep(3000);
        assertEquals('D', NativeLib.getCurrentModel());
        program = Uri.parse("content://" + LocalFileProvider.AUTHORITY + "/program-" + System.nanoTime());
    }

    @After public void close() throws Exception {
        if (activity != null) ui(() -> { activity.finish(); return null; });
    }

    private void answer(int request, Uri file) throws Exception {
        Method result = MainActivity.class.getDeclaredMethod("onActivityResult", int.class, int.class, Intent.class);
        result.setAccessible(true);
        ui(() -> result.invoke(activity, request, Activity.RESULT_OK, new Intent().setData(file)));
    }

    private void load(byte[] raw) throws Exception {
        try (java.io.OutputStream out = activity.getContentResolver().openOutputStream(program, "wt")) {
            out.write(raw);
        }
        answer(MainActivity.INTENT_OBJECT_LOAD, program);
    }

    private boolean[] selectA() throws Exception {
        load(new byte[]{(byte) 0xc0, 0, (byte) 0xf2, 0, 65, 0x11, 0, 0x40, (byte) 0xc0, 0, 13});
        String[] labels = ui(NativeLib::getObjectsToSave);
        assertNotNull(labels);
        int a = Arrays.asList(labels).indexOf("A");
        assertTrue(Arrays.toString(labels), a >= 0);
        boolean[] selection = new boolean[labels.length];
        selection[a] = true;
        return selection;
    }

    @Test public void incompleteCatalogueCannotExportAPrefix() throws Exception {
        boolean[] selection = selectA();
        boolean[] longer = Arrays.copyOf(selection, selection.length + 1);
        longer[selection.length] = true;
        java.io.File file = new java.io.File(activity.getCacheDir(), "incomplete.raw");
        assertEquals(0, (int) ui(() -> NativeLib.onObjectSave(file.getPath(), longer)));
        assertEquals(0, file.length());
    }

    @Test public void selectedProgramSurvivesThePicker() throws Exception {
        boolean[] selection = selectA();
        Uri reference = Uri.parse(program + "-reference");
        assertEquals(1, (int) ui(() -> NativeLib.onObjectSave(reference.toString(), selection)));
        byte[] expected = read(reference);
        assertTrue(expected.length > 5);
        IntentFilter filter = new IntentFilter(Intent.ACTION_CREATE_DOCUMENT);
        filter.addCategory(Intent.CATEGORY_OPENABLE);
        filter.addDataType("*/*");
        Instrumentation.ActivityMonitor picker = test.addMonitor(filter, null, true);
        try {
            ui(() -> {
                java.lang.reflect.Field field = MainActivity.class.getDeclaredField("objectsToSaveItemChecked");
                field.setAccessible(true);
                field.set(activity, selection);
                Method save = MainActivity.class.getDeclaredMethod("SaveObject");
                save.setAccessible(true);
                return save.invoke(activity);
            });
            assertEquals(1, picker.getHits());
        } finally {
            test.removeMonitor(picker);
        }
        Instrumentation.ActivityMonitor monitor = test.addMonitor(MainActivity.class.getName(), null, false);
        try {
            ui(() -> { activity.recreate(); return null; });
            activity = (MainActivity) monitor.waitForActivityWithTimeout(30000);
            assertNotNull(activity);
        } finally {
            test.removeMonitor(monitor);
        }
        Uri target = Uri.parse(program + "-export");
        try (java.io.OutputStream empty = activity.getContentResolver().openOutputStream(target, "wt")) { }
        answer(MainActivity.INTENT_OBJECT_SAVE, target);
        assertArrayEquals(expected, read(target));
    }

    // A running display can keep Espresso waiting for the activity while the dialog has focus.
    private void answerWarning(String message, int button) {
        String label = activity.getString(button);
        long end = SystemClock.uptimeMillis() + 15000;
        while (SystemClock.uptimeMillis() < end) {
            AccessibilityNodeInfo window = test.getUiAutomation().getRootInActiveWindow();
            if (window != null && !window.findAccessibilityNodeInfosByText(message).isEmpty()) {
                for (AccessibilityNodeInfo node : window.findAccessibilityNodeInfosByText(label)) {
                    if (node.isClickable() && label.equalsIgnoreCase(String.valueOf(node.getText()))
                            && node.performAction(AccessibilityNodeInfo.ACTION_CLICK)) {
                        SystemClock.sleep(500);
                        return;
                    }
                }
            }
            SystemClock.sleep(100);
        }
        fail("Missing warning or button " + message + " / " + label);
    }

    @Test public void noLabelWarnsAboutUnknownFormat() throws Exception {
        String[] before = ui(NativeLib::getObjectsToSave);
        assertNotNull(before);
        load(new byte[]{0x11, 0, 0x40, (byte) 0xc0, 0, 13});
        answerWarning("unrecognized", android.R.string.no);
        assertArrayEquals(before, ui(NativeLib::getObjectsToSave));
    }

    @Test public void nonNativeProgramNeedsPermission() throws Exception {
        byte[] raw = {(byte) 0xc0, 0, (byte) 0xf2, 0, 65, 0x11, 0x40, (byte) 0xc0, 0, 13};
        String[] before = ui(NativeLib::getObjectsToSave);
        assertNotNull(before);
        assertFalse(Arrays.asList(before).contains("A"));
        load(raw);
        answerWarning("native HP-42S", android.R.string.no);
        assertArrayEquals("declining left the catalogue alone", before, ui(NativeLib::getObjectsToSave));
        load(raw);
        answerWarning("native HP-42S", android.R.string.yes);
        String[] after = ui(NativeLib::getObjectsToSave);
        assertTrue(Arrays.toString(after), Arrays.asList(after).contains("A"));
    }

    private byte[] read(Uri uri) throws Exception {
        try (java.io.InputStream in = activity.getContentResolver().openInputStream(uri)) {
            java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
            byte[] buffer = new byte[1024];
            for (int n; (n = in.read(buffer)) > 0;) out.write(buffer, 0, n);
            return out.toByteArray();
        }
    }
}
