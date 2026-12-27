// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertTrue;

import android.accessibilityservice.AccessibilityService;
import android.accessibilityservice.AccessibilityServiceInfo;
import android.app.Activity;
import android.app.Instrumentation;
import android.content.Context;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.net.Uri;
import android.os.SystemClock;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.accessibility.AccessibilityWindowInfo;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.List;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/**
 * The storage of the phone is really full when the app is left: the user is told on return, and when Android has ended
 * the app, at the next start; once each. For a calculator with a file, and for one that was never saved.
 *
 * Four steps, and Android has to end the app between them: device-tests runs each method by itself, in this order.
 */
@RunWith(AndroidJUnit4.class)
public class FullStorageTest {
    private static final String NAME = "Kept calculator.e" + (Family.is28() ? "28" : Family.is42() ? "42" : Family.is48() ? "48" : "71");
    private static final String URL = "content://" + LocalFileProvider.AUTHORITY + "/" + Uri.encode(NAME);
    private static final String ON_RETURN = " could not be saved. The calculator is still open with everything in it."
            + " Check the free storage of the phone, then save again.";
    private static final String AT_START = " could not be saved when Emu+ was last closed.";
    private static final String CHECK = " Check the free storage of the phone.";

    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();
    private final Context context = instrumentation.getTargetContext();
    private final File filler = new File(context.getNoBackupFilesDir(), "filler");
    private Activity activity;

    @Before public void seeWindows() {
        // before the app starts: what is on the screen is only known from the windows that open afterwards
        AccessibilityServiceInfo info = instrumentation.getUiAutomation().getServiceInfo();
        info.flags |= AccessibilityServiceInfo.FLAG_RETRIEVE_INTERACTIVE_WINDOWS;
        instrumentation.getUiAutomation().setServiceInfo(info);
    }

    // ---- the phone
    private void fill() throws IOException {
        TestDisplay.reserve(filler);
        try (FileOutputStream out = new FileOutputStream(filler, true)) {
            for (int size = 1 << 20; size > 0; size = size > 4096 ? 4096 : size > 1 ? 1 : 0) {
                byte[] block = new byte[size];
                try {
                    while (true) out.write(block);
                } catch (IOException full) {
                    // no room for one more of this size
                }
            }
        }
        File probe = new File(context.getNoBackupFilesDir(), "probe");
        try (FileOutputStream out = new FileOutputStream(probe)) {
            out.write(new byte[4096]);
            throw new AssertionError("VOID: the storage is not full");
        } catch (IOException full) {
            // as it should be
        } finally {
            probe.delete();
        }
    }

    private void leave() throws Exception {
        assertTrue(instrumentation.getUiAutomation().performGlobalAction(AccessibilityService.GLOBAL_ACTION_HOME));
        await("the app is left", () -> !activity.hasWindowFocus());
        SystemClock.sleep(4000);
    }

    // ---- the app
    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    private void await(String what, Callable<Boolean> condition) throws Exception {
        long deadline = SystemClock.uptimeMillis() + 30000;
        while (!ui(condition)) {
            assertTrue(what, SystemClock.uptimeMillis() < deadline);
            SystemClock.sleep(100);
        }
    }

    private Intent app() {
        return new Intent().addFlags(Intent.FLAG_ACTIVITY_NEW_TASK).setClassName(context.getPackageName(),
                "org.emulator." + (Family.is28() ? "twenty.eight" : Family.is42() ? "forty.two" : Family.is48() ? "forty.eight" : "seventy.one") + ".MainActivity");
    }

    private void launch(Intent intent) throws Exception {
        activity = instrumentation.startActivitySync(intent);
        await("a calculator is open", NativeLib::isDocumentAvailable);
        SystemClock.sleep(6000);        // also until the short messages about a save are gone
    }

    /** As the user does it: the icon has to lead to this calculator, not to the list of calculators. */
    private void launchByIcon() throws Exception {
        Instrumentation.ActivityMonitor calculator = instrumentation.addMonitor(app().getComponent().getClassName(), null, false);
        context.startActivity(context.getPackageManager().getLaunchIntentForPackage(context.getPackageName()));
        activity = instrumentation.waitForMonitorWithTimeout(calculator, 60000);
        assertNotNull("the icon opens the calculator that was in front last", activity);
        await("a calculator is open", NativeLib::isDocumentAvailable);
        SystemClock.sleep(6000);
    }

