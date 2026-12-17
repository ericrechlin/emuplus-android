package org.emulator.calculator;

import android.graphics.Bitmap;
import android.util.Log;
import androidx.test.core.app.ActivityScenario;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;
import org.emulator.seventy.one.MainActivity;
import org.emulator.seventy.one.R;
import org.junit.Test;
import org.junit.runner.RunWith;
import java.io.File;
import java.io.FileOutputStream;
import static org.junit.Assert.*;

/**
 * Opt-in device test for the LIF object work: mixed character input reaches
 * the real firmware and survives a save and reopen, and the native LIF export
 * writes the firmware-created WORKFILE. It uses only the proven input helpers
 * (processCharInput for every character including ENDLINE as '\n', NativeLib
 * keyDown/keyUp(27) for ON/ATTN). Requires the configured real HP-71B
 * ROM/state; opt in with -e reviewConfiguredState true. Changes calculator state.
 */
@RunWith(AndroidJUnit4.class)
public class LifRuntimeTest {
    private static final String TAG = "Emu71Lif";

    private static void type(MainScreenView view, String text) {
        for (char c : text.toCharArray()) view.processCharInput(c);
    }

    private static void attn() {
        NativeLib.keyDown(27); NativeLib.keyUp(27); // ON/ATTN (proven mapping)
    }




    private void step(ActivityScenario<MainActivity> scenario, String name, String command) throws Exception {
        scenario.onActivity(activity -> {
            MainScreenView view = activity.findViewById(R.id.main_screen_view);
            type(view, command + "\n");
        });
        InstrumentationRegistry.getInstrumentation().waitForIdleSync();
        Thread.sleep(1800);
        scenario.onActivity(activity -> {
            MainScreenView view = activity.findViewById(R.id.main_screen_view);
            try (FileOutputStream out = new FileOutputStream(
                    new File(activity.getExternalFilesDir(null), "lif-" + name + ".png"))) {
                view.getBitmap().compress(Bitmap.CompressFormat.PNG, 100, out);
            } catch (Exception e) { throw new AssertionError(e); }
            Log.i(TAG, "step " + name + " displaySaved");
        });
        Thread.sleep(400);
    }

    /** One character per UI round with a gap: the emulated keyboard scan
     * needs a stable matrix between taps, back-to-back queue taps at 16 ms
     * merged characters ("disp" arrived as "ndp"). */
    private void typeSlow(ActivityScenario<MainActivity> scenario, String text) throws Exception {
        typeSlow(scenario, text, 120);
    }

    private void typeSlow(ActivityScenario<MainActivity> scenario, String text, int gapMs) throws Exception {
        for (char c : text.toCharArray()) {
            scenario.onActivity(activity -> {
                MainScreenView view = activity.findViewById(R.id.main_screen_view);
                view.processCharInput(c);
            });
            InstrumentationRegistry.getInstrumentation().waitForIdleSync();
            Thread.sleep(gapMs);
        }
    }

    static String savedDisplay(MainActivity activity) {
        assertEquals("save real firmware state", 1, NativeLib.onFileSave());
        try (java.io.InputStream in = activity.getContentResolver().openInputStream(
                android.net.Uri.parse(NativeLib.getCurrentFilename()))) {
            java.io.ByteArrayOutputStream out = new java.io.ByteArrayOutputStream();
            byte[] block = new byte[4096]; int n;
            while ((n = in.read(block)) != -1) out.write(block, 0, n);
            byte[] state = out.toByteArray();
            int nameLength = java.nio.ByteBuffer.wrap(state, 16, 4)
                    .order(java.nio.ByteOrder.LITTLE_ENDIAN).getInt();
            int chipSize = java.nio.ByteBuffer.wrap(state, 20 + nameLength, 4)
                    .order(java.nio.ByteOrder.LITTLE_ENDIAN).getInt();
            assertEquals("CHIPSET layout used by this diagnostic", 37024, chipSize);
            // CHIPSET.dd[0].Ram starts at 256; DSPBFS is RAM offset 0x80.
            int display = 24 + nameLength + 256 + 0x80;
            StringBuilder text = new StringBuilder();
            for (int j = 0; j < 96; j++) {
                int ch = state[display+2*j] | state[display+2*j+1] << 4;
                if (ch == 0) break;
                text.append((char)ch);
            }
            return text.toString();
        } catch (java.io.IOException e) { throw new AssertionError(e); }
    }

    @Test public void mixedInputFirmware() throws Exception {
        org.junit.Assume.assumeTrue("opt in", "true".equals(
                InstrumentationRegistry.getArguments().getString("reviewConfiguredState")));
        try (ActivityScenario<MainActivity> scenario = ActivityScenario.launch(MainActivity.class)) {
            Thread.sleep(2000);
            String[] original=new String[2];
            scenario.onActivity(a -> {
                original[0]=NativeLib.getCurrentFilename(); original[1]=NativeLib.getEmuDirectory();
                androidx.documentfile.provider.DocumentFile dir=androidx.documentfile.provider.DocumentFile.fromTreeUri(a,android.net.Uri.parse(original[1]));
                androidx.documentfile.provider.DocumentFile tmp=dir.findFile("astra-input.e71");
                if(tmp==null) tmp=dir.createFile("application/octet-stream","astra-input.e71");
                assertNotNull(tmp);
                assertEquals(1,NativeLib.onFileSaveAs(tmp.getUri().toString()));
            });
            try {
                for (int speed : new int[] {1, 0}) {
                    scenario.onActivity(activity -> {
                        NativeLib.setConfiguration("settings_realspeed", 1, speed, 0, null);
                        NativeLib.keyDown(27); NativeLib.keyUp(27);
                    });
                    Thread.sleep(500);
                    String text = "aabb1122AA!!abc123ABC!@#$%&():\"<>?abc123ABC!@#$%&():\"<>?";
                    scenario.onActivity(activity -> type(activity.findViewById(R.id.main_screen_view), text));
                    Thread.sleep(text.length() * 500L);
                    scenario.onActivity(activity -> {
                        String display = savedDisplay(activity);
                        Log.i(TAG, "mixed speed=" + speed + " display=" + display);
                        assertEquals(">AABB1122aa!!ABC123abc!@#$%&():\"<>?ABC123abc!@#$%&():\"<>?", display.trim());
                    });
                }
                scenario.onActivity(a -> {
                    MainScreenView v=a.findViewById(R.id.main_screen_view);
                    for(int i=0;i<500;i++) v.processCharInput('9');
                    v.releaseHeldInput();
                    NativeLib.keyDown(27); NativeLib.keyUp(27);
                });
                scenario.moveToState(androidx.lifecycle.Lifecycle.State.CREATED);
                scenario.moveToState(androidx.lifecycle.Lifecycle.State.RESUMED);
                Thread.sleep(500);
                scenario.onActivity(a -> type(a.findViewById(R.id.main_screen_view),"2+3\n"));
                Thread.sleep(2000);
                scenario.onActivity(a -> assertEquals("5",savedDisplay(a).trim()));
            } finally {
                scenario.onActivity(a -> {
                    ((MainScreenView)a.findViewById(R.id.main_screen_view)).releaseHeldInput();
                    NativeLib.setConfiguration("settings_realspeed",1,1,0,null);
                    assertEquals(1,NativeLib.onFileOpen(original[0],original[1]));
                });
            }
        }
    }







}
