package org.emulator.calculator;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.os.SystemClock;
import android.view.View;
import android.view.ViewGroup;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/** "Open..." with a file of another family, a file that is no saved calculator, and a damaged one: the open calculator stays. */
@RunWith(AndroidJUnit4.class)
public class OpenFileTest {
    private Instrumentation instrumentation;
    private Activity activity;
    private Bitmap typed;
    private boolean watching;
    private final java.util.List<Intent> sent = new java.util.concurrent.CopyOnWriteArrayList<>();
    /** Sees each start of another activity; the start itself is left out. */
    private final Instrumentation.ActivityMonitor starts = new Instrumentation.ActivityMonitor() {
        @Override public Instrumentation.ActivityResult onStartActivity(Intent intent) {
            sent.add(intent);
            return new Instrumentation.ActivityResult(Activity.RESULT_CANCELED, null);
        }
    };

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    @Before public void start() {
        instrumentation = InstrumentationRegistry.getInstrumentation();
        UnsavedState.discard(instrumentation.getTargetContext());
    }

    @After public void finish() throws Exception {
        if (watching) instrumentation.removeMonitor(starts);
        watching = false;
        EmuApplication.getSettings().putBoolean("settings_autosave", true);
        close();
        UnsavedState.discard(instrumentation.getTargetContext());
        // the next test must not look for this one's file
        EmuApplication.getSettings().putString("lastDocument", "");
    }

    private void launch(String kml) {
        String family = Family.is28() ? "twenty.eight" : Family.is42() ? "forty.two"
                : Family.is48() ? "forty.eight" : "seventy.one";
        Intent intent = new Intent().setClassName(instrumentation.getTargetContext().getPackageName(),
                "org.emulator." + family + ".MainActivity");
        if (kml != null) intent.setAction("org.emuplus.action.NEW_FACE").putExtra("script", kml);
        intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        activity = instrumentation.startActivitySync(intent);
    }

    private void close() throws Exception {
        if (activity == null) return;
        Activity closing = activity;
        activity = null;
        ui(() -> { closing.finish(); return null; });
        await("the app is closed", () -> closing.isDestroyed());
    }

    private void await(String what, Callable<Boolean> condition) throws Exception {
        long deadline = SystemClock.uptimeMillis() + 30000;
        while (!ui(condition)) {
            assertTrue(what, SystemClock.uptimeMillis() < deadline);
            SystemClock.sleep(100);
        }
    }

    private void awaitCalculator(String kml) throws Exception {
        await(kml + " is open", () -> NativeLib.isDocumentAvailable()
                && kml.equals(KmlChoice.fileName(NativeLib.getCurrentKml())));
        SystemClock.sleep(3000);
    }

    private static void press(int... keys) {
        for (int key : keys) {
            NativeLib.keyDown(key);
            SystemClock.sleep(150);
            NativeLib.keyUp(key);
            SystemClock.sleep(400);
        }
        SystemClock.sleep(1500);
    }

    private static MainScreenView screen(View view) {
        if (view instanceof MainScreenView) return (MainScreenView) view;
        if (view instanceof ViewGroup)
            for (int i = 0; i < ((ViewGroup) view).getChildCount(); i++) {
                MainScreenView found = screen(((ViewGroup) view).getChildAt(i));
                if (found != null) return found;
            }
        return null;
    }

    private Bitmap lcd() throws Exception {
        return ui(this::picture);
    }

    /** On the main thread. Only the Emu42+ has a picture of the display alone; the others give the whole face. */
    private Bitmap picture() {
        MainScreenView screen = screen(activity.getWindow().getDecorView());
        return Family.is42() ? screen.copyLcd() : screen.getBitmap().copy(Bitmap.Config.ARGB_8888, false);
    }

    private static String ownKind() {
        return Family.is28() ? "28" : Family.is42() ? "42" : Family.is48() ? "48" : "71";
    }

    // The provider belongs to the test app, and so do its files: they are reached through it only.
    private String file(String name, byte[] content) throws Exception {
        String url = "content://" + LocalFileProvider.AUTHORITY + "/" + name + "-" + System.nanoTime();
        try (java.io.OutputStream out = activity.getContentResolver().openOutputStream(android.net.Uri.parse(url), "rwt")) { out.write(content); }
        assertArrayEquals(name, content, content(url));
        return url;
    }

    private byte[] content(String url) throws Exception {
        java.io.ByteArrayOutputStream all = new java.io.ByteArrayOutputStream();
        try (java.io.InputStream in = activity.getContentResolver().openInputStream(android.net.Uri.parse(url))) {
            byte[] buffer = new byte[8192];
            for (int n; (n = in.read(buffer)) > 0; ) all.write(buffer, 0, n);
        }
        return all.toByteArray();
    }

