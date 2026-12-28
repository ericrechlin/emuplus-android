package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

import android.app.Activity;
import android.app.Dialog;
import android.app.Instrumentation;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.os.SystemClock;
import android.util.AndroidRuntimeException;
import android.util.AttributeSet;
import android.view.LayoutInflater;
import android.view.MenuItem;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ListAdapter;
import android.widget.ListView;
import android.widget.TextView;

import androidx.fragment.app.Fragment;
import androidx.fragment.app.FragmentActivity;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import com.google.android.material.navigation.NavigationView;

import org.junit.After;
import org.junit.Before;
import org.junit.Test;
import org.junit.runner.RunWith;

import java.lang.reflect.Field;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

/** The About and Change KML Script items of the side menu, in the calculator of this test build. */
@RunWith(AndroidJUnit4.class)
public class DrawerMenuTest {
    private Instrumentation instrumentation;
    private FragmentActivity activity;

    private <T> T ui(Callable<T> call) throws Exception {
        FutureTask<T> task = new FutureTask<>(call);
        instrumentation.runOnMainSync(task);
        return task.get();
    }

    private void ui(Runnable run) throws Exception {
        instrumentation.runOnMainSync(run);
    }

    @Before public void start() throws Exception {
        instrumentation = InstrumentationRegistry.getInstrumentation();
        String main = Family.is28() ? "org.emulator.twenty.eight" : Family.is42() ? "org.emulator.forty.two"
                : Family.is48() ? "org.emulator.forty.eight" : "org.emulator.seventy.one";
        Intent launch = new Intent().setClassName(instrumentation.getTargetContext().getPackageName(), main + ".MainActivity");
        launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        activity = (FragmentActivity) instrumentation.startActivitySync(launch);
        long deadline = SystemClock.uptimeMillis() + 30000;
        while (!NativeLib.isDocumentAvailable() && SystemClock.uptimeMillis() < deadline) SystemClock.sleep(100);
        assertTrue("a calculator is open", NativeLib.isDocumentAvailable());
        SystemClock.sleep(1500);
    }

    /** Help opens at the top, where the part for Android is; the manual of the Windows program follows. */
    @Test public void helpBeginsWithAndroid() throws Exception {
        InfoWebFragment help = new InfoWebFragment();
        for (long end = SystemClock.uptimeMillis() + 60000; ui(() -> activity.getSupportFragmentManager().isStateSaved()) && SystemClock.uptimeMillis() < end; SystemClock.sleep(200)) { }  // a system message in front
        ui(() -> { help.show(activity.getSupportFragmentManager(), "InfoWebFragment"); return null; });
        for (long end = SystemClock.uptimeMillis() + 60000; ui(() -> help.getView() == null) && SystemClock.uptimeMillis() < end; SystemClock.sleep(200)) { }
        if (ui(() -> find(help.getView(), android.webkit.WebView.class) == null)) {
            assertNoWebView();
            assertHelpText(help);
            return;
        }
        String[] said = new String[1];
        for (long end = SystemClock.uptimeMillis() + 60000; said[0] == null && SystemClock.uptimeMillis() < end; SystemClock.sleep(500)) ui(() -> {
            android.webkit.WebView page = help.getView() == null ? null : (android.webkit.WebView) find(help.getView(), android.webkit.WebView.class);
            if (page != null && page.getProgress() == 100) page.evaluateJavascript("(function(){var h=document.getElementsByTagName('h1');"
                    + "return document.getElementById('headline')&&h.length?window.pageYOffset+'|'+h[0].textContent+'|'"
                    + "+(h[0].getBoundingClientRect().top<document.getElementById('headline').getBoundingClientRect().top):null;})()",
                    value -> { if (!"null".equals(value)) said[0] = value; });
            return null;
        });
        SystemClock.sleep(1000);
        TestDisplay.save(activity, "help", instrumentation.getUiAutomation().takeScreenshot());
        assertEquals("\"0|Emu+ 1.1 for Android|true\"", said[0]);
        ui(() -> { help.dismiss(); return null; });
    }

    /** Help on a phone whose WebView cannot be created. */
    public static class HelpWithoutWebView extends InfoWebFragment {
        boolean refused;

