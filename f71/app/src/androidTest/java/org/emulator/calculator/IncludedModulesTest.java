package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertTrue;

import android.graphics.Bitmap;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;

import androidx.test.core.app.ActivityScenario;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.emulator.seventy.one.MainActivity;
import org.emulator.seventy.one.PortSettingsFragment;
import org.junit.After;
import org.junit.Assume;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.File;
import java.io.FileOutputStream;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

/**
 * Port Configuration > Modules: each module this app includes, by name, goes
 * into an empty port of the Large Screen HP-71B (2 if it is empty) the way the Modules choice adds
 * it, and the calculator identifies it with CAT :PORT(n) and VER$. The list
 * of the port names the module. HP-IL is the Large Screen calculator's own
 * module (it needs it), so it is identified where it is. The test replaces
 * the running document: -e allowNewDocument true. Screenshots go to the
 * app's external files directory (modules/).
 */
@RunWith(AndroidJUnit4.class)
public class IncludedModulesTest {
    private static final String TAG = "IncludedModules";
    private static int port = -1;           // the first empty port of 2, 3, 4, 5, 1

    // The first file CAT :PORT(2) lists for each module (as on emu-web).
    private static final Map<String, String> FIRST_FILE = new LinkedHashMap<>();
    static {
        FIRST_FILE.put("HP 5953-5622 Demonstration ROM", "DEMOLX71");
        FIRST_FILE.put("HP 82441A FORTH/Assembler ROM", "FORTHROM");
        FIRST_FILE.put("HP 82479A Data Acquisition Pac", "LEX3421");
        FIRST_FILE.put("HP 82480A Math Pac", "MATH");
        FIRST_FILE.put("HP 82481A Circuit Analysis Pac", "Circuit");
        FIRST_FILE.put("HP 82482A Finance Pac", "Finance");
        FIRST_FILE.put("HP 82483A Surveying Pac", "SURVEY");
        FIRST_FILE.put("HP 82484A Curve Fitting Pac", "CurveFit");
        FIRST_FILE.put("HP 82485A Text Editor", "EDTEXT");
        FIRST_FILE.put("HP 82488A Data Communications Pac", "DCLEX");
        FIRST_FILE.put("HP 82489A AMPI Statistics Library", "AMPILEX");
        FIRST_FILE.put("HP 82490A HP-41 Translator Pac", "FTH41ROM");
        FIRST_FILE.put("CMT Tools", "CLONE");
        FIRST_FILE.put("Zengrange Zenwand", "WandRom");
        FIRST_FILE.put("JPC ROM Version F", "JPCF05");
        FIRST_FILE.put("Joe Horn's Symbolix ROM", "SYMBOLIX");
        FIRST_FILE.put("Scott Adams's Pirate Adventure ROM", "PIRATE");
    }

    private static MainActivity activity;

    private interface OnActivity { void run(MainActivity a) throws Exception; }

    /** Runs on the main thread and waits for it, at most a minute: a main thread that
     *  never gets to it fails the test instead of holding the device until the timeout. */
    private static void onMain(OnActivity action) {
        final Throwable[] error = {null};
        final CountDownLatch done = new CountDownLatch(1);
        new Handler(Looper.getMainLooper()).post(() -> {
            try {
                action.run(activity);
            } catch (Throwable e) {
                error[0] = e;
            } finally {
                done.countDown();
            }
        });
        try {
            if (!done.await(60, TimeUnit.SECONDS))
                hung("the main thread did not run a step within 60 s");
        } catch (InterruptedException e) {
            throw new AssertionError(e);
        }
        if (error[0] instanceof AssertionError) throw (AssertionError) error[0];
        if (error[0] != null) throw new AssertionError(error[0]);
    }

