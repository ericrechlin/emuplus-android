// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.calculator;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import android.accessibilityservice.AccessibilityServiceInfo;
import android.app.Instrumentation;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.os.SystemClock;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.accessibility.AccessibilityWindowInfo;

import androidx.test.core.app.ActivityScenario;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.emulator.seventy.one.MainActivity;
import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.File;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/** A disk image with a file that was cut off is repaired when a calculator is opened; the user is told once, also of one that is refused. */
@RunWith(AndroidJUnit4.class)
public class DriveNewsTest {
    private static final int SECTOR = 256, MEDIUM = 512, DATA = 6, SHORT = 40, END = DATA + 30 + 300;
    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();
    private final Context context = instrumentation.getTargetContext();
    private ActivityScenario<MainActivity> scenario;
    private File folder;

    // ---- images: a disk of 512 sectors with three whole files, 40 sectors of it in the image
    private static byte[] disk() {
        byte[] disk = new byte[SHORT * SECTOR];
        Arrays.fill(disk, (byte) 0xFF);
        Arrays.fill(disk, 0, 2 * SECTOR, (byte) 0);
        ByteBuffer b = ByteBuffer.wrap(disk);
        b.putShort(0, (short) 0x8000);
        b.position(2);
        b.put("TEST  ".getBytes(StandardCharsets.US_ASCII));
        b.putInt(8, 2).putShort(12, (short) 0x1000).putInt(16, DATA - 2).putShort(20, (short) 1);
        b.putInt(24, 1).putInt(28, 1).putInt(32, MEDIUM);
        entry(disk, 0, "ONE", DATA, 10);
        entry(disk, 1, "TWO", DATA + 10, 10);
        entry(disk, 2, "THREE", DATA + 20, 10);
        for (int i = DATA * SECTOR; i < disk.length; i++) disk[i] = (byte) (i * 7 + (i >> 8));
        return disk;
    }

    private static void entry(byte[] disk, int index, String name, int start, int blocks) {
        ByteBuffer b = ByteBuffer.wrap(disk, 2 * SECTOR + index * 32, 32).slice();
        b.put(new byte[32]);
        for (int i = 0; i < 10; i++) b.put(i, (byte) (i < name.length() ? name.charAt(i) : ' '));
        b.putShort(10, (short) 0xE0F0).putInt(12, start).putInt(16, blocks);
    }

    private static byte[] cut() {
        byte[] disk = disk();
        entry(disk, 3, "BIG", DATA + 30, 300);
        return disk;
    }

    private static byte[] cutTwice() {
        byte[] disk = cut();
        entry(disk, 3, "BIG", DATA + 30, 20);
        entry(disk, 4, "BIG2", DATA + 50, 300);
        return disk;
    }

    private static String cutText(String image) {
        return "BIG on disk image " + image + " was not completely written. The missing part is blank; the other files are unchanged.";
    }

    private static String refusedText(String image) {
        return "Disk image " + image + " could not be opened: more than one file on it is incomplete. The file is kept as it is.";
    }

    private static byte[] mended(byte[] cut) {
        byte[] whole = Arrays.copyOf(cut, END * SECTOR);
        Arrays.fill(whole, cut.length, whole.length, (byte) 0xFF);
        return whole;
    }

    // ---- the app
    private File put(int drive, String name, byte[] bytes) throws Exception {
        File image = new File(folder, name);
        Files.write(image.toPath(), bytes);
        context.getSharedPreferences("large_screen", Context.MODE_PRIVATE).edit()
                .putString("HPILDrives.Drive" + drive, image.getPath()).commit();
        return image;
    }

    /** With the large screen the calculator has the HP-IL interface, and only with it the drives. */
    private void open() {
        open("real71b-terminal.kml");
    }

    private void open(String script) {
        scenario = ActivityScenario.launch(new Intent("org.emuplus.action.NEW_FACE").putExtra("script", script)
                .setClassName(context.getPackageName(), MainActivity.class.getName()));
        for (int i = 0; i < 300 && !NativeLib.isDocumentAvailable(); i++) SystemClock.sleep(100);
        assertTrue("a calculator is open", NativeLib.isDocumentAvailable());
        instrumentation.waitForIdleSync();
    }

