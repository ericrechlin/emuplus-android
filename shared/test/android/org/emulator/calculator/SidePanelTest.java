package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.os.SystemClock;
import android.view.MenuItem;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;

import androidx.fragment.app.Fragment;
import androidx.fragment.app.FragmentActivity;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import com.google.android.material.navigation.NavigationView;
import com.google.android.material.tabs.TabLayout;

import org.junit.After;
import org.junit.Assume;
import org.junit.Before;
import org.junit.Rule;
import org.junit.rules.TestName;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.io.File;
import java.io.FileOutputStream;
import java.lang.reflect.Field;
import java.lang.reflect.Method;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/** The side panel and the animated printer, in the Emu28+, Emu42+ and Emu48+ test builds. Pictures go to the app's external files/shots. */
@RunWith(AndroidJUnit4.class)
public class SidePanelTest {
    private Instrumentation instrumentation;
    private FragmentActivity activity;
    private boolean before, beforeLeft;
    @Rule public final TestName test = new TestName();

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    @Before public void start() throws Exception {
        instrumentation = InstrumentationRegistry.getInstrumentation();
        Assume.assumeTrue("the HP-71B has no infrared printer", !Family.is71());
        before = EmuApplication.getSettings().getBoolean("settings_side_panel", false);
        // the width the last test dragged the splitter to is not this test's start
        instrumentation.getTargetContext().getSharedPreferences("side-panel", android.content.Context.MODE_PRIVATE).edit().clear().commit();
        beforeLeft = EmuApplication.getSettings().getBoolean("settings_side_panel_left", false);
        EmuApplication.getSettings().putBoolean("settings_side_panel_left", false);
        // a calculator starts once per test: the setting has to be there first
        EmuApplication.getSettings().putBoolean("settings_side_panel", !test.getMethodName().startsWith("offByDefault"));
        Intent launch = new Intent().setClassName(instrumentation.getTargetContext().getPackageName(),
                Family.is28() ? "org.emulator.twenty.eight.MainActivity" : Family.is42()
                        ? "org.emulator.forty.two.MainActivity" : "org.emulator.forty.eight.MainActivity");
        launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        activity = (FragmentActivity) instrumentation.startActivitySync(launch);
        await("a calculator is open", () -> NativeLib.isDocumentAvailable());
        SystemClock.sleep(1500);
    }

    @After public void finish() throws Exception {
        EmuApplication.getSettings().putBoolean("settings_side_panel", before);
        EmuApplication.getSettings().putBoolean("settings_side_panel_left", beforeLeft);
        if (activity != null) ui(() -> { activity.finish(); return null; });
    }

    private void await(String what, Callable<Boolean> condition) throws Exception {
        long deadline = SystemClock.uptimeMillis() + 30000;
        while (!ui(condition)) {
            assertTrue(what, SystemClock.uptimeMillis() < deadline);
            SystemClock.sleep(100);
        }
    }

    private void awaitTabs(String what, Callable<Boolean> condition) throws Exception {
        try {
            await(what, condition);
        } catch (AssertionError failed) {
            picture("failed");
            throw new AssertionError(what + "; tabs '" + ui(this::tabs) + "', model " + (char) NativeLib.getCurrentModel()
                    + ", title " + NativeLib.getKMLTitle(), failed);
        }
    }

    private static <T> void collect(View view, Class<T> type, List<T> out) {
        if (type.isInstance(view) && view.isShown()) out.add(type.cast(view));
        if (view instanceof ViewGroup) {
            ViewGroup group = (ViewGroup) view;
            for (int i = 0; i < group.getChildCount(); i++) collect(group.getChildAt(i), type, out);
        }
    }

    private <T> T shown(Class<T> type) {
        List<T> out = new ArrayList<>();
        collect(activity.getWindow().getDecorView(), type, out);
        return out.isEmpty() ? null : out.get(0);
    }

    /** The titles of the side panel's tabs, the selected one marked with a star; "" without a panel. */
    private String tabs() {
        TabLayout layout = null;
        List<TabLayout> all = new ArrayList<>();
        collect(activity.getWindow().getDecorView(), TabLayout.class, all);
        for (TabLayout t : all) if (t.getTabCount() > 0 && t.getTabAt(0).getTag() instanceof Integer) layout = t;
        if (layout == null) return "";
        StringBuilder out = new StringBuilder();
        for (int i = 0; i < layout.getTabCount(); i++)
            out.append(layout.getTabAt(i).getText()).append(i == layout.getSelectedTabPosition() ? "*" : "").append('|');
        return out.toString();
    }

    private void open(String kml) throws Exception {
        final Throwable[] error = {null};
        instrumentation.runOnMainSync(() -> {
            try {
                String folder = null;
                Class<?> type = activity.getClass();
                try {
                    java.lang.reflect.Method extract = type.getDeclaredMethod("extractKMLScripts");
                    extract.setAccessible(true);
                    extract.invoke(activity);
                    Field list = type.getDeclaredField("kmlScripts");
                    list.setAccessible(true);
                    for (Object item : (List<?>) list.get(activity)) {
                        if (!kml.equals(item.getClass().getField("filename").get(item))) continue;
                        folder = (String) item.getClass().getField("folder").get(item);
                        for (java.lang.reflect.Method m : type.getDeclaredMethods())
                            if (m.getName().equals("prepareSkin") && m.getParameterTypes().length == 1) {
                                m.setAccessible(true);
                                m.invoke(activity, item);
                            }
                        break;
                    }
                } catch (NoSuchMethodException | NoSuchFieldException none) { /* this family opens a bundled face by name */ }
                for (java.lang.reflect.Method m : type.getDeclaredMethods()) {
                    Class<?>[] p = m.getParameterTypes();
                    boolean two = m.getName().equals("createCalculator") && p.length == 2;
                    boolean three = m.getName().equals("newFileFromKML") && p.length == 3 && p[2] == boolean.class;
                    if (!two && !three) continue;
                    m.setAccessible(true);
                    if (two) m.invoke(activity, kml, folder); else m.invoke(activity, kml, folder, false);
                    return;
                }
                error[0] = new IllegalStateException("no new-calculator method in " + type);
            } catch (Throwable x) { error[0] = x; }
        });
        if (error[0] != null) throw new AssertionError(error[0]);
        await(kml + " is open", () -> NativeLib.isDocumentAvailable()
                && kml.equals(KmlChoice.fileName(NativeLib.getCurrentKml())));
        SystemClock.sleep(2000);
    }

