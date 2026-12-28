// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.calculator;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.ClipboardManager;
import android.content.ClipData;
import android.content.Intent;
import android.os.SystemClock;
import android.view.KeyCharacterMap;
import android.view.KeyEvent;

import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import java.math.BigDecimal;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;
import java.util.regex.Pattern;

import org.junit.After;
import org.junit.Test;
import org.junit.runner.RunWith;

import static org.junit.Assert.*;

/** Paste and Copy through Android and the calculator's own stack. */
@RunWith(AndroidJUnit4.class)
public class StackPasteTest {
    private final Instrumentation test = InstrumentationRegistry.getInstrumentation();
    private Activity activity;
    private String pasted, last;

    private <T> T ui(Callable<T> work) throws Exception {
        FutureTask<T> task = new FutureTask<>(work);
        test.runOnMainSync(task);
        return task.get();
    }

    @After public void close() throws Exception {
        if (activity == null) return;
        ui(() -> { activity.finish(); return null; });
        long end = SystemClock.uptimeMillis() + 15000;
        while (!activity.isDestroyed() && SystemClock.uptimeMillis() < end) SystemClock.sleep(100);
        assertTrue(activity.isDestroyed());
        UnsavedState.discard(test.getTargetContext());
        EmuApplication.getSettings().putString("lastDocument", "");
    }

