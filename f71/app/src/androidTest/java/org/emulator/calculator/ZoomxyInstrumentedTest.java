package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertTrue;

import androidx.test.core.app.ActivityScenario;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.Test;
import org.junit.runner.RunWith;
import org.junit.runners.JUnit4;

import org.emulator.seventy.one.MainActivity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;

/**
 * The Zoomxy port on a real emulator: KMLs with square and non-square
 * LCD zoom load through the real parser (kml.c) and the real JNI, and the
 * LCD geometry the app sees follows the KML:
 * - square Zoom 3 (unchanged skin shape): 396x24 bitmap, 132x8 native grid;
 * - Zoomxy 2 3: 264x24 bitmap, 132x8 native grid — getScreenWidth() 264,
 *   getScreenHeight() 24, getScreenWidthNative() 132, getScreenHeightNative()
 *   8: dots 2 wide, 3 tall;
 * - the square skin reloaded after Zoomxy returns to 396x24 (KillKML reset
 *   keeps a Zoom-only skin square);
 * - Zoom after Zoomxy in one Lcd block: the later directive sets both axes;
 * - Zoomxy 4 1 with Scale 1 4: scale must not round a factor to zero, the
 *   LCD stays 132x8 (both factors clamped to 1);
 * - an exact 2:1 Global Scale on Zoomxy 2 3 doubles the bitmap exactly:
 *   528x48 (the MulDiv shim must not round exact ratios or odd divisors up).
 */
@RunWith(JUnit4.class)
public class ZoomxyInstrumentedTest {

    private static void sleep(int ms) {
        try { Thread.sleep(ms); } catch (InterruptedException e) { /* test timing */ }
    }

    private static File kmlFolder;

    private static String kml(String title, String globalExtra, String lcdZoom) {
        return "Global\r\n"
                + "\tTitle \"" + title + "\"\r\n"
                + "\tAuthor \"Zoomxy test\"\r\n"
                + "\tHardware \"Saturn\"\r\n"
                + "\tModel \"T\"\r\n"
                + "\tRom \"HP71B.ROM\"\r\n"
                + "\tBitmap \"zoomxy-fixture.png\"\r\n"
                + "\tDebug 0\r\n"
                + globalExtra
                + "End\r\n"
                + "\r\n"
                + "Background\r\n"
                + "\tOffset 0 0\r\n"
                + "\tSize 991 501\r\n"
                + "End\r\n"
                + "\r\n"
                + "Lcd\r\n" + lcdZoom + "\tOffset 186 86\r\n"
                + "End\r\n";
    }

    private static void write(String name, String content) throws Exception {
        try (OutputStream out = new FileOutputStream(new File(kmlFolder, name))) {
            out.write(content.getBytes(StandardCharsets.ISO_8859_1));
        }
    }

    /** The skin's bitmap and ROM, copied from the app's bundled assets. */
    private static void copyAsset(String name) throws Exception {
        File to = new File(kmlFolder, name);
        if (to.exists())
            return;
        try (InputStream in = InstrumentationRegistry.getInstrumentation().getTargetContext()
                .getAssets().open("calculators/" + name);
             OutputStream out = new FileOutputStream(to)) {
            byte[] buf = new byte[65536];
            for (int n; (n = in.read(buf)) > 0; )
                out.write(buf, 0, n);
        }
    }

    /** On the main thread without waiting for it to be idle first, as ActivityScenario.onActivity
     *  does: with a calculator running it never is, and each call waited out a timeout. */
    private static void onMain(Runnable r) {
        InstrumentationRegistry.getInstrumentation().runOnMainSync(r);
    }

    private static int load(String name) {
        final int[] result = new int[1];
        onMain(() -> result[0] = NativeLib.onFileNew(name, kmlFolder.getAbsolutePath() + "/"));
        if (result[0] != 1) android.util.Log.e("Zoomxy", name + " did not load; KML log: " + NativeLib.getKMLLog());
        return result[0];
    }