    private void choose(String id) throws Exception {
        ui(() -> {
            NavigationView menu = shownMenu(activity.getWindow().getDecorView());
            MenuItem item = menu.getMenu().findItem(activity.getResources().getIdentifier(id, "id", activity.getPackageName()));
            return ((NavigationView.OnNavigationItemSelectedListener) activity).onNavigationItemSelected(item);
        });
        SystemClock.sleep(700);
    }

    private static NavigationView shownMenu(View view) {
        if (view instanceof NavigationView) return (NavigationView) view;
        if (view instanceof ViewGroup)
            for (int i = 0; i < ((ViewGroup) view).getChildCount(); i++) {
                NavigationView found = shownMenu(((ViewGroup) view).getChildAt(i));
                if (found != null) return found;
            }
        return null;
    }

    /** What the calculator does when it prints: bytes arrive from the emulator's thread. */
    private void print(String text) throws Exception {
        Method send = activity.getClass().getMethod("sendByteUdp", int.class);
        for (char c : text.toCharArray()) send.invoke(activity, (int) c);
    }

    private void tap(PrinterPaperView view, float x, float y) throws Exception {
        ui(() -> {
            float unit = Math.min(view.getWidth(), view.getHeight() * 800 / 1644) / 800f;
            float left = (view.getWidth() - unit * 800) / 2, top = view.pictureForTest()[1];
            for (int action : new int[]{MotionEvent.ACTION_DOWN, MotionEvent.ACTION_UP}) {
                long now = SystemClock.uptimeMillis();
                MotionEvent event = MotionEvent.obtain(now, now, action, left + x * unit, top + y * unit, 0);
                view.dispatchTouchEvent(event);
                event.recycle();
            }
            return null;
        });
    }

    private void picture(String name) throws Exception {
        instrumentation.waitForIdleSync();
        SystemClock.sleep(500);
        Bitmap screen = instrumentation.getUiAutomation().takeScreenshot();
        File folder = new File(activity.getExternalFilesDir(null), "shots");
        folder.mkdirs();
        try (FileOutputStream out = new FileOutputStream(new File(folder, name + ".png"))) {
            screen.compress(Bitmap.CompressFormat.PNG, 90, out);
        }
    }

    @Test public void panelShowsWhatTheCalculatorHas() throws Exception {
        Assume.assumeTrue(Family.is42());
        open("real10b-adaptive.kml");           // no printer, but it has registers
        awaitTabs("Stack and Registers only", () -> tabs().equals("Registers*|"));
        open("real28s-adaptive.kml");           // a printer, no registers
        awaitTabs("printer only", () -> tabs().equals("Printer*|"));
        open("real42s-adaptive.kml");
        awaitTabs("both", () -> tabs().startsWith("Printer") && tabs().contains("Registers"));

        choose("nav_registers");
        assertTrue(ui(this::tabs), ui(this::tabs).contains("Registers*"));
        Fragment registers = activity.getSupportFragmentManager().findFragmentByTag("side-panel");
        assertTrue(registers instanceof RegistersFragment);
        await("the stack", () -> ((RegistersFragment) registers).shownText().contains("X:"));
        picture("registers");
        assertTrue("no dialog", activity.getSupportFragmentManager().findFragmentByTag("registers") == null);

        choose("nav_show_printer");
        assertTrue(ui(this::tabs), ui(this::tabs).startsWith("Printer*"));
        await("the animated printer", () -> shown(PrinterPaperView.class) != null);
        PrinterPaperView paper = ui(() -> shown(PrinterPaperView.class));
        SystemClock.sleep(500);
        int start = ui(() -> paper.paperBoundsForTest()[1] - paper.paperBoundsForTest()[0]);
        print("PRINTED BY THE TEST\n SECOND LINE\n THIRD LINE\n");
        SystemClock.sleep(250);
        assertTrue("the head is at work", ui(paper::movingForTest));
        picture("printing");
        await("the head stops", () -> !paper.movingForTest());
        int printed = ui(() -> paper.paperBoundsForTest()[1] - paper.paperBoundsForTest()[0]);
        assertTrue("the paper came out: " + start + " to " + printed, printed > start);
        picture("printed");

        tap(paper, PrinterPaperView.ADVANCE.centerX(), PrinterPaperView.ADVANCE.centerY());
        await("the paper advanced", () -> paper.paperBoundsForTest()[1] - paper.paperBoundsForTest()[0] > printed);
        await("the head stops", () -> !paper.movingForTest());
        tap(paper, PrinterPaperView.SWITCH.centerX(), PrinterPaperView.SWITCH.centerY());
        SystemClock.sleep(500);
        int off = ui(() -> paper.paperBoundsForTest()[0]);
        print("LOST\n");
        SystemClock.sleep(1500);
        assertEquals("a printer that is off prints nothing", off, (int) ui(() -> paper.paperBoundsForTest()[0]));
        picture("off");
        tap(paper, PrinterPaperView.SWITCH.centerX(), PrinterPaperView.SWITCH.centerY());
        print("BACK\n");
        await("it prints again", () -> paper.paperBoundsForTest()[0] < off);
    }

    private static String printerFace() {
        return Family.is28() ? "real28c-adaptive.kml" : Family.is42() ? "real42s-adaptive.kml" : "real48gx-adaptive.kml";
    }

