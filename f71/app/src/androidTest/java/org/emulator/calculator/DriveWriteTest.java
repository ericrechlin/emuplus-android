// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import android.app.Instrumentation;
import android.content.Intent;
import android.os.SystemClock;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.emulator.seventy.one.MainActivity;
import org.junit.After;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.File;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/** The HP-71B writes to a drive image: INITIALIZE, COPY and CREATE; the image is ejected, attached again and read. */
@RunWith(AndroidJUnit4.class)
public class DriveWriteTest {
    private final Instrumentation instrumentation = InstrumentationRegistry.getInstrumentation();
    private MainActivity activity;
    private File image;
    private long journal;       // its size at the last look
    private String late = "";   // the keys of the last line that keyTap reported as not taken in its time
    private int commits;        // how often it was smaller than before, with the image still attached

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    private void look() {
        long now = 0;
        File[] files = image == null ? null : image.getParentFile().listFiles();
        if (files != null) for (File f : files) if (!f.equals(image)) now += f.length();
        if (now < journal) commits++;
        journal = now;
    }

    private void await(String what, long ms, Callable<Boolean> condition) throws Exception {
        long deadline = SystemClock.uptimeMillis() + ms;
        while (!ui(condition)) {
            look();
            if (SystemClock.uptimeMillis() >= deadline || screen().contains("ERR")) {
                shot("failed");
                throw new AssertionError(what + "; screen:\n" + screen());
            }
            SystemClock.sleep(50);
        }
    }

    private String screen() throws Exception {
        String text = ui(LargeScreen::screenText);
        return text == null ? "" : text;
    }

    private void shot(String name) throws Exception {
        TestDisplay.save(activity, "drive-" + name, instrumentation.getUiAutomation().takeScreenshot());
    }

    /** Types a line and sends it when it stands on the screen as it was typed: on a busy device a key can be lost. */
    private void line(String text) throws Exception {
        for (int i = 0; i < 4; i++) {
            type(text);
            for (int j = 0; j < 30 && !typed(text); j++) SystemClock.sleep(100);
            if (typed(text)) {
                type("\n");
                return;
            }
            android.util.Log.w("DriveWriteTest", "typed again: " + text + "; keys not taken in time: " + late + "; screen:\n" + screen());
            clear();
        }
        throw new AssertionError("could not type " + text + "; screen:\n" + screen());
    }

    private boolean typed(String text) throws Exception {
        String[] lines = screen().split("\n");
        for (int i = lines.length - 1; i >= 0; i--)
            if (!lines[i].trim().isEmpty()) return lines[i].trim().equalsIgnoreCase(">" + text);
        return false;
    }

    private void type(String text) throws Exception {
        late = "";
        for (char c : text.toCharArray()) {
            String before = screen();
            VirtualKeyMapper.MappedKey key = VirtualKeyMapper.resolve(c);
            assertNotNull("a key for " + c, key);
            if (!ui(() -> NativeLib.keyTap(key.vk, key.shift))) {
                late += c;
                for (int i = 0; i < 50 && screen().equals(before); i++) SystemClock.sleep(100);
            }
            SystemClock.sleep(80);
        }
    }

    /** Until neither the image nor its journal has changed for four seconds. */
    private void written() throws Exception {
        long start = SystemClock.uptimeMillis(), quiet = start, last = -1;
        do {
            SystemClock.sleep(50);
            look();
            long now = 0;
            for (File f : image.getParentFile().listFiles()) now += f.length() * 31 + f.lastModified();
            if (now != last) quiet = SystemClock.uptimeMillis();
            last = now;
        } while (SystemClock.uptimeMillis() - quiet < 4000 && SystemClock.uptimeMillis() - start < 180000);
    }

    private void clear() throws Exception {
        ui(() -> NativeLib.keyTap(0x1B, false));       // ON, ATTN
        SystemClock.sleep(600);
    }

    @After public void finish() throws Exception {
        if (activity == null) return;
        ui(() -> { LargeScreen.detachDrive(1); LargeScreen.save(activity); activity.finish(); return null; });
        SystemClock.sleep(2000);
        UnsavedState.discard(instrumentation.getTargetContext());
        EmuApplication.getSettings().putString("lastDocument", "");
    }