    private static void assertLcd(String what, int width, int height, int nativeWidth, int nativeHeight) {
        final int[] lcd = new int[4];
        for (long end = System.currentTimeMillis() + 5000; System.currentTimeMillis() < end; sleep(100)) {
            onMain(() -> {                 // the geometry, once the load has applied it
                lcd[0] = NativeLib.getScreenWidth();
                lcd[1] = NativeLib.getScreenHeight();
                lcd[2] = NativeLib.getScreenWidthNative();
                lcd[3] = NativeLib.getScreenHeightNative();
            });
            if (lcd[0] == width && lcd[1] == height && lcd[2] == nativeWidth && lcd[3] == nativeHeight)
                break;
        }
        assertEquals(what + ": bitmap width", width, lcd[0]);
        assertEquals(what + ": bitmap height", height, lcd[1]);
        assertEquals(what + ": native grid width", nativeWidth, lcd[2]);
        assertEquals(what + ": native grid height", nativeHeight, lcd[3]);
    }

    @Test
    public void zoomxyGeometryThroughTheRealParser() throws Exception {
        kmlFolder = InstrumentationRegistry.getInstrumentation().getTargetContext().getExternalFilesDir(null);
        assertNotNull(kmlFolder);
        android.graphics.Bitmap backdrop = android.graphics.Bitmap.createBitmap(991, 501, android.graphics.Bitmap.Config.ARGB_8888);
        try (OutputStream out = new FileOutputStream(new File(kmlFolder, "zoomxy-fixture.png"))) {
            assertTrue(backdrop.compress(android.graphics.Bitmap.CompressFormat.PNG, 100, out));
        } finally { backdrop.recycle(); }
        copyAsset("HP71B.ROM");
        write("zoomxy23.kml", kml("Zoomxy 2 3", "", "\tZoomxy 2 3\r\n"));
        write("square3.kml", kml("Square 3", "", "\tZoom 3\r\n"));
        write("zoomxyThenZoom.kml", kml("Zoomxy then Zoom", "", "\tZoomxy 2 3\r\n\tZoom 2\r\n"));
        write("zoomxy41scale14.kml", kml("Zoomxy 4 1 Scale 1 4", "\tScale 1 4\r\n", "\tZoomxy 4 1\r\n"));
        write("scale21zoomxy23.kml", kml("Zoomxy 2 3 Scale 2 1", "\tScale 2 1\r\n", "\tZoomxy 2 3\r\n"));

        try (ActivityScenario<MainActivity> scenario = ActivityScenario.launch(MainActivity.class)) {
          try {
            sleep(1500);                   // first launch may copy the bundled calculator

            assertEquals("Zoomxy 2 3 loads", 1, load("zoomxy23.kml"));
            assertLcd("Zoomxy 2 3", 264, 24, 132, 8);

            assertEquals("square reloads", 1, load("square3.kml"));
            assertLcd("square after Zoomxy", 396, 24, 132, 8);

            assertEquals("Zoom after Zoomxy loads", 1, load("zoomxyThenZoom.kml"));
            assertLcd("Zoom sets both axes", 264, 16, 132, 8);

            assertEquals("Zoomxy 4 1 with Scale 1 4 loads", 1, load("zoomxy41scale14.kml"));
            assertLcd("scaled Zoomxy 4 1 (no zero factor)", 132, 8, 132, 8);

            // exact 2:1 Global Scale: MulDiv must not round an exact ratio up
            // (264*2 = 528 wide, 24*2 = 48 tall; the old shim gave 660x56 by
            // rounding the exact zoom factors 2*2 and 3*2 up to 5 and 7)
            assertEquals("Scale 2 1 on Zoomxy 2 3 loads", 1, load("scale21zoomxy23.kml"));
            assertLcd("exact 2:1 scale of Zoomxy 2 3", 528, 48, 132, 8);

            assertEquals("square again", 1, load("square3.kml"));
            assertLcd("square at the end (no Scale left over)", 396, 24, 132, 8);
          } finally {
            onMain(NativeLib::onFileClose);   // a stopped calculator lets close() find the app idle
          }
        }
        assertTrue(new File(kmlFolder, "zoomxy23.kml").delete());
    }
}