    // Per-module watchdog. A failing assertion cannot end the test while the main
    // thread is stuck (ActivityScenario.close() waits for it), so a hang logs where
    // the test was and what the main thread is doing, then ends the process: the
    // instrumentation reports a crash at once instead of holding the device.
    private static volatile String step = "start";
    private static volatile long deadline = Long.MAX_VALUE;

    private static void step(String what, long seconds) {
        step = what;
        deadline = System.currentTimeMillis() + seconds * 1000;
        Log.i(TAG, "STEP " + what + " | " + draws());
    }

    /** The view's draws so far and their time: a hang that keeps the main thread drawing shows here. */
    private static String draws() {
        return "draws " + MainScreenView.drawCount + ", " + MainScreenView.drawNanos / 1000000 + " ms; "
                + LargeScreen.counters();
    }

    private static void hung(String why) {
        String before = draws();
        try { Thread.sleep(2000); } catch (InterruptedException ignored) { }
        StringBuilder text = new StringBuilder("HUNG " + why + " | step: " + step
                + " | " + before + ", 2 s later " + draws() + " | main thread:");
        for (StackTraceElement e : Looper.getMainLooper().getThread().getStackTrace())
            text.append("\n    at ").append(e);
        Log.e(TAG, text.toString());
        for (Map.Entry<Thread, StackTraceElement[]> t : Thread.getAllStackTraces().entrySet()) {
            StringBuilder other = new StringBuilder("THREAD " + t.getKey().getName() + " " + t.getKey().getState());
            for (StackTraceElement e : t.getValue()) other.append("\n    at ").append(e);
            Log.e(TAG, other.toString());
        }
        // SIGQUIT: ART writes every thread's stack, native frames included, to /data/anr;
        // the session reads it, and debuggerd's, in the 30 s before the process ends
        android.os.Process.sendSignal(android.os.Process.myPid(), 3);
        Thread picture = new Thread(() -> shot("hung"));        // at most 5 s: it must not hang too
        picture.setDaemon(true);
        picture.start();
        try { picture.join(5000); Thread.sleep(30000); } catch (InterruptedException ignored) { }
        android.os.Process.killProcess(android.os.Process.myPid());
    }

    private static void startWatchdog() {
        Thread dog = new Thread(() -> {
            while (true) {
                try { Thread.sleep(1000); } catch (InterruptedException e) { return; }
                if (System.currentTimeMillis() > deadline)
                    hung("no progress within the step's time limit");
            }
        }, "module-watchdog");
        dog.setDaemon(true);
        dog.start();
    }

    /** The toolbar's Save, and its wait: with the HP-71B running, the app switches it
     *  off, changes the modules while it sleeps and switches it on (PortSettingsFragment.OnSave).
     *  The test leaves the calculator on, so that this path is the one tested. */
    private static void save() throws Exception {
        onMain(a -> call(fragment(), "OnSave", new Class<?>[]{}));
        final boolean[] open = {true};
        for (long t0 = System.currentTimeMillis(); open[0] && System.currentTimeMillis() - t0 < 20000; ) {
            Thread.sleep(250);
            onMain(a -> open[0] = fragment().isAdded());
        }
        assertTrue("Save closed Port Configuration", !open[0]);
    }

    /** Presses the button with this id in a window of the app, as LargeScreenResumeTest does. */
    private static boolean pressDialogButton(int id) {
        final boolean[] pressed = {false};
        onMain(a -> {
            Class<?> global = Class.forName("android.view.WindowManagerGlobal");
            Object instance = global.getMethod("getInstance").invoke(null);
            Field field = global.getDeclaredField("mViews");
            field.setAccessible(true);
            @SuppressWarnings("unchecked")
            List<android.view.View> views = new ArrayList<>((List<android.view.View>) field.get(instance));
            for (int i = views.size() - 1; i >= 0 && !pressed[0]; --i) {
                android.view.View button = views.get(i).findViewById(id);
                if (button != null && button.isShown() && button.isEnabled()) pressed[0] = button.performClick();
            }
        });
        return pressed[0];
    }