    private void close() {
        if (scenario != null) scenario.close();
        scenario = null;
        instrumentation.runOnMainSync(() -> {
            for (int drive = 1; drive <= 2; drive++) {
                LargeScreen.detachDrive(drive);
                LargeScreen.putSetting("HPILDrives", "Drive" + drive, "");
            }
        });
        UnsavedState.discard(context);
        EmuApplication.getSettings().putString("lastDocument", "");
    }

    /** What stands in the windows of the app; with a text, a click on it. */
    private List<String> texts(String click) {
        List<String> texts = new ArrayList<>();
        for (AccessibilityWindowInfo window : instrumentation.getUiAutomation().getWindows())
            collect(window.getRoot(), click, texts);
        return texts;
    }

    private void collect(AccessibilityNodeInfo node, String click, List<String> texts) {
        if (node == null || !context.getPackageName().contentEquals(String.valueOf(node.getPackageName()))) return;
        if (node.getText() != null) {
            texts.add(node.getText().toString());
            if (node.getText().toString().equals(click)) node.performAction(AccessibilityNodeInfo.ACTION_CLICK);
        }
        for (int i = 0; i < node.getChildCount(); i++) collect(node.getChild(i), click, texts);
    }

    private void told(String text) {
        for (int i = 0; i < 80 && !texts(null).contains(text); i++) SystemClock.sleep(250);
        assertTrue("not told: " + text + " but " + texts(null), texts(null).contains(text));
    }

    /** OK, and the message that was there is gone. */
    private void ok() {
        List<String> before = texts(context.getString(android.R.string.ok));
        for (int i = 0; i < 40 && texts(null).equals(before); i++) SystemClock.sleep(250);
        assertFalse("still there: " + before, texts(null).equals(before));
    }

    /** No message about a disk: the window of the calculator gets the focus, on a slow phone late, and keeps it. */
    private void nothingTold() {
        for (int i = 0; i < 120 && !focused(); i++) SystemClock.sleep(250);
        for (int i = 0; i < 12; i++) {
            assertTrue("a dialog over the calculator: " + texts(null), focused());
            SystemClock.sleep(250);
        }
    }

    private boolean focused() {
        boolean[] focus = new boolean[1];
        scenario.onActivity(a -> focus[0] = a.hasWindowFocus());
        return focus[0];
    }

    private static boolean attached(int drive) {
        return "1".equals(LargeScreen.driveStatus(drive)[0]);
    }

    @Before public void prepare() {
        AccessibilityServiceInfo info = instrumentation.getUiAutomation().getServiceInfo();
        info.flags |= AccessibilityServiceInfo.FLAG_RETRIEVE_INTERACTIVE_WINDOWS;
        instrumentation.getUiAutomation().setServiceInfo(info);
        folder = new File(context.getFilesDir(), "drive-news-test");
        folder.mkdirs();
        for (File old : folder.listFiles()) old.delete();
        forget();
        UnsavedState.discard(context);
        EmuApplication.getSettings().putString("lastDocument", "");
    }

    private void forget() {
        context.getSharedPreferences("large_screen", Context.MODE_PRIVATE).edit().remove("HPILDrives.Drive1").remove("HPILDrives.Drive2")
                .remove("DriveRefused1").remove("DriveRefused2").commit();
    }

    @After public void finish() {
        close();
        for (File old : folder.listFiles()) old.delete();
        folder.delete();
        forget();
    }

    /** The large screen turns the drives on by itself, with images that nobody has made yet. */
    @Test public void aNewUserOfTheLargeScreenIsToldNothing() {
        for (int start = 0; start < 2; start++) {
            // what the core reads for a drive that nobody has set; an earlier test, or the start before, has emptied both
            instrumentation.runOnMainSync(() -> {
                for (int drive = 1; drive <= 2; drive++) LargeScreen.putSetting("HPILDrives", "Drive" + drive, "?");
            });
            open("real71b-terminal.kml");
            nothingTold();
            for (int drive = 1; drive <= 2; drive++) {
                String image = LargeScreen.getSetting("HPILDrives", "Drive" + drive);
                assertTrue("the drive has its image: " + image, image.endsWith("HDRIVE" + drive + ".DAT"));
                assertFalse("no such image", new File(image).exists());
                assertNull("nothing was refused", LargeScreen.getRefusal(context, drive));
            }
            close();                        // the calculator too: with one open the app would ask whether to save it
        }
    }

