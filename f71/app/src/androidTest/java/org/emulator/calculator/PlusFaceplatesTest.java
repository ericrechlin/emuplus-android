package org.emulator.calculator;

import android.app.UiAutomation;
import android.content.res.Configuration;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.util.Log;
import android.view.View;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.os.SystemClock;
import android.widget.ListView;
import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.os.Handler;
import android.os.Looper;
import android.view.inspector.WindowInspector;
import androidx.test.filters.SdkSuppress;
import androidx.test.runner.lifecycle.ActivityLifecycleMonitorRegistry;
import androidx.test.runner.lifecycle.Stage;
import com.google.android.material.navigation.NavigationView;
import java.util.concurrent.Callable;
import java.util.concurrent.FutureTask;
import java.util.concurrent.TimeUnit;
import androidx.test.platform.app.InstrumentationRegistry;
import org.emulator.seventy.one.MainActivity;
import org.emulator.seventy.one.R;
import org.junit.Assume;
import org.junit.Test;
import java.io.File;
import java.io.FileOutputStream;
import java.util.Scanner;
import java.util.concurrent.atomic.AtomicReference;
import static org.junit.Assert.*;

@SdkSuppress(minSdkVersion = 29)
public class PlusFaceplatesTest {
    private final UiAutomation ui = InstrumentationRegistry.getInstrumentation().getUiAutomation();
    private static final String PHOTO = "Photo · Eric's Real HP-71B, Photo";

    // The running LCD keeps invalidating. Dispatch each UI action without
    // requiring Espresso or ActivityScenario to observe an idle message queue.
    private <T> T onMain(Callable<T> action) throws Exception {
        FutureTask<T> task = new FutureTask<>(action);
        new Handler(Looper.getMainLooper()).post(task);
        return task.get(40, TimeUnit.SECONDS);
    }

