package org.emulator.calculator;

import android.graphics.Bitmap;
import android.util.Log;
import android.view.MotionEvent;
import android.widget.FrameLayout;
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
import static org.junit.Assume.assumeTrue;

/** Opt-in device test: requires the existing configured HP-71B ROM/state. */
@RunWith(AndroidJUnit4.class)
public class ReviewInputTest {
    @Test public void imeQueueRemainsResponsiveAndCancelsOnDocumentBoundary() throws Exception {
        assumeTrue("Requires a configured real ROM/state; opt in with -e reviewConfiguredState true",
                "true".equals(InstrumentationRegistry.getArguments().getString("reviewConfiguredState")));
        try (ActivityScenario<MainActivity> scenario = ActivityScenario.launch(MainActivity.class)) {
            Thread.sleep(2000);
            scenario.onActivity(activity -> {
                // A moving view changes local coordinates, not screen coordinates.
                // Simulate two 10px physical moves while the second local X stays20.
                LCDOverlappingView lcd = new LCDOverlappingView(activity, new MainScreenView(activity));
                lcd.setOverlappingLCDMode(LCDOverlappingView.OVERLAPPING_LCD_MODE_MANUAL);
                lcd.setLayoutParams(new FrameLayout.LayoutParams(200, 60));
                MotionEvent down = MotionEvent.obtain(0, 0, MotionEvent.ACTION_DOWN, 10, 10, 0);
                MotionEvent first = MotionEvent.obtain(0, 1, MotionEvent.ACTION_MOVE, 20, 10, 0);
                MotionEvent second = MotionEvent.obtain(0, 2, MotionEvent.ACTION_MOVE, 30, 10, 0);
                second.offsetLocation(-10, 0);
                assertEquals(20f, second.getX(), 0f);
                assertEquals(30f, second.getRawX(), 0f);
                lcd.onTouchEvent(down); lcd.onTouchEvent(first); lcd.onTouchEvent(second);
                assertEquals(20, ((FrameLayout.LayoutParams) lcd.getLayoutParams()).leftMargin);
                down.recycle(); first.recycle(); second.recycle();
                assertTrue("Configure a real HP-71B state before this test", NativeLib.isDocumentAvailable());
                Log.i("Emu71Review", "before state=" + NativeLib.getState() + " model=" + NativeLib.getCurrentModel());
                MainScreenView view = activity.findViewById(R.id.main_screen_view);
                for (int i = 0; i < 500; i++) view.processCharInput('9');
                view.releaseHeldInput(); // none of the queued old-document input may run
                NativeLib.keyDown(27); NativeLib.keyUp(27); // ON/ATTN
            });
            Thread.sleep(500); // let the ROM finish its ON/ATTN wakeup before entry
            scenario.onActivity(activity -> {
                MainScreenView view = activity.findViewById(R.id.main_screen_view);
                for (char c : "2+3\n".toCharArray()) view.processCharInput(c);
            });
            InstrumentationRegistry.getInstrumentation().waitForIdleSync();
            Thread.sleep(1000);
            scenario.onActivity(activity -> {
                assertTrue(NativeLib.isDocumentAvailable());
                assertEquals(0, NativeLib.getState()); // SM_RUN
                MainScreenView view = activity.findViewById(R.id.main_screen_view);
                try (FileOutputStream out = new FileOutputStream(new File(activity.getExternalFilesDir(null), "review-input.png"))) {
                    view.getBitmap().compress(Bitmap.CompressFormat.PNG, 100, out);
                } catch (Exception e) { throw new AssertionError(e); }
                Log.i("Emu71Review", "after state=" + NativeLib.getState());
            });
        }
    }
}