    private static boolean found(View view, String text) {
        if (view instanceof android.widget.TextView
                && text.contentEquals(((android.widget.TextView) view).getText())) return view.isShown();
        if (view instanceof ViewGroup)
            for (int i = 0; i < ((ViewGroup) view).getChildCount(); i++)
                if (found(((ViewGroup) view).getChildAt(i), text)) return true;
        return false;
    }

    /** The view with this content description; with a tag, the one that has it ("printer-tabs", "printer-menu"). */
    private static View described(View view, String description) {
        if (description == null ? "printer-tabs".equals(view.getTag()) : description.startsWith("tag:") ? description.substring(4).equals(view.getTag())
                : description.contentEquals(String.valueOf(view.getContentDescription()))) return view;
        if (view instanceof ViewGroup)
            for (int i = 0; i < ((ViewGroup) view).getChildCount(); i++) {
                View found = described(((ViewGroup) view).getChildAt(i), description);
                if (found != null) return found;
            }
        return null;
    }

    private static void slide(View view, float x, float y, float dx, float dy) {
        long now = SystemClock.uptimeMillis();
        int[] actions = {MotionEvent.ACTION_DOWN, MotionEvent.ACTION_MOVE, MotionEvent.ACTION_UP};
        for (int i = 0; i < actions.length; i++) {
            MotionEvent event = MotionEvent.obtain(now, now, actions[i], i == 0 ? x : x + dx, i == 0 ? y : y + dy, 0);
            view.dispatchTouchEvent(event);
            event.recycle();
        }
    }

    private Bitmap drawn(View view) throws Exception {
        return ui(() -> {
            Bitmap out = Bitmap.createBitmap(view.getWidth(), view.getHeight(), Bitmap.Config.ARGB_8888);
            view.draw(new android.graphics.Canvas(out));
            return out;
        });
    }

    @Test public void sharedGraphicPrintsOnWhitePaper() throws Exception {
        PrinterSimulator printer = new PrinterSimulator();
        printer.write('7');
        android.graphics.Bitmap page = printer.getImage();
        android.graphics.Bitmap crop = android.graphics.Bitmap.createBitmap(page.getWidth(), printer.getPaperHeight(),
                android.graphics.Bitmap.Config.ARGB_8888);
        new android.graphics.Canvas(crop).drawBitmap(page, 0, 0, null);
        java.io.ByteArrayOutputStream png = new java.io.ByteArrayOutputStream();
        assertTrue(crop.compress(android.graphics.Bitmap.CompressFormat.PNG, 90, png));
        android.graphics.Bitmap decoded = android.graphics.BitmapFactory.decodeByteArray(png.toByteArray(), 0, png.size());
        crop.eraseColor(android.graphics.Color.WHITE);
        new android.graphics.Canvas(crop).drawBitmap(decoded, 0, 0, null);
        int dots = 0;
        for (int y = 0; y < crop.getHeight(); y++)
            for (int x = 0; x < crop.getWidth(); x++)
                if (crop.getPixel(x, y) == android.graphics.Color.BLACK) dots++;
        assertTrue("black ink on white paper", dots > 0);
    }

    @Test public void longPrintoutAndSplitter() throws Exception {
        open(printerFace());
        await("the panel", () -> tabs().startsWith("Printer"));
        choose("nav_show_printer");
        await("the animated printer", () -> shown(PrinterPaperView.class) != null);
        PrinterPaperView paper = ui(() -> shown(PrinterPaperView.class));
        SystemClock.sleep(500);
        ui(() -> {
            ViewGroup inner = (ViewGroup) described(activity.getWindow().getDecorView(), null);
            assertTrue("the printer's tabs", inner != null && inner.getChildCount() == 3);
            for (int i = 0; i < 3; i++) {
                View tab = inner.getChildAt(i);
                android.graphics.Rect seen = new android.graphics.Rect();
                assertTrue(tab.getGlobalVisibleRect(seen));
                assertEquals("tab " + i + " is shown whole", tab.getWidth(), seen.width());
                assertTrue("tab " + i + " is wide enough to tap", tab.getWidth() >= 24 * activity.getResources().getDisplayMetrics().density);
            }
            assertTrue("the menu button", described(activity.getWindow().getDecorView(), "tag:printer-menu").isShown());
            return null;
        });
        StringBuilder text = new StringBuilder();
        for (int i = 1; i <= 60; i++) text.append("LINE ").append(i).append('\n');
        print(text.toString());
        SystemClock.sleep(500);
        await("the head stops", () -> !paper.movingForTest());
        SystemClock.sleep(500);
        picture("long");
        Bitmap end = drawn(paper);
        ui(() -> {
            float unit = Math.min(paper.getWidth(), paper.getHeight() * 800 / 1644) / 800f;
            slide(paper, paper.getWidth() / 2f, paper.pictureForTest()[1] + 200 * unit, 0, 500 * unit);
            return null;
        });
        SystemClock.sleep(500);
        picture("scrolled");
        assertFalse("a drag on the paper scrolls back", end.sameAs(drawn(paper)));

        View splitter = ui(() -> described(activity.getWindow().getDecorView(), "Side panel splitter"));
        int width = ui(paper::getWidth);
        ui(() -> { slide(splitter, 5, 50, -150, 0); return null; });
        await("a wider panel", () -> paper.getWidth() > width);
        SystemClock.sleep(700);
        picture("wide");

        ui(() -> described(activity.getWindow().getDecorView(), "tag:printer-menu").performClick());
        SystemClock.sleep(700);
        picture("menu");
    }

    /** Changes a setting the way the settings screen does when it is closed: the key is stored, then the activity is told. */
    private void change(String key, boolean value) throws Exception {
        ui(() -> {
            EmuApplication.getSettings().putBoolean(key, value);
            java.lang.reflect.Method update = activity.getClass().getDeclaredMethod("updateFromPreferences", String.class, boolean.class);
            update.setAccessible(true);
            update.invoke(activity, key, true);
            return null;
        });
    }