    private MainActivity launch() throws Exception {
        Context context = InstrumentationRegistry.getInstrumentation().getTargetContext();
        context.startActivity(new Intent(context, MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
        for (int i = 0; i < 100; i++) {
            MainActivity result = onMain(() -> {
                for (Activity a : ActivityLifecycleMonitorRegistry.getInstance().getActivitiesInStage(Stage.RESUMED))
                    if (a instanceof MainActivity) return (MainActivity)a;
                return null;
            });
            if (result != null) return result;
            SystemClock.sleep(100);
        }
        throw new AssertionError("Calculator did not resume");
    }

    private void picker(MainActivity activity) throws Exception {
        onMain(() -> {
            NavigationView navigation = activity.findViewById(R.id.nav_view);
            assertTrue(navigation.getMenu().performIdentifierAction(R.id.nav_change_kml_script, 0));
            return null;
        });
    }

    private ListView skinList() {
        for (View root : WindowInspector.getGlobalWindowViews()) {
            ListView list = root.findViewById(androidx.appcompat.R.id.select_dialog_listview);
            if (list != null && list.isShown()) return list;
        }
        throw new AssertionError("Skin chooser is not visible");
    }

    private void countPhoto(int expected) throws Exception {
        for (int attempt = 0; attempt < 50; attempt++) {
            int photos = onMain(() -> {
                ListView list = skinList();
                int count = 0, adaptive = 0;
                for (int i = 0; i < list.getCount(); i++) {
                    String item = list.getItemAtPosition(i).toString();
                    if (PHOTO.equals(item)) count++;
                    if (item.startsWith("Adaptive · ")) adaptive++;
                }
                assertEquals(9, adaptive);             // with the Large Screen
                return count;
            });
            if (photos == expected) return;
            SystemClock.sleep(100);
        }
        throw new AssertionError("Photo count did not change to " + expected);
    }

    private void selectPhoto() throws Exception {
        onMain(() -> {
            ListView list = skinList();
            for (int i = 0; i < list.getCount(); i++) {
                if (PHOTO.equals(list.getItemAtPosition(i))) {
                    assertTrue(list.performItemClick(list.getAdapter().getView(i, null, list), i,
                            list.getItemIdAtPosition(i)));
                    return null;
                }
            }
            throw new AssertionError("Missing Photo entry");
        });
    }

    private void command(String command) throws Exception {
        try (ParcelFileDescriptor fd = ui.executeShellCommand(command);
             Scanner scanner = new Scanner(new ParcelFileDescriptor.AutoCloseInputStream(fd)).useDelimiter("\\A")) {
            String result = scanner.hasNext() ? scanner.next() : "";
            assertTrue(command + " returned " + result, result.contains("Success"));
        }
        SystemClock.sleep(700);
    }

    private void screenshot(MainActivity activity, String name) {
        try (FileOutputStream out = new FileOutputStream(new File(activity.getExternalFilesDir(null), name + ".png"))) {
            View window = activity.getWindow().getDecorView();
            Bitmap image = Bitmap.createBitmap(window.getWidth(), window.getHeight(), Bitmap.Config.ARGB_8888);
            window.draw(new Canvas(image));
            assertTrue(image.compress(Bitmap.CompressFormat.PNG, 100, out));
            image.recycle();
        } catch (Exception ex) { throw new AssertionError(ex); }
    }

    @Test public void installedCalculatorAndLivePhotoPackage() throws Exception {
        String companion = InstrumentationRegistry.getArguments().getString("companion");
        Assume.assumeTrue("Requires the Photo APK staged by the device test", companion != null);
        Log.i("Plus71Check", "Launch calculator");
        MainActivity a = launch();
        try {
            SystemClock.sleep(1800);
            AtomicReference<String> state = new AtomicReference<>();
            AtomicReference<Boolean> landscape = new AtomicReference<>();
            int[] initialRotation = new int[1];
            onMain(() -> {
                assertTrue(NativeLib.getKMLLog(), NativeLib.isDocumentAvailable());
                assertEquals('T', NativeLib.getCurrentModel());
                Log.i("Plus71Check", "Cold start, KML " + NativeLib.getCurrentKml());
                String file = Uri.fromFile(new File(a.getFilesDir(), "arithmetic.e71")).toString();
                state.set(file);
                Log.i("Plus71Check", "Write initial state");
                screenshot(a, "hp71b-first-launch");
                assertEquals(1, NativeLib.onFileSaveAs(file));
                return null;
            });
            Log.i("Plus71Check", "Read firmware display");
            assertEquals("Memory Lost", SavedState.awaitDisplay("Memory Lost", 20000));
            onMain(() -> {
                NativeLib.keyDown(27); NativeLib.keyUp(27);
                initialRotation[0] = a.getWindowManager().getDefaultDisplay().getRotation();
                landscape.set(a.getResources().getConfiguration().orientation == Configuration.ORIENTATION_LANDSCAPE);
                return null;
            });
            SystemClock.sleep(500);
            onMain(() -> {
                MainScreenView view = a.findViewById(R.id.main_screen_view);
                for (char c : "2+3\n".toCharArray()) view.processCharInput(c);
                return null;
            });
            SystemClock.sleep(2200);
            onMain(() -> {
                assertEquals("5", LifRuntimeTest.savedDisplay(a).trim());
                Log.i("Plus71Check", "Close and restore result");
                NativeLib.onFileClose();
                assertEquals(1, NativeLib.onFileOpen(state.get(), null));
                assertEquals("5", LifRuntimeTest.savedDisplay(a).trim());
                screenshot(a, "hp71b-restored");
                return null;
            });
            Log.i("Plus71Check", "Rotate calculator");
            ui.setRotation((initialRotation[0] + 1) % 4);
            SystemClock.sleep(1000);
            onMain(() -> {
                boolean now = a.getResources().getConfiguration().orientation == Configuration.ORIENTATION_LANDSCAPE;
                assertNotEquals(landscape.get().booleanValue(), now);
                Bitmap b = ((MainScreenView)a.findViewById(R.id.main_screen_view)).getBitmap();
                assertEquals(now, b.getWidth() > b.getHeight());
                assertEquals("5", LifRuntimeTest.savedDisplay(a).trim());
                screenshot(a, "hp71b-rotated");
                return null;
            });
            picker(a);
            Log.i("Plus71Check", "Check Adaptive chooser before installation");
            countPhoto(0);
            Log.i("Plus71Check", "Install Photo companion");
            command("pm install -r " + companion);
            countPhoto(1);
            Log.i("Plus71Check", "Select Photo from updated chooser");
            selectPhoto();
            SystemClock.sleep(600);
            onMain(() -> {
                assertEquals(NativeLib.getKMLLog(), "real71b-xl.kml", NativeLib.getCurrentKml());
                assertEquals("5", LifRuntimeTest.savedDisplay(a).trim());
                screenshot(a, "hp71b-photo");
                return null;
            });
            picker(a);
            Log.i("Plus71Check", "Remove Photo companion");
            command("pm uninstall org.emuplus.photos");
            countPhoto(0);
            onMain(() -> { a.finish(); return null; });
        } finally { ui.setRotation(UiAutomation.ROTATION_UNFREEZE); }
    }
}
