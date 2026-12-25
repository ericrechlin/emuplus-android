// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertTrue;

import android.accessibilityservice.AccessibilityService;
import android.app.Activity;
import android.app.Instrumentation;
import android.app.WallpaperManager;
import android.content.Context;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.os.SystemClock;
import android.view.accessibility.AccessibilityNodeInfo;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.After;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.lang.reflect.Method;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/** The icon of Add to Home screen: faces of every size, the time it takes, and pictures of the home screen to look at. */
@RunWith(AndroidJUnit4.class)
public class FaceIconTest {
    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();
    private final Context context = instrumentation.getTargetContext();
    private final String kml = Family.is28() ? "real28c-adaptive.kml" : Family.is42() ? "real42s-adaptive.kml"
            : Family.is48() ? "real48gx-adaptive.kml" : "real71b-adaptive.kml";
    private Activity activity;

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    private void open() throws Exception {
        UnsavedState.discard(context);
        EmuApplication.getSettings().putString("lastDocument", "");
        String family = Family.is28() ? "twenty.eight" : Family.is42() ? "forty.two" : Family.is48() ? "forty.eight" : "seventy.one";
        activity = instrumentation.startActivitySync(new Intent("org.emuplus.action.NEW_FACE").putExtra("script", kml)
                .setClassName(context.getPackageName(), "org.emulator." + family + ".MainActivity")
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
        long deadline = SystemClock.uptimeMillis() + 30000;
        while (!ui(NativeLib::isDocumentAvailable)) {
            assertTrue("a calculator is open", SystemClock.uptimeMillis() < deadline);
            SystemClock.sleep(100);
        }
        SystemClock.sleep(4000);
    }

    @After public void finish() throws Exception {
        if (activity != null) ui(() -> { activity.finish(); return null; });
        SystemClock.sleep(1000);
        UnsavedState.discard(context);
        EmuApplication.getSettings().putString("lastDocument", "");
    }

    /** Smaller than the icon, one point more or less than the icon needs, larger. */
    @Test public void aFaceOfAnySizeFillsItsPlace() {
        for (int size : new int[]{108, 162, 216, 324, 432}) {
            int place = Math.round(size * 66f / 108);
            for (int longer : new int[]{1, 40, place - 1, place, place + 1, 700})
                for (int shorter : new int[]{1, longer / 2, longer - 1, longer}) {
                    if (shorter < 1) continue;
                    int across = (size - Math.max(1, Math.round(shorter * (size * 66f / 108 / longer)))) / 2;
                    for (boolean upright : new boolean[]{true, false}) {
                        Bitmap face = Bitmap.createBitmap(upright ? shorter : longer, upright ? longer : shorter, Bitmap.Config.ARGB_8888);
                        face.eraseColor(0xFF35424D);
                        String what = face.getWidth() + "x" + face.getHeight() + " in " + size;
                        Bitmap icon = FaceShortcuts.picture(face, size);
                        assertEquals(what, size, icon.getWidth());
                        assertEquals(what, size, icon.getHeight());
                        assertEquals(what, 0xFF35424D, upright ? icon.getPixel(across, size / 2) : icon.getPixel(size / 2, across));
                        int length = 0;
                        for (int i = 0; i < size; i++)
                            if (Color.alpha(upright ? icon.getPixel(across, i) : icon.getPixel(i, across)) != 0) length++;
                        assertEquals(what, place, length, 1);
                    }
                }
        }
    }

    @Test public void theIconIsMadeQuickly() throws Exception {
        Bitmap large = Bitmap.createBitmap(1440, 3120, Bitmap.Config.ARGB_8888);
        large.eraseColor(0xFF35424D);
        open();
        Bitmap face = ui(() -> TypedKeys.view(activity).getBitmap());
        for (Bitmap one : new Bitmap[]{face, large}) {
            StringBuilder times = new StringBuilder();
            for (int i = 0; i < 5; i++) {
                long start = SystemClock.elapsedRealtimeNanos();
                ui(() -> FaceShortcuts.icon(context, one));
                times.append(' ').append((SystemClock.elapsedRealtimeNanos() - start) / 1000000);
            }
            android.util.Log.i("TestResult", "icon of a face of " + one.getWidth() + "x" + one.getHeight() + ", ms, first to fifth:" + times);
        }
    }

    private boolean click(AccessibilityNodeInfo node, String label) {
        if (node == null) return false;
        CharSequence text = node.getText();
        if (text != null && node.isClickable() && text.toString().toLowerCase(java.util.Locale.US).startsWith(label)
                && node.performAction(AccessibilityNodeInfo.ACTION_CLICK)) return true;
        for (int i = 0; i < node.getChildCount(); i++) if (click(node.getChild(i), label)) return true;
        return false;
    }

    /** By the app's own menu function and the system's question; the pictures are looked at by a person. */
    @Test public void theHomeScreenShowsTheFace() throws Exception {
        open();
        String script = NativeLib.getCurrentKml();
        Method pin = activity.getClass().getDeclaredMethod("pinFaceShortcut");
        pin.setAccessible(true);
        for (int attempt = 0; attempt < 3 && !FaceShortcuts.isPinned(context, script, ""); attempt++) {
            ui(() -> pin.invoke(activity));
            long deadline = SystemClock.uptimeMillis() + 20000;
            while (!FaceShortcuts.isPinned(context, script, "") && SystemClock.uptimeMillis() < deadline) {
                SystemClock.sleep(1000);
                Bitmap question = instrumentation.getUiAutomation().takeScreenshot();
                if (click(instrumentation.getUiAutomation().getRootInActiveWindow(), "add")) TestDisplay.save(activity, "icon-question", question);
            }
        }
        assertTrue("the shortcut is on the home screen", FaceShortcuts.isPinned(context, script, ""));
        instrumentation.getUiAutomation().adoptShellPermissionIdentity();
        try {
            for (int color : new int[]{Color.BLACK, Color.WHITE}) {
                Bitmap wall = Bitmap.createBitmap(540, 1200, Bitmap.Config.ARGB_8888);
                wall.eraseColor(color);
                WallpaperManager.getInstance(context).setBitmap(wall);
                SystemClock.sleep(3000);
                assertTrue(instrumentation.getUiAutomation().performGlobalAction(AccessibilityService.GLOBAL_ACTION_HOME));
                SystemClock.sleep(4000);
                Bitmap screen = instrumentation.getUiAutomation().takeScreenshot();
                assertNotNull(screen);
                TestDisplay.save(activity, "icon-home-" + (color == Color.BLACK ? "dark" : "light"), screen);
            }
        } finally {
            instrumentation.getUiAutomation().dropShellPermissionIdentity();
        }
    }
}