    /** The window's own background, which the printer and the other tools are drawn on. */
    private int themeBackground() {
        android.util.TypedValue background = new android.util.TypedValue();
        activity.getTheme().resolveAttribute(android.R.attr.colorBackground, background, true);
        return background.data;
    }

    private int centerX(View view) {
        int[] at = new int[2];
        view.getLocationOnScreen(at);
        return at[0] + view.getWidth() / 2;
    }

    @Test public void theCalculatorFollowsTheTheme() throws Exception {
        open(printerFace());
        await("the panel", () -> tabs().startsWith("Printer"));
        MainScreenView calculator = ui(() -> shown(MainScreenView.class));
        assertEquals("with the panel the calculator's background is the panel's", themeBackground(), (int) ui(calculator::getBackgroundColor));
        picture("theme-background");
        // without the panel it is the theme's too, not black
        change("settings_side_panel", false);
        await("no panel", () -> tabs().isEmpty());
        assertEquals(themeBackground(), (int) ui(calculator::getBackgroundColor));
        SystemClock.sleep(500);
        picture("theme-background-no-panel");
        // what is drawn behind the face is that color: the picture the emulator paints is transparent where
        // the face is, so no black rectangle is left around the calculator
        Bitmap seen = drawn(calculator);
        int theme = 0;
        for (int y = 0; y < seen.getHeight(); y += 4)
            for (int x = 0; x < seen.getWidth(); x += 4)
                if (seen.getPixel(x, y) == themeBackground()) theme++;
        assertTrue("the area around the face is the theme's background, not black: " + theme + " samples", theme > 50);
        assertEquals("the corner", themeBackground(), seen.getPixel(2, 2));
        // the user can still ask for black
        ui(() -> { calculator.setBackgroundFallbackColor(2); return null; });
        assertEquals(0xFF000000, (int) ui(calculator::getBackgroundColor));
        ui(() -> { calculator.setBackgroundFallbackColor(0); return null; });
    }

    /** A finger from the left edge of the window, startDp from it, a third of the way across, as the touchscreen gives it to the activity. */
    private void swipeFromTheLeftEdge(float startDp) throws Exception {
        android.util.DisplayMetrics screen = activity.getResources().getDisplayMetrics();
        float y = screen.heightPixels / 2f, x0 = Math.max(1, startDp * screen.density);
        long start = SystemClock.uptimeMillis();
        for (int i = 0; i <= 12; i++) {
            int action = i == 0 ? MotionEvent.ACTION_DOWN : i == 12 ? MotionEvent.ACTION_UP : MotionEvent.ACTION_MOVE;
            float x = x0 + i * screen.widthPixels / 3f / 12;
            long now = start + i * 25;
            ui(() -> {
                MotionEvent event = MotionEvent.obtain(start, now, action, x, y, 0);
                activity.dispatchTouchEvent(event);
                event.recycle();
                return null;
            });
            SystemClock.sleep(25);
        }
    }

    private boolean menuIsOpen() throws Exception {
        androidx.drawerlayout.widget.DrawerLayout drawer = activity.findViewById(
                activity.getResources().getIdentifier("drawer_layout", "id", activity.getPackageName()));
        return ui(() -> drawer.isDrawerOpen(androidx.core.view.GravityCompat.START));
    }

    @Test public void theMenuOpensFromTheLeftEdgeWhereverThePanelIs() throws Exception {
        open(printerFace());
        await("the panel", () -> tabs().startsWith("Printer"));
        change("settings_hide_button_menu", true);
        android.app.UiAutomation automation = instrumentation.getUiAutomation();
        StringBuilder failures = new StringBuilder();
        try {
            for (boolean landscape : new boolean[]{false, true})
                for (boolean left : new boolean[]{false, true}) {
                    change("settings_side_panel_left", left);
                    // landscape: the phone turned so that its top, with the camera, is on the left
                    automation.setRotation(landscape ? android.app.UiAutomation.ROTATION_FREEZE_90
                            : android.app.UiAutomation.ROTATION_FREEZE_0);
                    SystemClock.sleep(3000);
                    await("the panel", () -> tabs().startsWith("Printer"));
                    // from the very edge, and from 30 dp in, where the drawer's own edge (20 dp) has ended
                    for (float startDp : new float[]{0, 30}) {
                        String name = (landscape ? "landscape" : "portrait") + (left ? "-left" : "-right") + "-from" + (int) startDp;
                        swipeFromTheLeftEdge(startDp);
                        SystemClock.sleep(1000);
                        picture("menu-" + name);
                        if (!menuIsOpen()) failures.append(' ').append(name);
                        ui(() -> {
                            ((androidx.drawerlayout.widget.DrawerLayout) activity.findViewById(activity.getResources()
                                    .getIdentifier("drawer_layout", "id", activity.getPackageName()))).closeDrawers();
                            return null;
                        });
                        SystemClock.sleep(700);
                    }
                }
        } finally {
            change("settings_hide_button_menu", false);
            change("settings_side_panel_left", false);
            automation.setRotation(android.app.UiAutomation.ROTATION_UNFREEZE);
        }
        assertEquals("the side menu did not open from the left edge with:", "", failures.toString());
    }

    @Test public void thePrinterIsNotBlankWhileTheSplitterIsDragged() throws Exception {
        open(printerFace());
        await("the panel", () -> tabs().startsWith("Printer"));
        await("the animated printer", () -> shown(PrinterPaperView.class) != null);
        PrinterPaperView paper = ui(() -> shown(PrinterPaperView.class));
        SystemClock.sleep(800);
        // a new size, drawn at once, as the next frame of a drag would: it must show the printer, not an empty picture
        Bitmap frame = ui(() -> {
            paper.layout(paper.getLeft(), paper.getTop(), paper.getRight() - 40, paper.getBottom());
            Bitmap out = Bitmap.createBitmap(paper.getWidth(), paper.getHeight(), Bitmap.Config.ARGB_8888);
            paper.draw(new android.graphics.Canvas(out));
            return out;
        });
        int painted = 0;
        for (int y = 0; y < frame.getHeight(); y += 8)
            for (int x = 0; x < frame.getWidth(); x += 8)
                if (frame.getPixel(x, y) != 0) painted++;
        assertTrue("painted samples: " + painted, painted > frame.getWidth() * frame.getHeight() / 64 / 3);
    }