        @Override public LayoutInflater onGetLayoutInflater(Bundle state) {
            LayoutInflater usual = super.onGetLayoutInflater(state), refusing = usual.cloneInContext(usual.getContext());
            refusing.setFactory2(new LayoutInflater.Factory2() {
                @Override public View onCreateView(View parent, String name, Context context, AttributeSet attributes) {
                    if (!name.equals("WebView")) return null;
                    refused = true;
                    throw new AndroidRuntimeException("Failed to load WebView provider: No WebView installed");
                }

                @Override public View onCreateView(String name, Context context, AttributeSet attributes) {
                    return onCreateView(null, name, context, attributes);
                }
            });
            return refusing;
        }
    }

    /** Android System WebView can be missing, switched off or in the middle of an update: Help then has the part for Android as text. */
    @Test public void helpWithoutWebViewIsText() throws Exception {
        HelpWithoutWebView help = new HelpWithoutWebView();
        for (long end = SystemClock.uptimeMillis() + 60000; ui(() -> activity.getSupportFragmentManager().isStateSaved()) && SystemClock.uptimeMillis() < end; SystemClock.sleep(200)) { }
        ui(() -> { help.show(activity.getSupportFragmentManager(), "InfoWebFragment"); return null; });
        for (long end = SystemClock.uptimeMillis() + 20000; ui(() -> help.getView() == null) && SystemClock.uptimeMillis() < end; SystemClock.sleep(200)) { }
        SystemClock.sleep(1000);
        TestDisplay.save(activity, "help-text", instrumentation.getUiAutomation().takeScreenshot());
        assertTrue("the WebView was refused", help.refused);
        assertHelpText(help);
    }

    /** Help on a phone without a web browser. */
    public static class HelpWithoutBrowser extends InfoWebFragment {
        volatile String refused;

        @Override public void startActivity(Intent intent) {
            refused = intent.getDataString();
            throw new ActivityNotFoundException("No Activity found to handle " + intent);
        }
    }

    /** A web link in Help needs a browser. Without one the address is shown and the calculator goes on. */
    @Test public void linkWithoutBrowserLeavesHelpOpen() throws Exception {
        HelpWithoutBrowser help = new HelpWithoutBrowser();
        for (long end = SystemClock.uptimeMillis() + 60000; ui(() -> activity.getSupportFragmentManager().isStateSaved()) && SystemClock.uptimeMillis() < end; SystemClock.sleep(200)) { }
        ui(() -> { help.show(activity.getSupportFragmentManager(), "InfoWebFragment"); return null; });
        for (long end = SystemClock.uptimeMillis() + 60000; ui(() -> help.getView() == null) && SystemClock.uptimeMillis() < end; SystemClock.sleep(200)) { }
        if (ui(() -> find(help.getView(), android.webkit.WebView.class) == null)) {
            assertNoWebView();     // and so no links
            assertHelpText(help);
            return;
        }
        android.webkit.WebView page = ui(() -> (android.webkit.WebView) find(help.getView(), android.webkit.WebView.class));
        for (long end = SystemClock.uptimeMillis() + 60000; help.refused == null && SystemClock.uptimeMillis() < end; SystemClock.sleep(1000))
            ui(() -> {
                if (page.getProgress() == 100) page.evaluateJavascript("(function(){for(var a of document.links)if(a.href.indexOf('http')==0){a.click();return;}})()", null);
                return null;
            });
        assertNotNull("a web link was chosen", help.refused);
        assertTrue(help.refused, help.refused.startsWith("http"));
        SystemClock.sleep(1000);
        TestDisplay.save(activity, "help-link", instrumentation.getUiAutomation().takeScreenshot());
        assertTrue("Help stays where it was", ui(() -> help.isVisible() && page.getUrl().startsWith("file:///android_asset/")));
        ui(() -> { help.dismiss(); return null; });
        assertTrue("the calculator is still open", NativeLib.isDocumentAvailable());
    }

