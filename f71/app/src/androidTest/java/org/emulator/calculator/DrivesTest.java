// SPDX-License-Identifier: GPL-2.0-or-later
package org.emulator.calculator;

import static androidx.test.espresso.Espresso.onView;
import static androidx.test.espresso.action.ViewActions.click;
import static androidx.test.espresso.matcher.RootMatchers.isDialog;
import static androidx.test.espresso.matcher.ViewMatchers.withId;
import static androidx.test.espresso.matcher.ViewMatchers.withText;
import static org.hamcrest.Matchers.startsWith;
import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNotEquals;

import androidx.test.core.app.ActivityScenario;
import androidx.test.espresso.contrib.DrawerActions;
import androidx.test.espresso.contrib.NavigationViewActions;
import androidx.test.ext.junit.runners.AndroidJUnit4;

import org.emulator.seventy.one.MainActivity;
import org.emulator.seventy.one.R;
import org.junit.Test;
import org.junit.runner.RunWith;

/** An HP-IL disk image that no drive uses any more can be attached again. */
@RunWith(AndroidJUnit4.class)
public class DrivesTest {
    private static void menu(int item) {
        onView(withId(R.id.drawer_layout)).perform(DrawerActions.open());
        onView(withId(R.id.nav_view)).perform(NavigationViewActions.navigateTo(item));
    }

    private static void tap(String text) {
        onView(withText(startsWith(text))).inRoot(isDialog()).perform(click());
    }

    private static String image() {
        String[] status = LargeScreen.driveStatus(2);
        return "1".equals(status[0]) ? status[2] : "";
    }

    @Test public void anEjectedImageCanBeAttachedAgain() {
        try (ActivityScenario<MainActivity> scenario = ActivityScenario.launch(MainActivity.class)) {
            menu(R.id.nav_hpil_drives);
            tap("HDRIVE2");
            tap("New blank image");
            onView(withId(android.R.id.button1)).inRoot(isDialog()).perform(click());
            String first = image();
            assertNotEquals("", first);
            tap("HDRIVE2");
            tap("Eject");
            assertEquals("", image());
            tap("HDRIVE2");
            tap("Images used before");
            tap(new java.io.File(first).getName());
            assertEquals(first, image());
            tap("HDRIVE2");
            tap("Eject");
            onView(withId(android.R.id.button2)).inRoot(isDialog()).perform(click());
            new java.io.File(first).delete();
        }
    }
}