    @Test public void thePrinterIsCenteredLikeTheCalculator() throws Exception {
        open(printerFace());
        await("the panel", () -> tabs().startsWith("Printer"));
        await("the animated printer", () -> shown(PrinterPaperView.class) != null);
        PrinterPaperView paper = ui(() -> shown(PrinterPaperView.class));
        MainScreenView calculator = ui(() -> shown(MainScreenView.class));
        SystemClock.sleep(800);
        picture("printer-centered");
        float[] where = ui(paper::pictureForTest);
        float room = ui(() -> paper.getHeight() - where[3]);
        int[] paperAt = new int[2], calculatorAt = new int[2];
        ui(() -> { paper.getLocationInWindow(paperAt); calculator.getLocationInWindow(calculatorAt); return null; });
        float printerCenter = paperAt[1] + where[1] + where[3] / 2;
        float calculatorCenter = calculatorAt[1] + ui(calculator::getHeight) / 2f;
        if (room > 0 && where[1] > 0 && where[1] < room)
            assertEquals("the printer's center is the calculator's", calculatorCenter, printerCenter, 2f);
        else
            assertTrue("as near as it can get: top " + where[1] + " of room " + room, where[1] >= 0 && where[1] <= Math.max(0, room));
        // the picture sits clear of the top of the view when there is room, which it did not before
        if (room > 4) assertTrue("not at the top: " + where[1], where[1] > 0 || printerCenter > calculatorCenter);
    }

    /** One finger (from == to == 0) or two, one above the other, about a point that moves by dx, dy while their distance changes. */
    private void fingers(View view, float x, float y, float dx, float dy, float from, float to) throws Exception {
        fingers(view, x, y, dx, dy, from, to, 500);
    }

    private void fingers(View view, float x, float y, float dx, float dy, float from, float to, long pause) throws Exception {
        boolean two = from > 0;
        MotionEvent.PointerProperties[] ids = {new MotionEvent.PointerProperties(), new MotionEvent.PointerProperties()};
        MotionEvent.PointerCoords[] at = {new MotionEvent.PointerCoords(), new MotionEvent.PointerCoords()};
        for (int i = 0; i < 2; i++) {
            ids[i].id = i;
            ids[i].toolType = MotionEvent.TOOL_TYPE_FINGER;
            at[i].pressure = at[i].size = 1;
        }
        long start = SystemClock.uptimeMillis();
        int second = 1 << MotionEvent.ACTION_POINTER_INDEX_SHIFT;
        ui(() -> {
            for (int i = -2; i <= 22; i++) {
                if (!two && (i == -1 || i == 21)) continue;
                float part = Math.max(0, Math.min(20, i)) / 20f, half = (from + (to - from) * part) / 2;
                at[0].x = at[1].x = x + dx * part;
                at[0].y = y + dy * part - half;
                at[1].y = y + dy * part + half;
                int action = i == -2 ? MotionEvent.ACTION_DOWN : i == -1 ? MotionEvent.ACTION_POINTER_DOWN | second
                        : i == 21 ? MotionEvent.ACTION_POINTER_UP | second : i == 22 ? MotionEvent.ACTION_UP : MotionEvent.ACTION_MOVE;
                MotionEvent event = MotionEvent.obtain(start, start + (i + 2) * 8, action, two && i != -2 && i != 22 ? 2 : 1,
                        ids, at, 0, 0, 1, 1, 0, 0, android.view.InputDevice.SOURCE_TOUCHSCREEN, 0);
                view.dispatchTouchEvent(event);
                event.recycle();
            }
            return null;
        });
        SystemClock.sleep(pause);
    }