    /** Types text. keyTap() reports a key the ROM did not scan within its wait (the ROM is still
     *  busy, as just after ON); such a key usually lands a little later. So the test waits for its
     *  echo on the screen, and presses it again only if none comes within 3 s. */
    private static void type(String text) throws InterruptedException {
        for (char c : text.toCharArray()) {
            boolean landed = false;
            for (int attempt = 0; attempt < 3 && !landed; ++attempt) {
                final String before = screen();
                final boolean[] taken = {false};
                onMain(a -> {
                    VirtualKeyMapper.MappedKey k = VirtualKeyMapper.resolve(c);
                    assertNotNull("key for " + (int) c, k);
                    taken[0] = NativeLib.keyTap(k.vk, k.shift);
                });
                landed = taken[0];
                for (long end = System.currentTimeMillis() + 3000; !landed && System.currentTimeMillis() < end; Thread.sleep(100))
                    landed = !screen().equals(before);
            }
            assertTrue("key " + (int) c + " '" + c + "' neither taken nor echoed", landed);
            Thread.sleep(80);
        }
    }

    private static void attn() throws InterruptedException {
        onMain(a -> NativeLib.keyTap(0x1B, false));       // Esc: the ON key, ATTN
        Thread.sleep(400);
    }

    private interface Condition { boolean met() throws Exception; }

    /** Polls instead of sleeping a fixed time; true once met, false after ms. The condition runs
     *  on the test thread (screen() and onMain() post to the main thread and wait for it). */
    private static boolean waitFor(long ms, Condition condition) throws Exception {
        for (long end = System.currentTimeMillis() + ms; System.currentTimeMillis() < end; Thread.sleep(100))
            if (condition.met()) return true;
        return false;
    }

    /** A condition read on the main thread. */
    private static boolean onMainTrue(Condition condition) {
        final boolean[] met = {false};
        onMain(a -> met[0] = condition.met());
        return met[0];
    }

    /** The calculator runs and is on: after Save switched it off, the app presses ON once it runs again. */
    private static void waitRunning() throws Exception {
        assertTrue("the calculator runs and is on", waitFor(10000,
                () -> NativeLib.getState() == 0 /*SM_RUN*/ && PortSettingsFragment.calculatorOffState() == 0));
        Thread.sleep(500);                                // ON handled: the firmware takes keys
    }

    /** Port Configuration is open and laid out. Its first layout delivers the port spinner's
     *  selection, which sets the port to Port1 and shows it; the test chooses its port after that,
     *  so it waits for the layout and a few frames after it. */
    private static void waitPortConfiguration() throws Exception {
        assertTrue("Port Configuration laid out", waitFor(10000, () -> onMainTrue(() -> {
            PortSettingsFragment f = fragment();
            return f != null && f.isAdded() && f.getView() != null && f.getView().isLaidOut();
        })));
        final CountDownLatch frames = new CountDownLatch(10);
        final android.view.Choreographer.FrameCallback[] each = {null};
        each[0] = t -> { frames.countDown(); if (frames.getCount() > 0) android.view.Choreographer.getInstance().postFrameCallback(each[0]); };
        onMain(a -> android.view.Choreographer.getInstance().postFrameCallback(each[0]));
        assertTrue("10 frames", frames.await(10, TimeUnit.SECONDS));
    }

    private static String screen() {
        final String[] text = {null};
        onMain(a -> text[0] = LargeScreen.screenText());
        return text[0] == null ? "" : text[0];
    }

    /** The last non-empty rows of the loop display (the screen without its last row). */
    private static String lastRows(int n) {
        String[] rows = screen().split("\n", -1);
        List<String> kept = new ArrayList<>();
        for (int i = 0; i < rows.length - 1; i++)
            if (!rows[i].trim().isEmpty()) kept.add(rows[i].replaceAll("\\s+$", ""));
        return String.join(" | ", kept.subList(Math.max(0, kept.size() - n), kept.size()));
    }

