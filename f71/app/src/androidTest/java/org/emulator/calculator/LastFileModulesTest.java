package org.emulator.calculator;

import static org.junit.Assert.*;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.net.Uri;
import android.os.SystemClock;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.emulator.seventy.one.MainActivity;
import org.emulator.seventy.one.PortSettingsFragment;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.File;

/** The last file is gone at the next start in the running app: the HP-71B comes back with the modules in its ports. */
@RunWith(AndroidJUnit4.class)
public class LastFileModulesTest {
    private final Instrumentation in = InstrumentationRegistry.getInstrumentation();

    private MainActivity launch(String kml) {
        Intent intent = new Intent().setClass(in.getTargetContext(), MainActivity.class)
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        if (kml != null) intent.setAction("org.emuplus.action.NEW_FACE").putExtra("script", kml);
        MainActivity a = (MainActivity) in.startActivitySync(intent);
        SystemClock.sleep(5000);
        return a;
    }

    private void close(Activity a) {
        in.runOnMainSync(a::finish);
        for (int i = 0; i < 100 && !a.isDestroyed(); i++) SystemClock.sleep(100);
        assertTrue("the app is closed", a.isDestroyed());
    }

    /** Has port 1 a module? */
    private boolean plugged() {
        boolean[] is = new boolean[1];
        SavedState.onMain(a -> {
            int old = PortSettingsFragment.editPortConfigStart();
            try {
                PortSettingsFragment.loadCurrPortConfig();
                is[0] = PortSettingsFragment.getPortCfgInteger(1, 0, 2) == 1;       // its type: RAM
            } finally {
                PortSettingsFragment.cleanup();
                PortSettingsFragment.editPortConfigEnd(old);
            }
        });
        return is[0];
    }

    private void comesBack(boolean roomForACopy) throws Exception {
        UnsavedState.discard(in.getTargetContext());
        MainActivity first = launch("real71b-adaptive-compact.kml");
        SavedState.onMain(a -> {
            int old = PortSettingsFragment.editPortConfigStart();
            try {
                PortSettingsFragment.loadCurrPortConfig();
                PortSettingsFragment.addNewPort(1, -1);
                assertTrue(PortSettingsFragment.applyPort(1, 1, "", 32 * 2048, 0, 0));
                PortSettingsFragment.saveCurrPortConfig();
            } finally {
                PortSettingsFragment.cleanup();
                PortSettingsFragment.editPortConfigEnd(old);
            }
        });
        SystemClock.sleep(2000);
        assertTrue("VOID: no module is plugged", plugged());
        String[] file = new String[1];
        SavedState.onMain(a -> {
            file[0] = SavedState.newFile(a, "modules-" + System.nanoTime() + ".e71");
            assertEquals(1, NativeLib.onFileSaveAs(file[0]));
            java.lang.reflect.Method note = MainActivity.class.getDeclaredMethod("saveLastDocument", String.class);
            note.setAccessible(true);
            note.invoke(a, file[0]);
        });
        close(first);
        assertEquals("the file is deleted", 1, in.getTargetContext().getContentResolver().delete(Uri.parse(file[0]), null, null));
        File blocker = new File(in.getTargetContext().getNoBackupFilesDir(), "previous-" + Family.id() + ".state");
        File entry = new File(blocker, "occupied");
        if (!roomForACopy) assertTrue(blocker.mkdir() && entry.createNewFile());
        MainActivity again = null;
        try {
            again = launch(null);
            in.getUiAutomation().performGlobalAction(android.accessibilityservice.AccessibilityService.GLOBAL_ACTION_BACK);     // the message
            SystemClock.sleep(1500);
            TestDisplay.save(again, "modules-" + roomForACopy, in.getUiAutomation().takeScreenshot());
            boolean[] open = new boolean[1];
            in.runOnMainSync(() -> open[0] = NativeLib.isDocumentAvailable());
            assertTrue("a calculator is open", open[0]);
            assertTrue("the module is still in port 1", plugged());
        } finally {
            entry.delete();
            if (!roomForACopy) blocker.delete();
            if (again != null) close(again);
            UnsavedState.discard(in.getTargetContext());
            EmuApplication.getSettings().putString("lastDocument", "");
        }
    }

    @Test public void fromTheCopy() throws Exception { comesBack(true); }

    @Test public void withoutACopy() throws Exception { comesBack(false); }
}