    /** The answer of the file picker to "Open...". */
    private void choose(String url) throws Exception {
        java.lang.reflect.Method answer = Activity.class.getDeclaredMethod("onActivityResult", int.class, int.class, Intent.class);
        answer.setAccessible(true);
        Intent data = new Intent().setData(android.net.Uri.parse(url)).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        ui(() -> answer.invoke(activity, 1 /* INTENT_GETOPENFILENAME */, Activity.RESULT_OK, data));
        SystemClock.sleep(1500);
    }

    private void shot(String name) throws Exception { save(name, instrumentation.getUiAutomation().takeScreenshot()); }

    private void save(String name, Bitmap picture) throws Exception {
        TestDisplay.save(activity, name, picture);
    }

    private Bitmap settled() throws Exception {
        return TestDisplay.settled(this::lcd);
    }

    private void startAndType() throws Exception {
        String kml = Family.is28() ? "real28c-adaptive-compact.kml" : Family.is42() ? "real32sii-adaptive.kml"
                : Family.is48() ? "real48gx-adaptive.kml" : "real71b-adaptive-compact.kml";
        launch(kml);
        awaitCalculator(kml);
        if (Family.is48()) press(117);     // F6, No, answers "Try To Recover Memory?" of a new HP 48
        Bitmap empty = lcd();
        press('1', '2', '3');
        typed = settled();
        if (typed.sameAs(empty)) shot("no-typing");
        assertFalse("typing shows on the display", typed.sameAs(empty));
        instrumentation.addMonitor(starts);
        watching = true;
    }

    private void assertSameCalculator(String when, String name) throws Exception {
        await(when + ": a calculator is open", NativeLib::isDocumentAvailable);
        // (the HP-71B's cursor blinks)
        try {
            await(when + ": the display is as it was", () -> picture().sameAs(typed));
        } catch (AssertionError e) {
            save("before", typed);
            save("after", lcd());
            shot("screen");
            throw e;
        }
        assertEquals(when + ": its file", name, NativeLib.getCurrentFilename());
    }

    @Test public void aFileOfAnotherFamilyGoesToItsCalculator() throws Exception {
        startAndType();
        for (String kind : new String[] {"28", "42", "48", "71"}) {
            if (kind.equals(ownKind())) continue;
            sent.clear();
            String url = file("other", ("Emu" + kind + " Document\u00fe\0and more").getBytes("ISO-8859-1"));
            choose(url);
            assertEquals("one calculator is started", 1, sent.size());
            Intent to = sent.get(0);
            assertEquals(url, to.getDataString());
            assertEquals(Intent.ACTION_VIEW, to.getAction());
            assertTrue(to.getComponent().getClassName(), to.getComponent().getClassName().endsWith(
                    kind.equals("28") ? "twenty.eight.MainActivity" : kind.equals("42") ? "forty.two.MainActivity"
                            : kind.equals("48") ? "forty.eight.MainActivity" : "seventy.one.MainActivity"));
            assertTrue("that activity exists", to.resolveActivity(activity.getPackageManager()) != null);
            assertTrue("may read the file", (to.getFlags() & Intent.FLAG_GRANT_READ_URI_PERMISSION) != 0);
            assertSameCalculator("Emu" + kind, "");
        }
    }

    @Test public void aFileThatIsNoCalculatorChangesNothing() throws Exception {
        startAndType();
        choose(file("text", "just some text, longer than a signature".getBytes("ISO-8859-1")));
        assertSameCalculator("text", "");
        choose(file("empty", new byte[0]));
        assertSameCalculator("empty file", "");
        choose("content://" + LocalFileProvider.AUTHORITY + "/not-there");
        assertSameCalculator("missing file", "");
        assertTrue("nothing was started: " + sent, sent.isEmpty());
    }

    @Test public void aDamagedFileBringsTheCalculatorBack() throws Exception {
        startAndType();
        String good = file("good", new byte[0]);
        assertEquals("saved", 1, (int) ui(() -> NativeLib.onFileSaveAs(good)));
        ui(() -> { NativeLib.setStateFilename(""); return null; });
        byte[] state = content(good);
        assertTrue("the state has " + state.length + " bytes", state.length > 1000);
        String start = file("start", java.util.Arrays.copyOf(state, 40)), half = file("half", java.util.Arrays.copyOf(state, 700));

        choose(start);
        assertSameCalculator("only the start, never saved", "");
        choose(half);
        assertSameCalculator("cut off, never saved", "");

        // With a file of its own that has older contents: no autosave, and the question to save was answered No.
        ui(() -> { NativeLib.setStateFilename(good); EmuApplication.getSettings().putBoolean("settings_autosave", false);
            return null; });
        press('4');
        Bitmap older = typed;
        typed = settled();
        assertFalse(typed.sameAs(older));
        choose(half);
        assertSameCalculator("cut off, with a file", good);
        assertArrayEquals("its file was not written", state, content(good));

        // And a good file still opens.
        typed = older;
        choose(good);
        assertSameCalculator("a good file", good);
    }
}