    private static void shot(String name) {
        Bitmap bitmap = InstrumentationRegistry.getInstrumentation().getUiAutomation().takeScreenshot();
        File dir = new File(InstrumentationRegistry.getInstrumentation().getTargetContext().getExternalFilesDir(null), "modules");
        //noinspection ResultOfMethodCallIgnored
        dir.mkdirs();
        try (FileOutputStream out = new FileOutputStream(new File(dir, name + ".png"))) {
            bitmap.compress(Bitmap.CompressFormat.PNG, 100, out);
        } catch (java.io.IOException e) {
            Log.w(TAG, "screenshot " + name + ": " + e);
        }
    }

    private static PortSettingsFragment fragment() throws Exception {
        Field f = MainActivity.class.getDeclaredField("fragmentPortSettings");
        f.setAccessible(true);
        return (PortSettingsFragment) f.get(activity);
    }

    private static Object call(Object target, String name, Class<?>[] types, Object... args) throws Exception {
        Method m = PortSettingsFragment.class.getDeclaredMethod(name, types);
        m.setAccessible(true);
        return m.invoke(target, args);
    }

    /** The text of the list of the port in the open Port Configuration. */
    @SuppressWarnings("unchecked")
    private static List<String> portList(PortSettingsFragment f) throws Exception {
        Field items = PortSettingsFragment.class.getDeclaredField("listItems");
        items.setAccessible(true);
        return new ArrayList<>((List<String>) items.get(f));
    }

    /** Port Configuration, the test's port: empty it, add the module as Modules does, list it, Save. */
    private static List<String> plug(BundledModules.Module module, boolean pictures) throws Exception {
        return plug(module, pictures, -1);
    }

    /** As above, in this port when it is not -1 (the Diagnostic ROM: Port 1). */
    private static List<String> plug(BundledModules.Module module, boolean pictures, int into) throws Exception {
        onMain(a -> {
            Method m = MainActivity.class.getDeclaredMethod("OnPortConfiguration");
            m.setAccessible(true);
            m.invoke(a);
        });
        waitPortConfiguration();
        final List<String> listed = new ArrayList<>();
        onMain(a -> {
            PortSettingsFragment f = fragment();
            int target = into >= 0 ? into : -1;
            if (target < 0 && port < 0) {                   // never a port the calculator uses (HP-IL)
                for (int p : new int[]{2, 3, 4, 5, 1})
                    if (port < 0 && PortSettingsFragment.getPortCfgInteger(p, 0, 15 /*PORT_DATA_EXIST*/) <= 0)
                        port = p;
                assertTrue("an empty port", port > 0);
                Log.i(TAG, "modules go into port " + port);
            }
            if (target < 0) target = port;
            Field act = PortSettingsFragment.class.getDeclaredField("nActPort");
            act.setAccessible(true);
            act.setInt(f, target);
            PortSettingsFragment.configModuleDelete(target, -1);   // the previous module out
            call(f, "ShowPortConfig", new Class<?>[]{int.class}, target);
            if (pictures) call(f, "OnIncludedModules", new Class<?>[]{});
        });
        if (pictures) {
            Thread.sleep(600);
            shot("modules-list");
            onMain(a -> {                                   // close the list, then add as its choice does
                Class<?> global = Class.forName("android.view.WindowManagerGlobal");
                Object instance = global.getMethod("getInstance").invoke(null);
                Field field = global.getDeclaredField("mViews");
                field.setAccessible(true);
                @SuppressWarnings("unchecked")
                List<android.view.View> views = (List<android.view.View>) field.get(instance);
                android.view.View top = views.get(views.size() - 1);
                top.dispatchKeyEvent(new android.view.KeyEvent(android.view.KeyEvent.ACTION_DOWN, android.view.KeyEvent.KEYCODE_BACK));
                top.dispatchKeyEvent(new android.view.KeyEvent(android.view.KeyEvent.ACTION_UP, android.view.KeyEvent.KEYCODE_BACK));
            });
            Thread.sleep(400);
        }
        onMain(a -> {
            PortSettingsFragment f = fragment();
            call(f, "addIncludedModule", new Class<?>[]{BundledModules.Module.class}, module);
            listed.addAll(portList(f));
        });
        if (pictures) { Thread.sleep(300); shot("port-list-" + module.parts.get(0).file); }
        save();
        waitRunning();
        return listed;
    }

