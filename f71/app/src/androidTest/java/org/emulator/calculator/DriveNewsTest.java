// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.calculator;

import static androidx.test.espresso.Espresso.onView;
import static androidx.test.espresso.action.ViewActions.click;
import static androidx.test.espresso.assertion.ViewAssertions.matches;
import static androidx.test.espresso.matcher.RootMatchers.isDialog;
import static androidx.test.espresso.matcher.ViewMatchers.isDisplayed;
import static androidx.test.espresso.matcher.ViewMatchers.withId;
import static androidx.test.espresso.matcher.ViewMatchers.withText;
import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import android.app.Instrumentation;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.os.SystemClock;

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
import java.util.Arrays;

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

    private void open() {
        scenario = ActivityScenario.launch(new Intent("org.emuplus.action.NEW_FACE").putExtra("script", "real71b.kml")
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

    private static void told(String text) {
        onView(withText(text)).inRoot(isDialog()).check(matches(isDisplayed()));
    }

    private static void ok() {
        onView(withId(android.R.id.button1)).inRoot(isDialog()).perform(click());
    }

    /** No message about a disk: the window of the calculator has the focus and nothing is over it. */
    private void nothingTold() {
        SystemClock.sleep(1500);
        boolean[] focus = new boolean[1];
        scenario.onActivity(a -> focus[0] = a.hasWindowFocus());
        assertTrue("no dialog over the calculator", focus[0]);
    }

    private static boolean attached(int drive) {
        return "1".equals(LargeScreen.driveStatus(drive)[0]);
    }

    @Before public void prepare() {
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

    @Test public void nothingIsToldBeforeACalculatorIsOpen() throws Exception {
        put(1, "start.dat", cut());
        scenario = ActivityScenario.launch(MainActivity.class);
        SystemClock.sleep(5000);
        assertFalse("the first page, no calculator", NativeLib.isDocumentAvailable());
        assertFalse(attached(1));
        assertEquals("nothing was touched", SHORT * SECTOR, new File(folder, "start.dat").length());
        scenario.close();
        open();
        told(cutText("start.dat"));
        ok();
        nothingTold();
    }
}