    /** Android can end the process that draws the page, for example when memory is short: Help closes, the calculator goes on. */
    @Test public void helpClosesWhenItsPageProcessEnds() throws Exception {
        InfoWebFragment help = new InfoWebFragment();
        for (long end = SystemClock.uptimeMillis() + 60000; ui(() -> activity.getSupportFragmentManager().isStateSaved()) && SystemClock.uptimeMillis() < end; SystemClock.sleep(200)) { }
        ui(() -> { help.show(activity.getSupportFragmentManager(), "InfoWebFragment"); return null; });
        for (long end = SystemClock.uptimeMillis() + 60000; ui(() -> help.getView() == null) && SystemClock.uptimeMillis() < end; SystemClock.sleep(200)) { }
        if (ui(() -> find(help.getView(), android.webkit.WebView.class) == null)) {
            assertNoWebView();     // and so no such process
            assertHelpText(help);
            return;
        }
        android.webkit.WebView page = ui(() -> (android.webkit.WebView) find(help.getView(), android.webkit.WebView.class));
        for (long end = SystemClock.uptimeMillis() + 60000; ui(() -> page.getProgress() < 100) && SystemClock.uptimeMillis() < end; SystemClock.sleep(200)) { }
        ui(() -> { page.loadUrl("chrome://crash"); return null; });
        for (long end = SystemClock.uptimeMillis() + 30000; ui(help::isAdded) && SystemClock.uptimeMillis() < end; SystemClock.sleep(200)) { }
        assertFalse("Help is closed", ui(help::isAdded));
        assertFalse("the calculator's window is still there", activity.isFinishing() || activity.isDestroyed());
        assertTrue("the calculator is still open", NativeLib.isDocumentAvailable());
    }

    /** Only a phone that really has none may show the text instead. */
    private void assertNoWebView() throws Exception {
        assertTrue("this phone can create a WebView", ui(() -> {
            try {
                new android.webkit.WebView(activity);
                return false;
            } catch (RuntimeException | LinkageError e) {
                android.util.Log.w("DrawerMenuTest", "This phone has no usable WebView", e);
                return true;
            }
        }));
    }

    private void assertHelpText(InfoWebFragment help) throws Exception {
        String text = ui(() -> ((TextView) help.getView().findViewById(Utils.resId(activity, "id", "textViewInfo"))).getText().toString());
        assertTrue(text, text.startsWith("Emu+ 1.1 for Android"));
        assertTrue(text, text.contains("Settings > Automatically Save Files"));
        assertFalse(text, text.contains("<") || text.contains("Windows manual follows"));
        ui(() -> { help.dismiss(); return null; });
        assertTrue("the calculator is still open", NativeLib.isDocumentAvailable());
    }

    @After public void finish() throws Exception {
        if (activity != null) ui(() -> { activity.finish(); return null; });
    }

    private static View find(View view, Class<?> type) {
        if (type.isInstance(view)) return view;
        if (view instanceof ViewGroup) {
            ViewGroup group = (ViewGroup) view;
            for (int i = 0; i < group.getChildCount(); i++) {
                View found = find(group.getChildAt(i), type);
                if (found != null) return found;
            }
        }
        return null;
    }

    /** Chooses an item of the side menu, as a tap on it does. */
    private void choose(String id) throws Exception {
        ui(() -> {
            NavigationView menu = (NavigationView) find(activity.getWindow().getDecorView(), NavigationView.class);
            int resource = activity.getResources().getIdentifier(id, "id", activity.getPackageName());
            MenuItem item = menu.getMenu().findItem(resource);
            assertNotNull(id, item);
            return ((NavigationView.OnNavigationItemSelectedListener) activity).onNavigationItemSelected(item);
        });
    }

    private String aboutText() throws Exception {
        long deadline = SystemClock.uptimeMillis() + 10000;
        while (SystemClock.uptimeMillis() < deadline) {
            String text = ui(() -> {
                Fragment about = activity.getSupportFragmentManager().findFragmentByTag("InfoFragment");
                if (about == null || about.getView() == null) return null;
                TextView body = about.getView().findViewById(Utils.resId(activity, "id", "textViewInfo"));
                return body == null ? null : body.getText().toString();
            });
            if (text != null && !text.isEmpty()) return text;
            SystemClock.sleep(100);
        }
        throw new AssertionError("no About screen");
    }