    private void open(String model) throws Exception {
        UnsavedState.discard(test.getTargetContext());
        String family = Family.is28() ? "twenty.eight" : Family.is42() ? "forty.two" : "forty.eight";
        String kml = "real" + model + "-adaptive.kml";
        Intent intent = new Intent("org.emuplus.action.NEW_FACE").putExtra("script", kml)
                .setClassName(test.getTargetContext().getPackageName(), "org.emulator." + family + ".MainActivity")
                .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK);
        activity = test.startActivitySync(intent);
        long end = SystemClock.uptimeMillis() + 30000;
        while (!ui(NativeLib::isDocumentAvailable) && SystemClock.uptimeMillis() < end) SystemClock.sleep(100);
        assertEquals(kml, ui(() -> KmlChoice.fileName(NativeLib.getCurrentKml())));
        SystemClock.sleep(4000);
        if (Family.is48()) TypedKeys.press(activity, 150, 1500, 117);
    }

    private String paste(String text) throws Exception {
        int refused = ui(StackPaste::refused);
        ClipboardManager clipboard = activity.getSystemService(ClipboardManager.class);
        java.lang.reflect.Method paste = activity.getClass().getDeclaredMethod("OnStackPaste");
        paste.setAccessible(true);
        ui(() -> {
            clipboard.setPrimaryClip(ClipData.newPlainText("", text));
            paste.invoke(activity);
            return null;
        });
        for (int i = 0; i < 600 && ui(StackPaste::isWaiting); i++) SystemClock.sleep(20);
        SystemClock.sleep(500);
        String level = copy();
        if (level.equals(text)) assertEquals("no message after " + text, refused, (int) ui(StackPaste::refused));
        // the message of a paste that was refused is on this picture
        if (level.equals("no copy") || !text.equals(pasted) && level.equals(last)) {
            TestDisplay.save(activity, "not-pasted", test.getUiAutomation().takeScreenshot());
            android.util.Log.i("TestResult", "after pasting " + text + " still " + level);
            SystemClock.sleep(3000);
            android.util.Log.i("TestResult", "3 s later " + copy());
            TestDisplay.save(activity, "not-pasted-later", test.getUiAutomation().takeScreenshot());
        }
        pasted = text;
        last = level;
        return level;
    }

    private String copy() throws Exception {
        ClipboardManager clipboard = activity.getSystemService(ClipboardManager.class);
        return ui(() -> {
            clipboard.setPrimaryClip(ClipData.newPlainText("", "no copy"));
            NativeLib.onStackCopy();
            return clipboard.getPrimaryClip().getItemAt(0).getText().toString();
        });
    }

    /** A quote must start a string on either 28, including when calculator Shift is already set. */
    @Test public void typeStringOn28() throws Exception {
        open(Family.is28() ? "28c" : "28s");
        assertEquals("77", paste("77"));
        TypedKeys.write(activity, 400, "\"A2");
        TypedKeys.press(activity, 150, 1200, 13);
        assertEquals("on-screen keyboard", "A2", copy());

        TypedKeys.press(activity, 150, 800, 9);  // calculator Shift
        KeyCharacterMap keyboard = KeyCharacterMap.load(KeyCharacterMap.VIRTUAL_KEYBOARD);
        KeyEvent[] quote = keyboard.getEvents(new char[]{'"'});
        assertNotNull(quote);
        for (KeyEvent event : quote) {
            assertTrue(ui(() -> TypedKeys.view(activity).dispatchKeyEventPreIme(event)));
            SystemClock.sleep(200);
        }
        TypedKeys.press(activity, 150, 500, 'B', '3', 13);
        SystemClock.sleep(800);
        assertEquals("connected keyboard after calculator Shift", "B3", copy());
    }

    @Test public void pasteSymbols() throws Exception {
        open(Family.is28() ? "28c" : Family.is42() ? "42s" : "48gx");
        symbols(Family.is42(), Family.is28());
    }

    @Test public void paste28S() throws Exception {
        open("28s");
        symbols(false, true);
    }

    private void symbols(boolean alpha, boolean roman) throws Exception {
        assertEquals("77", paste("77"));
        assertEquals("12?", paste("12″"));
        assertEquals("5?", paste("5′"));
        assertEquals("5?", paste("5‰"));
        assertEquals("A?B", paste("A😀B"));
        assertEquals("??", paste("😀😀"));
        assertEquals("?A?", paste("\uD83DA\uDE00"));
        assertEquals("12?3", paste("12\0" + "3"));
        assertEquals("é÷×µ°", paste("é÷×µ°"));
        assertEquals("12≤", paste("12≤"));
        assertEquals(alpha ? "→←?πΣ√" : "→←απΣ√", paste("→←απΣ√"));
        assertEquals(alpha ? "≤≥≠∫?" : "≤≥≠∫∂", paste("≤≥≠∫∂"));
        assertEquals(alpha ? "↑↓???" : roman ? "?????" : "↑↓σωΩ", paste("↑↓σωΩ"));
        assertEquals("π→Σ√≤", paste(paste("π→Σ√≤")));
        if (!alpha) noNumbers();
        numbers();
        if (!alpha) {
            assertEquals("«→ A»", paste("«→ A»"));
            // A malformed number must stay text, even when its mantissa is zero.
            for (String text : new String[]{"0.0+1", "1E4294967297", "1,,234.5", "(1,2,3)"})
                assertEquals(text, paste(text));
            number("1,234.5", "1234.5");
        }
    }

    private String number(String input, String expected) throws Exception {
        String copy = paste(input);
        BigDecimal value = new BigDecimal(copy.trim().replace(',', '.'));
        assertEquals(input + " gave " + copy, 0, value.compareTo(new BigDecimal(expected)));
        return copy;
    }

    private void numbers() throws Exception {
        number("−12", "-12");
        String copy = number("12,5", "12.5");
        number("1.5E-3", "0.0015");
        number(copy, "12.5");
        number("1.5E−3", "0.0015");
        number("1,234.5", "1234.5");
    }

    private void noNumbers() throws Exception {
        assertEquals("no thousands", "1,2,3", paste("1,2,3"));
        assertEquals("the comma is the decimal mark beside a semicolon", "(-1.5;2.5)", paste("(−1.5;2.5)"));
        assertEquals("no such exponent", "1E4294967297", paste("1E4294967297"));
    }

    // A null snapshot means that the two native reads did not agree or the CPU was busy.
    // Compare the first complete snapshot, including all the registers below X.
    private String registers() throws Exception {
        long end = SystemClock.uptimeMillis() + 5000;
        for (;;) {
            String text = ui(RegistersNative::text);
            if (text != null) return text;
            assertTrue("no register snapshot", SystemClock.uptimeMillis() < end);
            SystemClock.sleep(100);
        }
    }

    @Test public void numbersOnly() throws Exception {
        open("32sii");
        assertEquals("77", paste("77"));
        String before = registers();
        assertTrue(before, Pattern.compile("(?m)^X:  +77(?:[.,]0*)?$").matcher(before).find());
        assertTrue(before, Pattern.compile("(?m)^Y:  +0(?:[.,]0*)?$").matcher(before).find());
        for (String text : new String[]{"12″", "5′", "5‰", "12≤", "5😀", "12\0" + "3", "1,2,3", "1E4294967297"}) {
            assertEquals(text, "77", paste(text));
            assertEquals(text, before, registers());
        }
        numbers();
    }

    /** In the engine a paste can hang for good, with the main thread: then this process has to end for the next row. */
    private void pasteOrHang(String what, String text) throws Exception {
        java.util.concurrent.CountDownLatch done = new java.util.concurrent.CountDownLatch(1);
        new android.os.Handler(android.os.Looper.getMainLooper()).post(() -> {
            StackPaste.paste(activity, text);
            done.countDown();
        });
        if (!done.await(40, java.util.concurrent.TimeUnit.SECONDS)) {
            android.util.Log.e("TestResult", "HANGS: " + what);
            android.os.Process.killProcess(android.os.Process.myPid());
        }
        for (int i = 0; i < 600 && ui(StackPaste::isWaiting); i++) SystemClock.sleep(20);
        SystemClock.sleep(1000);
    }

    /** A calculator without complex numbers: X stays, the user is told, and the calculator goes on. */
    private void complexIsRefused(String model) throws Exception {
        open(model);
        if (model.equals("22s")) TypedKeys.clear(activity);
        pasteOrHang(model + " 77", "77");
        String first = copy();
        if (!number(first).equals("77")) TestDisplay.save(activity, "first-" + model, test.getUiAutomation().takeScreenshot());
        assertEquals("77", number(first));
        for (String text : new String[]{"(1,2)", " (1.5;-2) ", "(−1.5,2E3)"}) {
            int refused = ui(StackPaste::refused);
            pasteOrHang(model + " " + text, text);
            int told = ui(StackPaste::refused) - refused;
            String x = copy();
            android.util.Log.i("TestResult", model + " " + text + ": told " + told + ", X " + x);
            TestDisplay.save(activity, "complex-" + model, test.getUiAutomation().takeScreenshot());
            assertEquals(model + " X after " + text, "77", number(x));
            assertEquals(model + " the user is told after " + text, 1, told);
        }
        TypedKeys.press(activity, 150, 700, '5');
        if (model.equals("22s")) TypedKeys.clear(activity);     // it takes none while a number is typed, and says so
        pasteOrHang(model + " 78", "78");
        assertEquals("the calculator goes on", "78", number(copy()));
    }

    private static String number(String copy) {
        try {
            return new BigDecimal(copy.trim().replace(',', '.')).stripTrailingZeros().toPlainString();
        } catch (NumberFormatException e) {
            return copy;
        }
    }

    @Test public void complexOn32sii() throws Exception { complexIsRefused("32sii"); }
    @Test public void complexOn32s() throws Exception { complexIsRefused("32s"); }
    @Test public void complexOn10b() throws Exception { complexIsRefused("10b"); }
    @Test public void complexOn20s() throws Exception { complexIsRefused("20s"); }
    @Test public void complexOn21s() throws Exception { complexIsRefused("21s"); }
    @Test public void complexOn22s() throws Exception { complexIsRefused("22s"); }

    /** The menu does not offer Paste on this one. If it is asked for all the same, nothing happens but the message. */
    @Test public void noPasteOn17b() throws Exception {
        open("17b");
        android.graphics.Bitmap before = TestDisplay.settled(() -> ui(() -> TypedKeys.view(activity).copyLcd()));
        for (String text : new String[]{"77", "(1,2)"}) {
            int refused = ui(StackPaste::refused);
            pasteOrHang("17b " + text, text);
            assertEquals("the user is told", refused + 1, (int) ui(StackPaste::refused));
        }
        assertTrue("the display is as it was", before.sameAs(TestDisplay.settled(() -> ui(() -> TypedKeys.view(activity).copyLcd()))));
    }

    @Test public void complexOn42sAnd28s() throws Exception {
        for (String model : new String[]{"42s", "28s"}) {
            open(model);
            int refused = ui(StackPaste::refused);
            pasteOrHang(model + " (1,2)", "(1,2)");
            String x = copy();
            android.util.Log.i("TestResult", model + " (1,2): X " + x);
            assertTrue(model + " has the complex number: " + x, x.replace(" ", "").matches("\\(?1[.,]?[0-9]*[;,i].*2.*"));
            assertEquals("no message", refused, (int) ui(StackPaste::refused));
            close();
        }
        activity = null;
    }

    /** 300,000 characters, as a text and as digits only, which the number reader goes through. */
    private void veryLong(String model, boolean takesText) throws Exception {
        open(model);
        pasteOrHang(model + " 77", "77");
        for (char c : new char[]{'A', '1'}) {
            char[] text = new char[300000];
            java.util.Arrays.fill(text, c);
            int refused = ui(StackPaste::refused);
            pasteOrHang(model + " 300,000 times " + c, new String(text));
            String x = copy();
            android.util.Log.i("TestResult", model + " 300,000 times " + c + ": told " + (ui(StackPaste::refused) - refused)
                    + ", X " + x.substring(0, Math.min(40, x.length())));
            if (c == 'A' && !takesText) {
                assertEquals("X stays", "77", number(x));
                assertEquals("the user is told", refused + 1, (int) ui(StackPaste::refused));
            }
        }
        pasteOrHang(model + " 78", "78");
        assertEquals("the calculator goes on", "78", number(copy()));
    }

    @Test public void veryLongOn42s() throws Exception { veryLong("42s", true); }
    @Test public void veryLongOn32sii() throws Exception { veryLong("32sii", false); }
}