    /** After the test, ActivityScenario.close() included: a failure's time limit for close() must
     *  not end the process later, during another test. */
    @After
    public void stopWatchdog() {
        deadline = Long.MAX_VALUE;
    }

    @Test
    public void includedModulesAreNamedAndIdentified() throws Exception {
        Assume.assumeTrue("true".equals(InstrumentationRegistry.getArguments().getString("allowNewDocument")));
        try (ActivityScenario<MainActivity> scenario = ActivityScenario.launch(MainActivity.class)) {
          try {
            activity = null;
            // the resumed activity, not ActivityScenario.onActivity: that waits for the main thread to
            // be idle, which it never is while a calculator runs
            for (long end = System.currentTimeMillis() + 10000; activity == null && System.currentTimeMillis() < end; Thread.sleep(100))
                InstrumentationRegistry.getInstrumentation().runOnMainSync(() -> {
                    for (android.app.Activity r : androidx.test.runner.lifecycle.ActivityLifecycleMonitorRegistry.getInstance()
                            .getActivitiesInStage(androidx.test.runner.lifecycle.Stage.RESUMED))
                        if (r instanceof MainActivity) activity = (MainActivity) r;
                });
            assertNotNull("MainActivity resumed", activity);
            Thread.sleep(1000);
            pressDialogButton(android.R.id.button2);
            onMain(a -> {
                try {
                    Method m = MainActivity.class.getDeclaredMethod("newFileFromKML", String.class, String.class);
                    m.setAccessible(true);
                    m.invoke(a, "real71b-terminal.kml", null);
                } catch (ReflectiveOperationException e) {
                    throw new AssertionError(e);
                }
            });
            Thread.sleep(1000);
            pressDialogButton(android.R.id.button2);
            assertTrue("a Large Screen calculator", waitFor(10000, () -> onMainTrue(() -> NativeLib.isDocumentAvailable() && LargeScreen.isActive())));
            waitRunning();
            attn();

            startWatchdog();
            List<String> failures = new ArrayList<>();
            boolean first = true;
            int plugged = 0;
            List<BundledModules.Module> included = BundledModules.available(Arrays.asList(activity.getAssets().list("calculators")));
            for (BundledModules.Module module : included) {
                if (module.parts.get(0).type == BundledModules.TYPE_HPIL)
                    continue;                                // below: the Large Screen calculator has it already
                plugged++;
                step(module.name + ": plug and Save", 60);      // each module: its own time limit
                List<String> listed = plug(module, first || module.parts.size() > 1);
                step(module.name + ": CAT and VER$", 60);
                first = false;
                attn();
                // VER$ first: its answer comes once the firmware has configured the modules after ON
                type("VER$\n");
                waitFor(6000, () -> lastRows(1).contains("HP71:"));
                Thread.sleep(300);                           // the whole VER$ line
                String ver = lastRows(1);
                attn();
                String want = FIRST_FILE.get(module.name);
                type("CAT :PORT(" + port + ")\n");
                waitFor(6000, () -> want != null && lastRows(3).contains(want));
                String cat = lastRows(3);
                Log.i(TAG, "MODULE " + module.name + " || from " + module.source + " || port list " + listed
                        + " || CAT :PORT(" + port + ") " + cat + " || VER$ " + ver);
                shot("module-" + module.parts.get(0).file);
                boolean named = !listed.isEmpty();
                for (String line : listed) named &= line.contains("\"" + module.name + "\"");
                if (!named || listed.size() != module.parts.size())
                    failures.add(module.name + ": port list " + listed);
                if (want == null || !cat.contains(want))
                    failures.add(module.name + ": CAT shows " + cat);
            }
            // HP-IL: the Large Screen calculator's own module
            step("HP-IL: VER$", 60);
            attn();
            type("VER$\n");
            waitFor(4000, () -> lastRows(1).contains("HPIL:"));
            String ver = lastRows(1);
            Log.i(TAG, "MODULE HP 82401A HP-IL Interface || the Large Screen calculator's || VER$ " + ver);
            if (!ver.contains("HPIL:"))
                failures.add("HP-IL: VER$ " + ver);
            step("Math Pac: new calculator, plug, remove", 120);
            onMain(a -> NativeLib.onFileClose());

            // The Math Pac in Port 1 of a plain HP-71B, and out again: the HP-71B calculates as before.
            onMain(a -> {
                Method m = MainActivity.class.getDeclaredMethod("newFileFromKML", String.class, String.class);
                m.setAccessible(true);
                m.invoke(a, "real71b-adaptive.kml", null);
            });
            Thread.sleep(1000);
            pressDialogButton(android.R.id.button2);
            waitFor(10000, NativeLib::isDocumentAvailable);
            waitRunning();
            attn();
            BundledModules.Module math = null;
            for (BundledModules.Module module : included) if (module.name.equals("HP 82480A Math Pac")) math = module;
            assertNotNull("the Math Pac is included", math);
            List<String> listed = plug(math, true, 1);
            Thread.sleep(1500);
            shot("math-1-port1");
            Log.i(TAG, "MODULE " + math.name + " || from " + math.source + " || port 1 list " + listed);
            if (listed.size() != 1 || !listed.get(0).startsWith("ROM") || !listed.get(0).contains("\"" + math.name + "\""))
                failures.add(math.name + ": port list " + listed);
            onMain(a -> {
                Method m = MainActivity.class.getDeclaredMethod("OnPortConfiguration");
                m.setAccessible(true);
                m.invoke(a);
            });
            waitPortConfiguration();
            onMain(a -> PortSettingsFragment.configModuleDelete(1, -1));
            save();                                          // off, Port 1 empty, on: the HP-71B again
            waitRunning();
            shot("math-2-removed");
            attn();
            type("1+1\n");
            Thread.sleep(3000);
            shot("math-3-on-then-1+1");
            onMain(a -> {
                assertEquals(1, NativeLib.onFileSaveAs(SavedState.newFile(a, "modules.e71")));
                assertEquals("1+1 after the module was removed", "2", SavedState.display(SavedState.save(a)));
            });
            onMain(a -> NativeLib.onFileClose());                   // the test document is not kept
            deadline = Long.MAX_VALUE;
            assertEquals("failures", new ArrayList<String>(), failures);
            assertEquals("modules plugged: FORTH/Assembler and Math", 2, plugged);
          } catch (Throwable t) {
            failed(t);
            throw t;
          }
        }
    }

    /** A failure is logged at once, with the screen: ActivityScenario.close() then waits for
     *  the main thread to go idle, and while the Large Screen repaints it never does (a pending
     *  frame keeps the idle handlers from running), so the failure would be reported only
     *  when the watchdog ends the process. */
    private static void failed(Throwable t) {
        String screen;
        try { screen = lastRows(8); } catch (Throwable e) { screen = "(no screen: " + e + ")"; }
        Log.e(TAG, "FAILED at step: " + step + " | state " + NativeLib.getState()
                + " | screen: " + screen + " | " + draws(), t);
        step = "close() after the failure at " + step + ": " + t;
        deadline = System.currentTimeMillis() + 15000;
    }
}
