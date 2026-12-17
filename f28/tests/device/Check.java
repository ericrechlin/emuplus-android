package org.emu28.plus.check;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.os.Bundle;
import android.os.SystemClock;
import android.view.View;
import android.widget.ListView;

import org.emulator.calculator.NativeLib;
import java.io.*;
import java.lang.reflect.*;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;

public class Check extends Instrumentation {
    private Activity activity;
    private File output;

    public void onCreate(Bundle args) { super.onCreate(args); start(); }

    private <T> T ui(Callable<T> fn) throws Exception {
        FutureTask<T> task = new FutureTask<>(fn);
        runOnMainSync(task);
        return task.get();
    }

    private void await(String what, Callable<Boolean> ready) throws Exception {
        long deadline = SystemClock.uptimeMillis() + 60000;
        do {
            if (ui(ready)) return;
            SystemClock.sleep(32);
        } while (SystemClock.uptimeMillis() < deadline);
        throw new AssertionError("Timed out waiting for " + what + ", LCD [" + lcd() + "]");
    }

    private void record(String line) throws IOException {
        try (PrintWriter writer = new PrintWriter(new FileWriter(new File(output,"check.log"), true))) {
            writer.println(line);
        }
        android.util.Log.i("Emu28Check", line);
    }

    private void screenshot(String name) throws Exception {
        View view = ui(() -> name.startsWith("chooser-") ? picker().getRootView()
                : activity.getWindow().getDecorView());
        await(name, () -> view.isShown() && view.isLaidOut() && !view.isLayoutRequested());
        Bitmap bm = ui(() -> {
            Bitmap image = Bitmap.createBitmap(view.getWidth(), view.getHeight(), Bitmap.Config.ARGB_8888);
            view.draw(new android.graphics.Canvas(image));
            return image;
        });
        try (OutputStream stream = new FileOutputStream(new File(output, name + ".png"))) {
            bm.compress(Bitmap.CompressFormat.PNG, 100, stream);
        }
        bm.recycle();
    }

    private void check(String file) throws Exception {
        if (!file.equals(NativeLib.getCurrentKml()) || !NativeLib.isDocumentAvailable() ||
            !NativeLib.getKMLLog().contains(".ROM loaded.")) throw new AssertionError(file + "\n" + NativeLib.getKMLLog());
        record("BOOT " + file + " model " + (char)NativeLib.getCurrentModel());
    }

    private void key(int vk) throws Exception {
        ui(() -> { NativeLib.keyDown(vk); return null; });
        ui(() -> { NativeLib.keyUp(vk); return null; });
    }

    private void digits(String number) throws Exception {
        // Keep earlier keys down until the whole number has been typed. Wait for
        // the ROM to echo each digit on the command line, even on a busy host.
        for (int i = 0; i < number.length(); i++) {
            int vk = number.charAt(i);
            ui(() -> { NativeLib.keyDown(vk); return null; });
            String typed = number.substring(0, i + 1);
            await("command line " + typed, () -> {
                String text = NativeLib.getVisibleLcdText().trim();
                String line = text.substring(text.lastIndexOf('\n') + 1).trim();
                return line.startsWith(typed) && !line.startsWith("1:");
            });
        }
        for (int vk : number.toCharArray()) ui(() -> { NativeLib.keyUp(vk); return null; });
    }

    private String lcd() throws Exception {
        return ui(() -> NativeLib.getVisibleLcdText());
    }

    private String awaitLevelOne(String value) throws Exception {
        String pattern = "(?s).*1:\\s*" + value + "(?:\\.0*)?\\s*";
        await("stack level 1 = " + value, () -> NativeLib.getVisibleLcdText().matches(pattern));
        return lcd();
    }