    @Test public void aboutIsTheSameInEveryCalculator() throws Exception {
        choose("nav_about");
        String text = aboutText();
        assertTrue(text, text.startsWith("Emu+ version "));
        for (String[] calculator : AboutText.CALCULATORS) {
            assertTrue(calculator[1] + " is listed with its version", text.contains("  " + calculator[1] + "  1."));
            assertTrue(calculator[1] + " keeps its credits", text.contains(calculator[1] + " for Android"));
        }
        assertTrue("the face renderer is listed with its release: " + text, text.contains("Face renderer") && text.contains("Nonpareil+ "));
        // the open calculator's credits come first
        String mine = null;
        for (String[] calculator : AboutText.CALCULATORS) if (calculator[0].equals(Family.id())) mine = calculator[1] + " for Android";
        int first = Integer.MAX_VALUE;
        for (String[] calculator : AboutText.CALCULATORS) first = Math.min(first, text.indexOf(calculator[1] + " for Android"));
        assertEquals("the credits of the open calculator come first: " + text, first, text.indexOf(mine));
    }

    /** Emu48+: what About calls a menu entry is one, and there is none for RAM cards: they are in Settings. */
    @Test public void aboutNamesEntriesOfTheMenu() throws Exception {
        org.junit.Assume.assumeTrue(Family.is48());
        List<String> titles = new java.util.ArrayList<>();
        ui(() -> {
            java.util.ArrayDeque<android.view.Menu> menus = new java.util.ArrayDeque<>();
            menus.add(((NavigationView) find(activity.getWindow().getDecorView(), NavigationView.class)).getMenu());
            while (!menus.isEmpty()) {
                android.view.Menu menu = menus.remove();
                for (int i = 0; i < menu.size(); i++) {
                    titles.add(String.valueOf(menu.getItem(i).getTitle()));
                    if (menu.getItem(i).hasSubMenu()) menus.add(menu.getItem(i).getSubMenu());
                }
            }
            return null;
        });
        android.util.Log.i("TestResult", "menu: " + titles);
        choose("nav_about");
        String text = aboutText();
        for (String entry : new String[]{"Manage Flash ROM (HP49)...", "Manage SD Card (HP 49g+/50g)..."}) {
            assertTrue(entry + " in " + titles, titles.contains(entry));
            assertTrue(entry + " in About", text.contains(entry));
        }
        for (String title : titles) assertFalse(title, title.contains("RAM Card"));
        assertTrue(text.contains("Settings > Memory Cards HP48"));
        assertFalse(text.contains("Create RAM Card"));
    }

    /** The titles in the list of the Change KML Script dialog (without the two entries for a folder of one's own). */
    private List<String> kmlChoices() throws Exception {
        choose("nav_change_kml_script");
        long deadline = SystemClock.uptimeMillis() + 10000;
        while (SystemClock.uptimeMillis() < deadline) {
            List<String> titles = ui(() -> {
                for (Class<?> c = activity.getClass(); c != null; c = c.getSuperclass())
                    for (Field f : c.getDeclaredFields()) {
                        if (!Dialog.class.isAssignableFrom(f.getType()) && !f.getType().getName().endsWith("AlertDialog")) continue;
                        f.setAccessible(true);
                        try {
                            Object dialog = f.get(activity);
                            if (dialog == null) continue;
                            ListView list = (ListView) dialog.getClass().getMethod("getListView").invoke(dialog);
                            if (list == null || list.getAdapter() == null) continue;
                            ListAdapter adapter = list.getAdapter();
                            List<String> out = new ArrayList<>();
                            for (int i = 0; i < adapter.getCount(); i++) {
                                String title = String.valueOf(adapter.getItem(i));
                                if (!title.startsWith("[")) out.add(title);
                            }
                            return out;
                        } catch (ReflectiveOperationException | RuntimeException skip) { }
                    }
                return null;
            });
            if (titles != null) return titles;
            SystemClock.sleep(100);
        }
        throw new AssertionError("no list of scripts");
    }