    @Test public void aWholeImageKeepsItsBytes() throws Exception {
        File image = put(1, "whole.dat", disk());
        open();
        assertTrue(attached(1));
        nothingTold();
        close();
        assertArrayEquals(disk(), Files.readAllBytes(image.toPath()));
    }

    @Test public void aCutFileIsMendedAndToldOnce() throws Exception {
        File image = put(1, "cut.dat", cut());
        open();
        assertTrue("the disk can be used", attached(1));
        told(cutText("cut.dat"));
        ok();
        nothingTold();
        close();
        assertArrayEquals(mended(cut()), Files.readAllBytes(image.toPath()));
        put(1, "cut.dat", mended(cut()));
        open();
        assertTrue(attached(1));
        nothingTold();
    }

    @Test public void theMessageOutlivesATurnAndANewActivity() throws Exception {
        put(1, "turn.dat", cut());
        open();
        told(cutText("turn.dat"));
        scenario.onActivity(a -> a.setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_LANDSCAPE));
        SystemClock.sleep(3000);
        told(cutText("turn.dat"));
        scenario.onActivity(a -> a.setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED));
        SystemClock.sleep(3000);
        scenario.recreate();
        for (int i = 0; i < 300 && !NativeLib.isDocumentAvailable(); i++) SystemClock.sleep(100);
        instrumentation.waitForIdleSync();
        told(cutText("turn.dat"));
        ok();
        nothingTold();
    }

    @Test public void bothDrivesAreToldOneAfterTheOther() throws Exception {
        put(1, "first.dat", cut());
        File second = put(2, "second.dat", cutTwice());
        open();
        told(cutText("first.dat"));
        assertNull("not yet seen", LargeScreen.getRefusal(context, 2));
        ok();
        told(refusedText("second.dat"));
        ok();
        nothingTold();
        assertTrue(attached(1));
        assertFalse(attached(2));
        assertArrayEquals(cutTwice(), Files.readAllBytes(second.toPath()));
    }

    @Test public void aRefusedDiskIsToldOnceAndAgainAfterAGoodOne() throws Exception {
        File image = put(1, "bad.dat", cutTwice());
        open();
        told(refusedText("bad.dat"));
        ok();
        assertEquals(refusedText("bad.dat"), LargeScreen.getRefusal(context, 1));
        close();

        // what the core remembers lasts as long as the program: a disk attached and taken away behind the app clears it
        put(1, "bad.dat", cutTwice());
        File good = new File(folder, "good.dat");
        Files.write(good.toPath(), disk());
        instrumentation.runOnMainSync(() -> {
            assertNull(LargeScreen.mountDrive(1, good.getPath(), false));
            LargeScreen.detachDrive(1);
        });
        open();
        assertFalse(attached(1));
        nothingTold();
        close();
        assertArrayEquals(cutTwice(), Files.readAllBytes(image.toPath()));

        put(1, "good.dat", disk());
        open();
        assertTrue(attached(1));
        nothingTold();
        assertNull("a good disk in the drive: forgotten", LargeScreen.getRefusal(context, 1));
        close();
        put(1, "bad.dat", cutTwice());
        open();
        told(refusedText("bad.dat"));
        ok();
    }

    @Test public void aCalculatorWithoutTheInterfaceLeavesTheImageAlone() throws Exception {
        put(1, "start.dat", cut());
        open("real71b-adaptive.kml");
        nothingTold();
        assertFalse(attached(1));
        assertEquals("nothing was touched", SHORT * SECTOR, new File(folder, "start.dat").length());
        close();
        put(1, "start.dat", cut());
        open();
        told(cutText("start.dat"));
        ok();
        nothingTold();
    }
}
