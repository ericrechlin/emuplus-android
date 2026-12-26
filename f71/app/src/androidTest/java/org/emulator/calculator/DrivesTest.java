// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.calculator;

import static androidx.test.espresso.Espresso.onView;
import static androidx.test.espresso.action.ViewActions.click;
import static androidx.test.espresso.matcher.RootMatchers.isDialog;
import static androidx.test.espresso.matcher.ViewMatchers.withId;
import static androidx.test.espresso.matcher.ViewMatchers.withText;
import static org.hamcrest.Matchers.startsWith;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNotEquals;

import android.os.SystemClock;
import android.view.accessibility.AccessibilityNodeInfo;

import androidx.test.core.app.ActivityScenario;
import androidx.test.platform.app.InstrumentationRegistry;

import com.google.android.material.navigation.NavigationView;
import androidx.test.espresso.contrib.DrawerActions;
import androidx.test.espresso.contrib.NavigationViewActions;
import androidx.test.ext.junit.runners.AndroidJUnit4;

import org.emulator.seventy.one.MainActivity;
import org.emulator.seventy.one.R;
import org.junit.Test;
import org.junit.runner.RunWith;

/** An HP-IL disk image that no drive uses any more can be attached again. */
@RunWith(AndroidJUnit4.class)
public class DrivesTest {
    private static void menu(int item) {
        onView(withId(R.id.drawer_layout)).perform(DrawerActions.open());
        onView(withId(R.id.nav_view)).perform(NavigationViewActions.navigateTo(item));
    }

    private static void tap(String text) {
        onView(withText(startsWith(text))).inRoot(isDialog()).perform(click());
    }

    private static String image() {
        String[] status = LargeScreen.driveStatus(2);
        return "1".equals(status[0]) ? status[2] : "";
    }

    @Test public void exportIncludesLiveSectors() throws Exception {
        try (ActivityScenario<MainActivity> scenario = ActivityScenario.launch(MainActivity.class)) {
            java.io.File dir = androidx.test.platform.app.InstrumentationRegistry.getInstrumentation().getTargetContext().getFilesDir();
            java.io.File disk = new java.io.File(dir, "live-" + System.nanoTime() + ".dat");
            android.net.Uri target = android.net.Uri.parse("content://" + LocalFileProvider.AUTHORITY + "/" + disk.getName());
            scenario.onActivity(activity -> {
                try {
                    org.junit.Assert.assertNull(LargeScreen.createDrive(2, disk.getPath(), 2560, "LIVE"));
                    // The mounted image has sectors not in the backing file, as after a failed journal commit.
                    byte[] live = java.nio.file.Files.readAllBytes(disk.toPath());
                    try (java.io.RandomAccessFile base = new java.io.RandomAccessFile(disk, "rw")) {
                        base.setLength(256);
                    }
                    java.lang.reflect.Method answer = MainActivity.class.getDeclaredMethod("onActivityResult",
                            int.class, int.class, android.content.Intent.class);
                    answer.setAccessible(true);
                    answer.invoke(activity, 25, android.app.Activity.RESULT_OK, new android.content.Intent().setData(target));
                    try (java.io.InputStream in = activity.getContentResolver().openInputStream(target)) {
                        java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
                        byte[] buf = new byte[4096];
                        for (int n; (n = in.read(buf)) > 0;) out.write(buf, 0, n);
                        org.junit.Assert.assertArrayEquals("export must contain every mounted sector", live, out.toByteArray());
                    }
                } catch (Exception e) {
                    throw new AssertionError(e);
                } finally {
                    LargeScreen.detachDrive(2);
                    org.junit.Assert.assertNull("a detached disk cannot be exported", LargeScreen.driveImage(2));
                    disk.delete();
                }
            });
        }
    }

    // The running LCD keeps drawing. Look for the dialog directly without waiting for UI idle.
    private static void chooseReceiveOnly() {
        android.app.Instrumentation test = InstrumentationRegistry.getInstrumentation();
        String label = test.getTargetContext().getString(R.string.doslink_receive_only);
        long end = SystemClock.uptimeMillis() + 15000;
        while (SystemClock.uptimeMillis() < end) {
            AccessibilityNodeInfo window = test.getUiAutomation().getRootInActiveWindow();
            if (window != null) {
                for (AccessibilityNodeInfo item : window.findAccessibilityNodeInfosByText(label)) {
                    if (label.equals(String.valueOf(item.getText())) && item.performAction(AccessibilityNodeInfo.ACTION_CLICK)) {
                        SystemClock.sleep(500);
                        return;
                    }
                }
            }
            SystemClock.sleep(100);
        }
        org.junit.Assert.fail("Could not choose " + label);
    }

    @Test public void receiveOnlyClearsInput() {
        try (ActivityScenario<MainActivity> scenario = ActivityScenario.launch(MainActivity.class)) {
            scenario.onActivity(a -> {
                java.io.File input = new java.io.File(a.getFilesDir(), "input.dat");
                java.io.File output = new java.io.File(a.getFilesDir(), "doslink/chosen.dat");
                output.getParentFile().mkdirs();
                try (java.io.FileOutputStream out = new java.io.FileOutputStream(input)) {
                    out.write(65);
                } catch (java.io.IOException e) {
                    throw new AssertionError(e);
                }
                LargeScreen.doslinkSet(input.getPath(), output.getPath());
                assertEquals(input.getPath(), LargeScreen.doslinkStatus()[0]);
                NavigationView nav = a.findViewById(R.id.nav_view);
                a.onNavigationItemSelected(nav.getMenu().findItem(R.id.nav_doslink));
            });
            chooseReceiveOnly();
            assertEquals("", LargeScreen.doslinkStatus()[0]);
            scenario.recreate();
            scenario.onActivity(a -> {
                assertEquals("", LargeScreen.doslinkStatus()[0]);
                assertEquals(new java.io.File(a.getFilesDir(), "doslink/chosen.dat").getPath(), LargeScreen.doslinkStatus()[1]);
                LargeScreen.doslinkSet("", "");
                LargeScreen.save(a);
            });
        }
    }

    @Test public void anEjectedImageCanBeAttachedAgain() {
        try (ActivityScenario<MainActivity> scenario = ActivityScenario.launch(MainActivity.class)) {
            menu(R.id.nav_hpil_drives);
            tap("HDRIVE2");
            tap("New blank image");
            onView(withId(android.R.id.button1)).inRoot(isDialog()).perform(click());
            String first = image();
            assertNotEquals("", first);
            tap("HDRIVE2");
            tap("Eject");
            assertEquals("", image());
            tap("HDRIVE2");
            tap("Images used before");
            tap(new java.io.File(first).getName());
            assertEquals(first, image());
            tap("HDRIVE2");
            tap("Eject");
            onView(withId(android.R.id.button2)).inRoot(isDialog()).perform(click());
            new java.io.File(first).delete();
        }
    }
}