    private void arithmeticAndState() throws Exception {
        key(27); // ON / clear the power-on message.
        await("empty stack", () -> NativeLib.getVisibleLcdText().trim().startsWith("4:"));
        digits("2");
        key(13);
        awaitLevelOne("2");
        digits("3");
        key(107);
        String five = awaitLevelOne("5");
        screenshot("28c-arithmetic");
        record("2 ENTER 3 + LCD [" + five + "]");
        String path = new File(activity.getFilesDir(), "verification.e28c").getPath();
        if (ui(() -> NativeLib.onFileSaveAs(path)) != 1) throw new AssertionError("save");
        // With three overlapping key presses the 28C used to receive only 13.
        digits("123");
        key(13);
        record("Overlapping 123 ENTER LCD [" + awaitLevelOne("123") + "]");
        ui(() -> NativeLib.onFileClose());
        if (ui(() -> NativeLib.onFileOpen(path, null)) <= 0) throw new AssertionError("restore");
        await("restored stack", () -> five.equals(NativeLib.getVisibleLcdText()));
        screenshot("28c-restored");
        record("Restored original LCD");
    }

    private ListView picker() throws Exception {
        Field field = activity.getClass().getDeclaredField("skinPicker");
        field.setAccessible(true);
        Object dialog = field.get(activity);
        return (ListView)dialog.getClass().getMethod("getListView").invoke(dialog);
    }

    private void waitCount(int count) throws Exception {
        await(count + " chooser rows", () -> picker().getCount() == count && picker().isLaidOut());
        record("Chooser rows " + count);
    }

    private void openPicker() throws Exception {
        Method show = activity.getClass().getDeclaredMethod("showKMLPicker", boolean.class);
        show.setAccessible(true);
        ui(() -> show.invoke(activity, true));
    }

    private void select(String title, String file) throws Exception {
        ui(() -> {
            ListView choices = picker();
            for (int i=0; i<choices.getCount(); i++) {
                if (title.equals(choices.getItemAtPosition(i))) {
                    choices.performItemClick(null,i,choices.getItemIdAtPosition(i));
                    return null;
                }
            }
            throw new AssertionError("Missing " + title);
        });
        check(file);
        awaitLevelOne("5");
    }

    private void companion() throws Exception {
        openPicker();
        waitCount(3); // Adaptive, Compact, custom folder.
        select("Adaptive · HP-28C (Compact)", "real28c-adaptive-compact.kml");
        screenshot("28c-compact");
        openPicker();
        record("INSTALL_PHOTO");
        waitCount(4);
        screenshot("chooser-with-photo");
        select("Photo · HP-28C (XL)", "real28c-xl.kml");
        screenshot("28c-photo");
        openPicker();
        record("REMOVE_PHOTO");
        waitCount(3);
        screenshot("chooser-without-photo");
        select("Adaptive · HP-28C", "real28c-adaptive.kml");
    }

    @Override public void onStart() {
        Bundle result = new Bundle();
        try {
            Intent launch = getTargetContext().getPackageManager().getLaunchIntentForPackage("org.emu28.plus");
            launch.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            activity = startActivitySync(launch);
            output = activity.getExternalFilesDir(null);
            await("initial calculator", () -> NativeLib.isDocumentAvailable()
                    && NativeLib.getState() == 0 && NativeLib.getVisibleLcdText().trim().endsWith("1:"));
            check("real28c-adaptive.kml");
            if (NativeLib.getCurrentModel() != 'P') throw new AssertionError("Wrong machine");
            screenshot("28c-first-launch");
            arithmeticAndState();
            companion();
            View decor = activity.getWindow().getDecorView();
            int before = activity.getResources().getConfiguration().orientation;
            boolean portrait = ui(() -> decor.getHeight() > decor.getWidth());
            record("ROTATE");
            await("rotated layout", () -> activity.getResources().getConfiguration().orientation != before
                    && !decor.isLayoutRequested()
                    && portrait != (decor.getHeight() > decor.getWidth()));
            record("Rotated LCD [" + awaitLevelOne("5") + "]");
            screenshot("28c-rotation");
            record("PASS device");
            result.putString("result","PASS");
            finish(Activity.RESULT_OK, result);
        } catch (Throwable t) {
            String err = android.util.Log.getStackTraceString(t);
            android.util.Log.e("Emu28Check", err);
            try { record("FAIL " + err); screenshot("test-error"); } catch (Throwable ignored) {}
            result.putString("error", err);
            finish(Activity.RESULT_CANCELED, result);
        }
    }
}
