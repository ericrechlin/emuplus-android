// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import android.app.Instrumentation;
import android.content.Intent;
import android.os.SystemClock;
import android.system.Os;
import android.util.Log;
import android.view.accessibility.AccessibilityNodeInfo;

import androidx.fragment.app.FragmentActivity;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.File;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.util.List;
import java.util.Map;
import java.util.TreeMap;

import static org.junit.Assert.assertTrue;

/** Each new calculator lets go of the files, sockets and threads of the one before: Android ends an app with too many. */
@RunWith(AndroidJUnit4.class)
public class NewCalculatorTest {
    private static final String TAG = "NewCalculator";
    private static final int FIRST = 4, MORE = 16, ASKED = 10;   // the first ones fill caches

    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();

    /** The open files by what they are, without the numbers in their names. */
    private static Map<String, Integer> openFiles() {
        Map<String, Integer> open = new TreeMap<>();
        File[] list = new File("/proc/self/fd").listFiles();
        if (list != null) for (File f : list) {
            String name;
            try { name = Os.readlink(f.getPath()); } catch (Exception gone) { continue; }
            open.merge(name.replaceAll("[0-9]{2,}", "#"), 1, Integer::sum);
        }
        return open;
    }

    private static int sum(Map<String, Integer> open) {
        int n = 0;
        for (int v : open.values()) n += v;
        return n;
    }

    private static int threads() {
        String[] list = new File("/proc/self/task").list();
        return list == null ? 0 : list.length;
    }

    /** The question whether to save the new calculator, answered with No, as a user does. */
    private void answerNo() {
        long end = SystemClock.uptimeMillis() + 10000;
        while (SystemClock.uptimeMillis() < end) {
            AccessibilityNodeInfo root = instrumentation.getUiAutomation().getRootInActiveWindow();
            if (root != null) for (AccessibilityNodeInfo no : root.findAccessibilityNodeInfosByViewId("android:id/button2"))
                if (no.performAction(AccessibilityNodeInfo.ACTION_CLICK)) return;
            SystemClock.sleep(50);
        }
        throw new AssertionError("the question whether to save the new calculator did not come");
    }

    /** The 48 copies a faceplate and its ROM into a folder of the app before it opens it, as the app's own list does. */
    private static String prepare48(FragmentActivity activity, String kml) throws Exception {
        Class<?> main = activity.getClass();
        Method list = main.getDeclaredMethod("extractKMLScripts");
        list.setAccessible(true);
        list.invoke(activity);
        Field scripts = main.getDeclaredField("kmlScripts");
        scripts.setAccessible(true);
        for (Object item : (List<?>) scripts.get(activity)) {
            Field name = item.getClass().getDeclaredField("filename"), folder = item.getClass().getDeclaredField("folder");
            name.setAccessible(true);
            folder.setAccessible(true);
            if (!kml.equals(name.get(item))) continue;
            Method prepare = main.getDeclaredMethod("prepareSkin", item.getClass());
            prepare.setAccessible(true);
            assertTrue(kml + " is prepared", (Boolean) prepare.invoke(activity, item));
            return (String) folder.get(item);
        }
        throw new AssertionError("no faceplate " + kml);
    }

    private void make(FragmentActivity activity, String kml, boolean ask) throws Exception {
        final Throwable[] error = {null};
        instrumentation.runOnMainSync(() -> {
            try {
                String folder = Family.is48() ? prepare48(activity, kml) : null;
                for (Method m : activity.getClass().getDeclaredMethods()) {
                    Class<?>[] p = m.getParameterTypes();
                    boolean two = Family.is28() && m.getName().equals("createCalculator") && p.length == 2;
                    boolean three = m.getName().equals("newFileFromKML") && p.length == 3 && p[2] == boolean.class;
                    if (!two && !three) continue;
                    m.setAccessible(true);
                    if (two) m.invoke(activity, kml, null); else m.invoke(activity, kml, folder, ask);
                    return;
                }
                throw new NoSuchMethodException("a new calculator");
            } catch (Throwable t) { error[0] = t; }
        });
        if (error[0] != null) throw new AssertionError(error[0]);
        if (ask) answerNo();
        SystemClock.sleep(1200);
        assertTrue("a new calculator is open", NativeLib.isDocumentAvailable());
    }

    @Test public void itLetsGoOfTheOneBefore() throws Exception {
        String[] kmls = Family.is28() ? new String[]{"real28c-adaptive.kml"} : Family.is42() ? new String[]{"real42s-adaptive.kml", "real10b-adaptive.kml"}
                : Family.is48() ? new String[]{"real48gx-adaptive.kml", "real38g-adaptive.kml"} : new String[]{"real71b-adaptive.kml", "real71b-terminal.kml"};
        Intent launch = new Intent().setClassName(instrumentation.getTargetContext().getPackageName(),
                Family.is28() ? "org.emulator.twenty.eight.MainActivity" : Family.is42() ? "org.emulator.forty.two.MainActivity"
                        : Family.is71() ? "org.emulator.seventy.one.MainActivity" : "org.emulator.forty.eight.MainActivity");
        launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        FragmentActivity activity = (FragmentActivity) instrumentation.startActivitySync(launch);
        StringBuilder bad = new StringBuilder();
        try {
            SystemClock.sleep(3000);
            for (int round = 0; round <= kmls.length; round++) {
                final boolean ask = round == kmls.length;   // once more with the question; the 28 asks none
                if (ask && Family.is28()) break;
                final int more = ask ? ASKED : MORE;
                String kml = kmls[ask ? 0 : round];
                for (int i = 0; i < FIRST; i++) make(activity, kml, ask);
                Map<String, Integer> before = openFiles();
                int threadsBefore = threads();
                for (int i = 0; i < more; i++) make(activity, kml, ask);
                Map<String, Integer> after = openFiles();
                int threadsAfter = threads();
                Log.i(TAG, kml + (ask ? ", asked and answered No" : "") + ", " + more + " more: " + sum(before) + " files open, then " + sum(after) + "; threads " + threadsBefore + ", then " + threadsAfter);
                for (Map.Entry<String, Integer> e : after.entrySet()) {
                    Integer old = before.get(e.getKey());
                    int grown = e.getValue() - (old == null ? 0 : old);
                    if (grown != 0) Log.i(TAG, "  " + grown + " more: " + e.getKey());
                }
                if (sum(after) - sum(before) >= more / 2)
                    bad.append(kml).append(": ").append(sum(after) - sum(before)).append(" more files open after ").append(more).append(" new calculators; ");
                if (threadsAfter - threadsBefore >= more / 2)
                    bad.append(kml).append(": ").append(threadsAfter - threadsBefore).append(" more threads; ");
            }
        } finally {
            instrumentation.runOnMainSync(() -> {
                NativeLib.onFileClose();   // or the next test would begin with the last one of these
                activity.finish();
            });
        }
        assertTrue(bad.toString(), bad.length() == 0);
    }
}