    @Test public void whatTheCalculatorWritesIsInTheImage() throws Exception {
        UnsavedState.discard(instrumentation.getTargetContext());
        // startActivitySync waits for an idle main thread, which a Large Screen may never give
        Instrumentation.ActivityMonitor started = instrumentation.addMonitor(MainActivity.class.getName(), null, false);
        instrumentation.getTargetContext().startActivity(new Intent("org.emuplus.action.NEW_FACE").putExtra("script", "real71b-terminal.kml")
                .setClassName(instrumentation.getTargetContext().getPackageName(), MainActivity.class.getName())
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
        activity = (MainActivity) instrumentation.waitForMonitorWithTimeout(started, 60000);
        assertNotNull("the app is open", activity);
        await("a Large Screen calculator is open", 60000, () -> NativeLib.isDocumentAvailable() && LargeScreen.isActive());
        SystemClock.sleep(8000);

        File folder = new File(activity.getFilesDir(), "drive-write-test");
        folder.mkdirs();
        for (File old : folder.listFiles()) old.delete();
        image = new File(folder, "image.dat");
        assertNull(ui(() -> LargeScreen.createDrive(1, image.getPath(), 2560, "HDRIVE1")));
        clear();
        // 250 sectors of directory, then more writes than one commit takes
        line("INITIALIZE EMUREF:HDRIVE1,2000");
        written();
        shot("1-initialize");
        assertFalse("INITIALIZE found the drive; screen:\n" + screen(), screen().contains("ERR"));
        for (String text : new String[]{"EDIT PROG1", "10 DISP 12345", "20 FOR I=1 TO 3", "30 DISP I*I", "40 NEXT I", "50 END"})
            line(text);
        line("COPY TO \"PROG1:HDRIVE1\"");
        written();
        for (String text : new String[]{"EDIT LOOP1", "10 FOR I=1 TO 100", "20 COPY \"PROG1\" TO \"TMP1:HDRIVE1\"",
                "30 PURGE \"TMP1:HDRIVE1\"", "40 NEXT I", "50 COPY \"PROG1\" TO \"PROG2:HDRIVE1\"", "60 DISP 700+77", "RUN"})
            line(text);
        commits = 0;
        await("the program that writes has ended", 600000, () -> LargeScreen.screenText().matches("(?s).*\\n *777\\s.*"));
        android.util.Log.i("DriveWriteTest", "commits seen while the program wrote: " + commits);
        assertTrue("the journal went into the image while the program wrote", commits > 0);
        line("COPY \"LOOP1\" TO \"LOOP1:HDRIVE1\"");
        written();
        shot("2-written");
        line("CAT :HDRIVE1");
        await("CAT shows the first program", 20000, () -> LargeScreen.screenText().matches("(?s).*\\n *PROG1 +.*BASIC.*"));
        clear();

        ui(() -> { LargeScreen.detachDrive(1); return null; });
        assertEquals("only the image is left: the journal was used up", 1, folder.listFiles().length);
        assertNull(ui(() -> LargeScreen.mountDrive(1, image.getPath(), false)));
        clear();
        line("COPY \"PROG2:HDRIVE1\" TO \"BACK\"");
        written();
        line("RUN BACK");
        await("the program came back from the image and runs", 20000,
                () -> LargeScreen.screenText().matches("(?s).*\\n *12345\\s+1\\s+4\\s+9\\s.*"));
        shot("3-read-back");
        assertTrue("the calculator still runs", ui(NativeLib::isDocumentAvailable));

        ui(() -> { LargeScreen.detachDrive(1); return null; });
        assertEquals("only the image is left", 1, folder.listFiles().length);
        assertEquals("the name INITIALIZE gave the disk", "EMUREF",
                new String(java.nio.file.Files.readAllBytes(image.toPath()), 2, 6, java.nio.charset.StandardCharsets.US_ASCII));
        // for a comparison with the image another Emu71+ writes with the same lines
        File copy = new File(activity.getExternalFilesDir(null), "drive-write-test.dat");
        java.nio.file.Files.copy(image.toPath(), copy.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING);
    }
}