    /** What the printer's zoom has to do, in this view as it is on the screen now. */
    private void zoomThePrinter(PrinterPaperView paper, String name) throws Exception {
        float dp = activity.getResources().getDisplayMetrics().density;
        float width = ui(paper::getWidth), height = ui(paper::getHeight);
        float[] normal = ui(paper::pictureForTest);
        picture("zoom-" + name + "-1-normal");
        Bitmap before = drawn(paper);

        // out on the paper: about 2.5 times, and painted anew at that size
        fingers(paper, width / 2, height * 0.4f, 0, 0, 40 * dp, 250 * dp);
        float[] zoomed = ui(paper::pictureForTest);
        assertTrue(name + ": two fingers zoom in: " + zoomed[2] / normal[2], zoomed[2] / normal[2] > 1.5f && zoomed[2] / normal[2] <= 8);
        assertEquals("in proportion", zoomed[2] / normal[2], zoomed[3] / normal[3], 0.01f);
        assertTrue("sharp again after the zoom", ui(paper::scrollAndSharpnessForTest)[1] > normal[2]);
        assertEquals("the zoom scrolled no paper", 0, ui(paper::scrollAndSharpnessForTest)[0]);
        picture("zoom-" + name + "-2-zoomed");

        // one finger moves it, beyond the paper too, and never past an edge
        fingers(paper, width / 2, height / 2, -40 * dp, -60 * dp, 0, 0);
        float[] moved = ui(paper::pictureForTest);
        assertTrue(name + ": a finger moves it", moved[0] < zoomed[0] || moved[1] < zoomed[1]);
        fingers(paper, width / 2, height - 5, -9 * width, -9 * height, 0, 0);
        moved = ui(paper::pictureForTest);
        assertEquals("the right edge stops it", Math.min(moved[0], width - moved[2]), moved[0], 1);
        assertEquals("the bottom edge stops it", height - moved[3], moved[1], 1);
        picture("zoom-" + name + "-3-bottom");

        // the switch and the button are where they are drawn
        boolean on = ui(() -> printerOf(paper).isPowered());
        tapZoomed(paper, PrinterPaperView.SWITCH);
        assertEquals(name + ": the switch", !on, ui(() -> printerOf(paper).isPowered()));
        tapZoomed(paper, PrinterPaperView.SWITCH);
        assertEquals(on, ui(() -> printerOf(paper).isPowered()));
        int rows = ui(() -> printerOf(paper).getPosition()[0]);
        tapZoomed(paper, PrinterPaperView.ADVANCE);
        await(name + ": the paper advance", () -> printerOf(paper).getPosition()[0] > rows);
        await("the head stops", () -> !paper.movingForTest());

        // down: to the top of the picture, then back through the paper
        for (int i = 0; i < 9 && ui(paper::scrollAndSharpnessForTest)[0] == 0; i++)
            fingers(paper, width / 2, height * 0.3f, 0, height, 0, 0);
        assertEquals(name + ": the top of the picture", 0, ui(paper::pictureForTest)[1], 1);
        assertTrue(name + ": and on through the paper", ui(paper::scrollAndSharpnessForTest)[0] > 0);
        picture("zoom-" + name + "-4-paper-back");
        for (int i = 0; i < 9 && ui(paper::scrollAndSharpnessForTest)[0] > 0; i++)
            fingers(paper, width / 2, height * 0.3f, 0, -height, 0, 0);
        assertEquals(name + ": and up again", 0, ui(paper::scrollAndSharpnessForTest)[0]);

        // the most is eight times
        for (int i = 0; i < 4; i++) fingers(paper, width / 2, height / 2, 0, 0, 40 * dp, 300 * dp);
        assertEquals(name + ": eight times at most", 8, ui(paper::pictureForTest)[2] / normal[2], 0.01f);
        picture("zoom-" + name + "-5-most");

        // and back to the normal size by pinching in
        for (int i = 0; i < 8; i++) fingers(paper, width / 2, height / 2, 0, 0, 300 * dp, 40 * dp);
        org.junit.Assert.assertArrayEquals(name + ": the normal size and place again", normal, ui(paper::pictureForTest), 0);
        assertEquals("painted at the normal size", (int) normal[2], ui(paper::scrollAndSharpnessForTest)[1]);
        Bitmap after = drawn(paper);
        assertEquals(before.getWidth(), after.getWidth());

        // one finger: a tap, then a slide down zooms; neither the paper nor the picture moves before it does
        fingers(paper, width / 2, normal[1] + normal[3] * 0.2f, 0, 0, 0, 0, 0);
        fingers(paper, width / 2, normal[1] + normal[3] * 0.2f, 0, 45 * dp, 0, 0, 0);
        org.junit.Assert.assertArrayEquals(name + ": too short for a zoom", normal, ui(paper::pictureForTest), 0);
        assertEquals(name + ": and no scrolling", 0, ui(paper::scrollAndSharpnessForTest)[0]);
        SystemClock.sleep(500);
        fingers(paper, width / 2, normal[1] + normal[3] * 0.2f, 0, 0, 0, 0, 0);
        fingers(paper, width / 2, normal[1] + normal[3] * 0.2f, 0, 130 * dp, 0, 0, 500);
        assertTrue(name + ": tap and slide zooms", ui(paper::pictureForTest)[2] > 1.5f * normal[2]);
        assertEquals(name + ": and scrolls no paper", 0, ui(paper::scrollAndSharpnessForTest)[0]);
        fingers(paper, width / 2, height * 0.8f, 0, 0, 0, 0, 0);
        fingers(paper, width / 2, height * 0.8f, 0, -300 * dp, 0, 0, 500);
        org.junit.Assert.assertArrayEquals(name + ": the same way back", normal, ui(paper::pictureForTest), 0);

        // fingers that begin on the switch zoom, they do not switch
        float unit = normal[2] / 800f, half = 60 * dp;
        float sx = normal[0] + PrinterPaperView.SWITCH.centerX() * unit, sy = normal[1] + PrinterPaperView.SWITCH.centerY() * unit;
        fingers(paper, sx, sy + half / 2, 0, 0, half, 5 * half);
        assertTrue(name + ": a zoom from the switch", ui(paper::pictureForTest)[2] > normal[2]);
        assertEquals(name + ": is no switching", on, ui(() -> printerOf(paper).isPowered()));

        // without the setting: normal size, and two fingers zoom nothing
        change("settings_allow_pinch_zoom", false);
        SystemClock.sleep(300);
        org.junit.Assert.assertArrayEquals(name + ": the setting off is the normal size", normal, ui(paper::pictureForTest), 0);
        fingers(paper, width / 2, height / 2, 0, 0, 40 * dp, 300 * dp);
        org.junit.Assert.assertArrayEquals(name + ": no zoom without the setting", normal, ui(paper::pictureForTest), 0);
        change("settings_allow_pinch_zoom", true);
    }

    private static PrinterSimulator printerOf(PrinterPaperView paper) throws Exception {
        Field field = PrinterPaperView.class.getDeclaredField("printer");
        field.setAccessible(true);
        return (PrinterSimulator) field.get(paper);
    }

    /** Brings a control of the zoomed printer into the view and taps it where it is drawn. */
    private void tapZoomed(PrinterPaperView paper, android.graphics.RectF control) throws Exception {
        float width = ui(paper::getWidth), height = ui(paper::getHeight);
        for (int i = 0; i < 6; i++) {
            float[] at = ui(paper::pictureForTest);
            float unit = at[2] / 800f, x = at[0] + control.centerX() * unit, y = at[1] + control.centerY() * unit;
            float dx = x < 10 || x > width - 10 ? width / 2 - x : 0, dy = y < 10 || y > height - 10 ? height / 2 - y : 0;
            if (dx == 0 && dy == 0) {
                fingers(paper, x, y, 0, 0, 0, 0);
                return;
            }
            // from a place that is no control: just inside the edge the picture moves away from
            fingers(paper, dx > 0 ? 5 : width - 5, dy > 0 ? 5 : height - 5, dx, dy, 0, 0);
        }
        throw new AssertionError("the control did not come into the view");
    }