    /** Makes a new calculator with a bundled faceplate script, as the picker of New does. */
    private void openFace(String kml) throws Exception {
        final Throwable[] error = {null};
        ui(() -> {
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
        long deadline = SystemClock.uptimeMillis() + 20000;
        while (SystemClock.uptimeMillis() < deadline) {
            if (NativeLib.isDocumentAvailable() && kml.equals(KmlChoice.fileName(NativeLib.getCurrentKml()))) break;
            SystemClock.sleep(100);
        }
        assertEquals(kml, KmlChoice.fileName(NativeLib.getCurrentKml()));
        SystemClock.sleep(1500);
    }

    @Test public void changeKmlListsOnlyTheOpenCalculator() throws Exception {
        // the calculator to open and how many scripts of it the app bundles (layouts and versions)
        String kml, calculator;
        int scripts;
        if (Family.is28()) { kml = "real28c-adaptive.kml"; calculator = "HP-28C"; scripts = 2; }
        else if (Family.is42()) { kml = "real10b-adaptive.kml"; calculator = "HP-10B"; scripts = 8; }
        else if (Family.is48()) { kml = "real39g-adaptive.kml"; calculator = "HP 39G"; scripts = 4; }   // shares its model letter with the 40G
        else { kml = "real71b-adaptive.kml"; calculator = "HP-71B"; scripts = 9; }
        openFace(kml);
        List<String> titles = kmlChoices();
        assertEquals(titles.toString(), scripts, titles.size());
        for (String title : titles) assertEquals(title, calculator, KmlChoice.calculatorOf(title));
        if (Family.is48()) for (String title : titles) assertFalse(title, title.contains("40") || title.contains("39g"));
    }

    /** The open Stack and Registers screen, or null. */
    private RegistersFragment registersScreen() {
        Fragment screen = activity.getSupportFragmentManager().findFragmentByTag("registers");
        return screen instanceof RegistersFragment && ((RegistersFragment) screen).getDialog() != null
                ? (RegistersFragment) screen : null;
    }

    private String registersText() throws Exception {
        return ui(() -> { RegistersFragment screen = registersScreen(); return screen == null ? "" : screen.shownText(); });
    }

    private String waitForRegisters(String marker, long millis) throws Exception {
        String text = "";
        long deadline = SystemClock.uptimeMillis() + millis;
        while (SystemClock.uptimeMillis() < deadline) {
            text = registersText();
            if (text.contains(marker)) break;
            SystemClock.sleep(100);
        }
        return text;
    }

    /** The Emu42+ screen: the text comes from the core and refreshes, without the name and with Copy and Edit Mode. */
    @Test public void stackAndRegistersShowTheCalculator() throws Exception {
        org.junit.Assume.assumeTrue(Family.is42());
        activity.getSharedPreferences("registers", android.content.Context.MODE_PRIVATE).edit().clear().commit();
        choose("nav_registers");
        String text = waitForRegisters("X:", 10000);
        assertTrue("registers text: " + text, text.contains("X:"));
        assertTrue(text, !text.contains("\r"));
        assertTrue("no calculator name on top: " + text, !text.startsWith("HP"));
        boolean[] state = ui(() -> {
            RegistersFragment screen = registersScreen();
            return new boolean[]{screen.editBox.isChecked(), screen.copyButton != null && screen.copyButton.isShown()};
        });
        assertFalse("Edit Mode is off by default", state[0]);
        assertTrue("Copy to Clipboard is there", state[1]);
    }

    /** Edit Mode: a tap on X asks for a value and writes it into the idle HP-42S; the choice is kept. */
    @Test public void editModeWritesAValueIntoTheIdleCalculator() throws Exception {
        org.junit.Assume.assumeTrue(Family.is42());
        activity.getSharedPreferences("registers", android.content.Context.MODE_PRIVATE).edit().clear().commit();
        openFace("real42s-adaptive.kml");
        choose("nav_registers");
        String text = waitForRegisters("X:", 10000);
        assertTrue(text, text.contains("X:"));
        // off: a tap on the stack changes nothing
        ui(() -> { registersScreen().stackViewForTest().getChildAt(3).performClick(); return null; });
        SystemClock.sleep(600);
        assertNull("no edit dialog while Edit Mode is off", ui(() -> registersScreen().editDialog));
        // on: the tap on X asks for a value
        ui(() -> { registersScreen().editBox.setChecked(true); return null; });
        assertTrue("the choice is kept", activity.getSharedPreferences("registers", android.content.Context.MODE_PRIVATE)
                .getBoolean("editMode", false));
        ui(() -> { registersScreen().stackViewForTest().getChildAt(3).performClick(); return null; });
        long deadline = SystemClock.uptimeMillis() + 10000;
        while (SystemClock.uptimeMillis() < deadline && ui(() -> registersScreen().editDialog) == null) SystemClock.sleep(100);
        assertNotNull("an edit dialog for X", ui(() -> registersScreen().editDialog));
        ui(() -> {
            RegistersFragment screen = registersScreen();
            screen.editInput.setText("42");
            screen.editDialog.getButton(android.app.AlertDialog.BUTTON_POSITIVE).performClick();
            return null;
        });
        text = waitForRegisters("X:  42", 10000);
        assertTrue("X shows the new value: " + text, text.contains("X:  42"));
        ui(() -> { registersScreen().editBox.setChecked(false); return null; });
    }

    /** Saves a picture of the screen for the person reading a failed run (adb pull /data/local/tmp/regs-NAME.png). */
    private void shot(String name) throws Exception {
        try (java.io.InputStream in = new android.os.ParcelFileDescriptor.AutoCloseInputStream(
                instrumentation.getUiAutomation().executeShellCommand("screencap -p /data/local/tmp/regs-" + name + ".png"))) {
            while (in.read() >= 0) { }
        }
    }

    private void typeKeys(int... windowsKeys) {
        TypedKeys.press(activity, 120, 500, windowsKeys);
    }

    /** The HP-42S with SIZE 400: all 400 registers are on the screen, and the screen scrolls to the last one. */
    @Test public void stackAndRegistersShowAllRegistersOfALargeSize() throws Exception {
        org.junit.Assume.assumeTrue(Family.is42());
        openFace("real42s-adaptive.kml");
        typeKeys(117);                                     // F6 is the top right key, XEQ
        shot("xeq");
        typeKeys(9, 13, 'S', 'I', 'Z', 'E', 13);           // Shift ENTER is ALPHA, then S I Z E ENTER
        shot("size");
        typeKeys('0', '4', '0', '0');                      // SIZE 0400
        shot("typed");
        SystemClock.sleep(1500);
        final String lcd = "see the screenshots";
        choose("nav_registers");
        String text = waitForRegisters("R399", 20000);
        int[] size = ui(() -> registersScreen().listSize());
        assertTrue("the last register is shown (display: " + lcd + ", lines " + text.split("\\n").length + "): "
                + text.substring(Math.max(0, text.length() - 200)), text.contains("R399"));
        assertTrue("the first register is shown", text.contains("R00"));
        assertTrue("every register has its line", size[0] >= 400);
        assertTrue("the list is longer than its window and scrolls: " + size[0] + " rows, " + size[1] + " visible", size[0] > size[1] * 4);
    }

    /** The settings screen of every calculator shows 30 ms for the key vibration until the user moves it. */
    @Test public void keyVibrationDefaultsTo30() throws Exception {
        android.content.Context context = instrumentation.getTargetContext();
        int id = context.getResources().getIdentifier(Family.id() + "_pref_general", "xml", context.getPackageName());
        org.junit.Assert.assertTrue("no settings screen " + Family.id(), id != 0);
        android.content.res.XmlResourceParser xml = context.getResources().getXml(id);
        String found = null;
        for (int e = xml.getEventType(); e != org.xmlpull.v1.XmlPullParser.END_DOCUMENT; e = xml.next()) {
            if (e == org.xmlpull.v1.XmlPullParser.START_TAG && HapticFeedback.KEY.equals(
                    xml.getAttributeValue("http://schemas.android.com/apk/res/android", "key")))
                found = xml.getAttributeValue("http://schemas.android.com/apk/res/android", "defaultValue");
        }
        org.junit.Assert.assertEquals(String.valueOf(HapticFeedback.DEFAULT_MS), found);
    }
}