    private void comeBack() throws Exception {
        Activity left = activity;
        context.startActivity(app().addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP));
        SystemClock.sleep(6000);
        assertFalse("the app still runs", ui(left::isDestroyed));
    }

    private void type(int... keys) {
        TypedKeys.press(activity, 150, 400, keys);
        TypedKeys.press(activity, 150, 1500, 13);       // ENTER
    }

    private Bitmap picture() throws Exception {
        return TestDisplay.settled(() -> ui(() -> {
            MainScreenView view = TypedKeys.view(activity);
            return Family.is42() ? view.copyLcd() : view.getBitmap().copy(Bitmap.Config.ARGB_8888, false);
        }));
    }

    // ---- what one step leaves for the next
    private File note(String name) {
        return new File(context.getNoBackupFilesDir(), "full-" + name);
    }

    /** This step passed, or it begins: an empty file that is only renamed, for the storage may be full. */
    private void passed(int step) throws IOException {
        if (step == 0) {
            for (int i = 0; i < 3; i++) note("step" + i).delete();
            assertTrue(note("step0").createNewFile());
        } else assertTrue("VOID: the step before did not pass", note("step" + (step - 1)).renameTo(note("step" + step)));
    }

    private void after(int step) {
        assertTrue("VOID: the step before did not pass", note("step" + step).exists());
    }

    private void keep(String name, Bitmap picture) throws IOException {
        try (FileOutputStream out = new FileOutputStream(note(name))) {
            assertTrue(picture.compress(Bitmap.CompressFormat.PNG, 100, out));
        }
    }

    private void assertShows(String what, String name) throws Exception {
        Bitmap then = BitmapFactory.decodeFile(note(name).getPath());
        assertNotNull(name, then);
        // The cursor of the HP-71B blinks: the kept picture shows it either on or off, so one of the next ones has to be the same.
        String seen = "";
        for (int i = 0; i < 40; i++) {
            Bitmap now = picture();
            assertEquals(then.getWidth(), now.getWidth());
            assertEquals(then.getHeight(), now.getHeight());
            int[] a = new int[now.getWidth()], b = new int[now.getWidth()];
            int different = 0, left = a.length, right = -1, top = -1, bottom = -1;
            for (int y = 0; y < now.getHeight(); y++) {
                now.getPixels(a, 0, a.length, 0, y, a.length, 1);
                then.getPixels(b, 0, b.length, 0, y, b.length, 1);
                for (int x = 0; x < a.length; x++) if (a[x] != b[x]) {
                    different++;
                    left = Math.min(left, x); right = Math.max(right, x);
                    if (top < 0) top = y;
                    bottom = y;
                }
            }
            String said = different == 0 ? "same" : different + " in " + left + "," + top + "-" + right + "," + bottom;
            if (!seen.endsWith(said)) seen += " | try " + i + ": " + said;
            android.util.Log.i("TestResult", "SHOWS " + name + " try " + i + ": " + said);
            if (different == 0) return;
            if (i == 0 && !filler.exists()) TestDisplay.save(activity, "differs-" + name, now);
            SystemClock.sleep(170);
        }
        throw new AssertionError(what + ": dots that differ" + seen);
    }

    private byte[] file() throws IOException {
        try (InputStream in = context.getContentResolver().openInputStream(Uri.parse(URL))) {
            ByteArrayOutputStream all = new ByteArrayOutputStream();
            byte[] buffer = new byte[8192];
            for (int n; (n = in.read(buffer)) > 0; ) all.write(buffer, 0, n);
            return all.toByteArray();
        }
    }

    // ---- the message, as the user sees it
    private void shot(String name) throws Exception {
        if (filler.exists()) return;    // no room for it
        TestDisplay.save(activity, name, instrumentation.getUiAutomation().takeScreenshot());
    }

    private AccessibilityNodeInfo find(String text) {
        for (int i = 0; i < 40; i++) {
            boolean app = false;
            for (AccessibilityWindowInfo window : instrumentation.getUiAutomation().getWindows()) {
                AccessibilityNodeInfo root = window.getRoot();
                if (root == null || !context.getPackageName().contentEquals(root.getPackageName())) continue;
                app = true;
                List<AccessibilityNodeInfo> found = root.findAccessibilityNodeInfosByText(text);
                if (!found.isEmpty()) return found.get(0);
            }
            if (app) return null;
            SystemClock.sleep(250);
        }
        throw new AssertionError("VOID: the app is not on the screen");
    }

    private void assertTold(String text) {
        AccessibilityNodeInfo message = find("could not be saved");
        assertNotNull("told: " + text, message);
        assertEquals(text, String.valueOf(message.getText()));
        AccessibilityNodeInfo ok = find(context.getString(android.R.string.ok));
        assertNotNull("OK", ok);
        assertTrue(ok.performAction(AccessibilityNodeInfo.ACTION_CLICK));
        SystemClock.sleep(1500);
        assertNothingTold();
    }

    private void assertNothingTold() {
        AccessibilityNodeInfo message = find("could not be saved");
        assertEquals("nothing is told", null, message == null ? null : String.valueOf(message.getText()));
    }

    // ---- the steps
    private void isLeft(boolean named) throws Exception {
        filler.delete();
        passed(0);
        UnsavedState.discard(context);
        EmuApplication.getSettings().putString("lastDocument", "");
        String kml = Family.is28() ? "real28c-adaptive.kml" : Family.is42() ? "real42s-adaptive.kml" : Family.is48() ? "real48gx-adaptive.kml" : "real71b-adaptive.kml";
        launch(app().addFlags(Intent.FLAG_ACTIVITY_CLEAR_TASK).setAction("org.emuplus.action.NEW_FACE").putExtra("script", kml));
        if (Family.is48()) TypedKeys.press(activity, 150, 2000, 117);       // F6, No, answers "Try To Recover Memory?"
        Bitmap empty = picture();
        type('1', '2', '3');
        Bitmap saved = picture();
        assertFalse("VOID: the first number was not typed", saved.sameAs(empty));
        if (named) {
            try (OutputStream out = context.getContentResolver().openOutputStream(Uri.parse(URL), "rwt")) {
                out.write(0);
            }
            assertEquals(1, (int) ui(() -> NativeLib.onFileSaveAs(URL)));
            EmuApplication.getSettings().putString("lastDocument", URL);
            UnsavedState.discardWhenNoted(context);
        }
        leave();
        comeBack();
        assertNothingTold();            // there was room
        keep("saved", picture());
        byte[] file = named ? file() : null;
        type('4', '5');
        Bitmap typed = picture();
        assertFalse("VOID: the second number was not typed", typed.sameAs(saved));
        keep("typed", typed);

        fill();
        leave();
        comeBack();
        assertTold((named ? NAME : NativeLib.getKMLTitle()) + ON_RETURN);
        assertShows("after the return everything is there", "typed");
        if (named) assertArrayEquals("the file is as it was", file, file());
        fill();
        leave();
        if (named) assertArrayEquals("the file is as it was", file, file());
        passed(1);
        // Android ends the app here, and the storage stays full.
    }

    private String atStart(boolean named) {
        return named ? NAME + AT_START + " It opens as it was last saved." + CHECK : NativeLib.getKMLTitle() + AT_START + CHECK;
    }

    /** The message is on the screen, and Android ends the app before the user has closed it. */
    private void isNotRead(boolean named) throws Exception {
        after(1);
        launchByIcon();
        assertTrue("VOID: the storage is still full", filler.length() > 0);
        AccessibilityNodeInfo message = find("could not be saved");
        assertNotNull("told: " + atStart(named), message);
        assertEquals(atStart(named), String.valueOf(message.getText()));
    }

    private void startsAgain(boolean named) throws Exception {
        try {
            after(1);
            launchByIcon();
            assertTrue("VOID: the storage is still full", filler.length() > 0);
            assertTold(atStart(named));     // again, for it was not closed
        } finally {
            filler.delete();
        }
        assertShows("the calculator opens as it was saved", "saved");
        type('4', '5');
        keep("typed", picture());
        byte[] file = named ? file() : null;
        leave();
        if (named) assertFalse("the file is saved again", java.util.Arrays.equals(file, file()));
        comeBack();
        assertNothingTold();
        leave();
        passed(2);
    }

    private void wasSaved() throws Exception {
        after(2);
        launch(app());
        assertNothingTold();
        shot("full-storage-last-start");
        assertShows("all is there", "typed");
        UnsavedState.discard(context);
        EmuApplication.getSettings().putString("lastDocument", "");
        EmuApplication.getSettings().saveApplicationSettingsNow();
    }

    @Test public void namedIsLeft() throws Exception { isLeft(true); }
    @Test public void namedIsNotRead() throws Exception { isNotRead(true); }
    @Test public void namedStartsAgain() throws Exception { startsAgain(true); }
    @Test public void namedWasSaved() throws Exception { wasSaved(); }
    @Test public void newIsLeft() throws Exception { isLeft(false); }
    @Test public void newIsNotRead() throws Exception { isNotRead(false); }
    @Test public void newStartsAgain() throws Exception { startsAgain(false); }
    @Test public void newWasKept() throws Exception { wasSaved(); }
}