    @Test public void twoFingersZoomThePrinter() throws Exception {
        boolean allowed = EmuApplication.getSettings().getBoolean("settings_allow_pinch_zoom", true);
        android.app.UiAutomation automation = instrumentation.getUiAutomation();
        open(printerFace());
        change("settings_allow_pinch_zoom", true);
        try {
            StringBuilder text = new StringBuilder();
            for (int i = 1; i <= 60; i++) text.append("LINE ").append(i).append('\n');
            print(text.toString());
            for (boolean turned : new boolean[]{false, true}) {
                automation.setRotation(turned ? android.app.UiAutomation.ROTATION_FREEZE_90 : android.app.UiAutomation.ROTATION_FREEZE_0);
                SystemClock.sleep(3000);
                await("the panel", () -> tabs().startsWith("Printer"));
                await("the animated printer", () -> shown(PrinterPaperView.class) != null);
                PrinterPaperView paper = ui(() -> shown(PrinterPaperView.class));
                SystemClock.sleep(1000);
                await("the head stops", () -> !paper.movingForTest());
                android.util.DisplayMetrics screen = activity.getResources().getDisplayMetrics();
                zoomThePrinter(paper, screen.widthPixels > screen.heightPixels ? "landscape" : "portrait");
            }
        } catch (AssertionError failed) {
            picture("zoom-failed");
            throw failed;
        } finally {
            change("settings_allow_pinch_zoom", allowed);
            automation.setRotation(android.app.UiAutomation.ROTATION_UNFREEZE);
        }
    }

    /** The printer screen, without the side panel: zoomed, it shares, copies and tears off as before. */
    @Test public void offByDefaultTheZoomedPrinterScreenSharesAndTearsOff() throws Exception {
        open(printerFace());
        change("settings_allow_pinch_zoom", true);
        choose("nav_show_printer");
        await("the printer screen", () -> activity.getSupportFragmentManager().findFragmentByTag("PrinterSimulatorFragment") != null);
        SystemClock.sleep(1500);
        View screen = activity.getSupportFragmentManager().findFragmentByTag("PrinterSimulatorFragment").requireView();
        PrinterPaperView paper = ui(() -> {
            List<PrinterPaperView> all = new ArrayList<>();
            collect(screen, PrinterPaperView.class, all);
            return all.get(0);
        });
        print("ONE\nTWO\n");
        SystemClock.sleep(300);
        await("the head stops", () -> !paper.movingForTest());
        float dp = activity.getResources().getDisplayMetrics().density;
        float[] normal = ui(paper::pictureForTest);
        fingers(paper, ui(paper::getWidth) / 2f, ui(paper::getHeight) * 0.4f, 0, 0, 40 * dp, 200 * dp);
        assertTrue("zoomed", ui(paper::pictureForTest)[2] > 1.5f * normal[2]);
        picture("zoom-screen");

        List<Intent> shared = new ArrayList<>();
        Instrumentation.ActivityMonitor chooser = new Instrumentation.ActivityMonitor() {
            @Override public Instrumentation.ActivityResult onStartActivity(Intent intent) {
                if (!Intent.ACTION_CHOOSER.equals(intent.getAction())) return null;
                shared.add(intent.getParcelableExtra(Intent.EXTRA_INTENT));
                return new Instrumentation.ActivityResult(0, null);
            }
        };
        instrumentation.addMonitor(chooser);
        androidx.appcompat.widget.Toolbar bar = screen.findViewById(R.id.my_toolbar);
        try {
            ui(() -> bar.getMenu().performIdentifierAction(R.id.menu_printer_simulator_share_text, 0));
            ui(() -> bar.getMenu().performIdentifierAction(R.id.menu_printer_simulator_share_graphic, 0));
        } finally {
            instrumentation.removeMonitor(chooser);
        }
        assertEquals("both were shared", 2, shared.size());
        String text = shared.get(0).getStringExtra(Intent.EXTRA_TEXT);
        assertTrue(text, text.contains("ONE") && text.contains("TWO"));
        android.net.Uri image = shared.get(1).getParcelableExtra(Intent.EXTRA_STREAM);
        try (java.io.InputStream in = activity.getContentResolver().openInputStream(image)) {
            Bitmap graphic = android.graphics.BitmapFactory.decodeStream(in);
            assertEquals("the paper itself, not the zoomed picture", (int) ui(() -> printerOf(paper).getImage().getWidth()), graphic.getWidth());
            assertEquals((int) ui(() -> printerOf(paper).getPaperHeight()), graphic.getHeight());
        }
        android.widget.TextView copy = screen.findViewById(R.id.printer_text);
        assertTrue("the text can be selected and copied", copy.isTextSelectable() && ui(() -> copy.getText().toString()).contains("TWO"));

        int[] full = ui(paper::paperBoundsForTest);
        ui(() -> bar.getMenu().performIdentifierAction(R.id.menu_printer_simulator_change_paper, 0));
        await("the paper is torn off", () -> paper.paperBoundsForTest()[1] - paper.paperBoundsForTest()[0] < full[1] - full[0]);
        assertEquals("", ui(() -> printerOf(paper).getText()));
        assertTrue("still zoomed", ui(paper::pictureForTest)[2] > 1.5f * normal[2]);
        picture("zoom-screen-torn");
        ui(() -> {
            ((androidx.fragment.app.DialogFragment) activity.getSupportFragmentManager().findFragmentByTag("PrinterSimulatorFragment")).dismiss();
            return null;
        });
    }

    /** With a keyboard Android draws its focus highlight, a gray veil, over the view that has the focus: the whole calculator. */
    @Test public void aKeyboardDoesNotDarkenTheCalculator() throws Exception {
        open(printerFace());
        instrumentation.setInTouchMode(false);
        try {
            MainScreenView calculator = ui(() -> shown(MainScreenView.class));
            // the focus comes while the keyboard is in use, as when the app is started from it
            ui(() -> { calculator.clearFocus(); return calculator.requestFocus(); });
            instrumentation.sendKeyDownUpSync(android.view.KeyEvent.KEYCODE_1);
            SystemClock.sleep(1000);
            assertTrue("the calculator has the focus", ui(calculator::isFocused));
            assertFalse("no touch mode", ui(calculator::isInTouchMode));
            picture("keyboard-focus");
            Bitmap screen = instrumentation.getUiAutomation().takeScreenshot();
            int[] at = new int[2];
            ui(() -> { calculator.getLocationOnScreen(at); return null; });
            boolean clean = false;                      // the surround on either side, whatever the face leaves of it
            for (int y = at[1] + 5; y < at[1] + calculator.getHeight(); y += 50)
                clean |= screen.getPixel(at[0] + 2, y) == themeBackground();
            assertTrue("the surround has the theme's own color", clean);
        } finally {
            instrumentation.setInTouchMode(true);
        }
    }

    @Test public void thePanelCanBeOnTheLeft() throws Exception {
        open(printerFace());
        await("the panel", () -> tabs().startsWith("Printer"));
        await("the animated printer", () -> shown(PrinterPaperView.class) != null);
        MainScreenView calculator = ui(() -> shown(MainScreenView.class));
        PrinterPaperView paper = ui(() -> shown(PrinterPaperView.class));
        assertTrue("on the right at first", ui(() -> centerX(paper) > centerX(calculator)));

        change("settings_side_panel_left", true);
        await("the panel on the left", () -> centerX(shown(PrinterPaperView.class)) < centerX(shown(MainScreenView.class)));
        SystemClock.sleep(700);
        picture("left");
        // the splitter is between them, and dragging it toward the calculator makes the panel wider
        View splitter = ui(() -> described(activity.getWindow().getDecorView(), "Side panel splitter"));
        assertTrue(ui(() -> centerX(shown(PrinterPaperView.class)) < centerX(splitter) && centerX(splitter) < centerX(shown(MainScreenView.class))));
        int width = ui(() -> shown(PrinterPaperView.class).getWidth());
        ui(() -> { slide(splitter, 5, 50, 150, 0); return null; });
        try {
            await("a wider panel", () -> shown(PrinterPaperView.class).getWidth() > width);
        } catch (AssertionError failed) {
            picture("left-failed");
            throw new AssertionError("a wider panel: was " + width + ", is " + ui(() -> shown(PrinterPaperView.class).getWidth())
                    + " of " + ui(() -> activity.getWindow().getDecorView().getWidth()), failed);
        }
        SystemClock.sleep(500);
        picture("left-wide");

        change("settings_side_panel_left", false);
        await("the panel on the right again", () -> centerX(shown(PrinterPaperView.class)) > centerX(shown(MainScreenView.class)));
    }

    @Test public void anotherCalculatorsChoiceIsTakenWhenThisOneComesBack() throws Exception {
        open(printerFace());
        await("the panel", () -> tabs().startsWith("Printer"));
        await("the animated printer", () -> shown(PrinterPaperView.class) != null);
        // another calculator (another process) changes the settings, which are one value for all of them:
        // this one is not told, it finds out when it is brought to the front
        EmuApplication.getSettings().putBoolean("settings_side_panel_left", true);
        ui(() -> { instrumentation.callActivityOnResume(activity); return null; });
        await("the panel on the left", () -> centerX(shown(PrinterPaperView.class)) < centerX(shown(MainScreenView.class)));
        EmuApplication.getSettings().putBoolean("settings_side_panel", false);
        ui(() -> { instrumentation.callActivityOnResume(activity); return null; });
        await("no panel", () -> tabs().isEmpty());
    }

    @Test public void offByDefaultTheMenuOpensTheScreens() throws Exception {
        open(printerFace());
        assertEquals("", ui(this::tabs));
        choose("nav_show_printer");
        await("the printer screen", () -> shown(PrinterPaperView.class) == null
                && activity.getSupportFragmentManager().findFragmentByTag("PrinterSimulatorFragment") != null);
        SystemClock.sleep(1500);
        picture("dialog");
        ui(() -> {
            ((androidx.fragment.app.DialogFragment) activity.getSupportFragmentManager()
                    .findFragmentByTag("PrinterSimulatorFragment")).dismiss();
            return null;
        });
        SystemClock.sleep(700);
        choose("nav_settings");
        SystemClock.sleep(1500);
        // the settings screen is a dialog: scroll its list to the switch
        String title = activity.getString(R.string.settings_side_panel_title);
        Fragment settings = null;
        for (Fragment f : ui(() -> activity.getSupportFragmentManager().getFragments()))
            if (f instanceof androidx.fragment.app.DialogFragment) settings = f;
        final View root = settings.requireView();
        await("the Side panel setting", () -> {
            List<androidx.recyclerview.widget.RecyclerView> lists = new ArrayList<>();
            collect(root, androidx.recyclerview.widget.RecyclerView.class, lists);
            if (found(root, title)) return true;
            for (androidx.recyclerview.widget.RecyclerView list : lists) list.scrollBy(0, list.getHeight() / 3);
            return false;
        });
        picture("settings");
        String left = activity.getString(R.string.settings_side_panel_left_title);
        await("the Side panel on the left setting", () -> {
            List<androidx.recyclerview.widget.RecyclerView> lists = new ArrayList<>();
            collect(root, androidx.recyclerview.widget.RecyclerView.class, lists);
            if (found(root, left)) return true;
            for (androidx.recyclerview.widget.RecyclerView list : lists) list.scrollBy(0, list.getHeight() / 3);
            return false;
        });
    }
}
