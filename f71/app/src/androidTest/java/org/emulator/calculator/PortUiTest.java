package org.emulator.calculator;
import androidx.test.core.app.ActivityScenario;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;
import org.emulator.seventy.one.MainActivity;
import org.emulator.seventy.one.PortSettingsFragment;
import org.emulator.seventy.one.R;
import org.junit.Test;
import org.junit.runner.RunWith;
import static androidx.test.espresso.Espresso.*;
import static androidx.test.espresso.action.ViewActions.*;
import static androidx.test.espresso.matcher.ViewMatchers.*;
import static androidx.test.espresso.assertion.ViewAssertions.matches;
import static org.hamcrest.Matchers.*;
import static org.junit.Assert.*;
@RunWith(AndroidJUnit4.class)
public class PortUiTest {
    @Test public void invalidTcpFormStaysOpenAndDoesNotMutateConfiguration() throws Exception {
        org.junit.Assume.assumeTrue("true".equals(InstrumentationRegistry.getArguments().getString("reviewConfiguredState")));
        try(ActivityScenario<MainActivity> scenario=ActivityScenario.launch(MainActivity.class)) {
            Thread.sleep(1200);
            String[] original=new String[2];
            scenario.onActivity(a -> {original[0]=NativeLib.getCurrentFilename();original[1]=NativeLib.getEmuDirectory();});
            try {
                onView(withId(R.id.drawer_layout)).perform(androidx.test.espresso.contrib.DrawerActions.open());
                onView(withId(R.id.nav_view)).perform(androidx.test.espresso.contrib.NavigationViewActions.navigateTo(R.id.nav_port_configuration));
                onView(withId(R.id.buttonAdd)).perform(click());
                scenario.onActivity(a -> {
                    androidx.fragment.app.Fragment f=a.getSupportFragmentManager().findFragmentByTag("PortConfigurationFragment");
                    ((android.widget.Spinner)f.requireView().findViewById(R.id.spinnerType)).setSelection(3);
                });
                onView(withId(R.id.buttonTCPIP)).perform(click());
                String[] host=new String[1]; int[] old=new int[3];
                scenario.onActivity(a -> {
                    old[0]=PortSettingsFragment.getPortCfgModuleIndex(1);
                    host[0]=PortSettingsFragment.getPortCfgString(1,old[0],8);
                    old[1]=PortSettingsFragment.getPortCfgInteger(1,old[0],9);
                    old[2]=PortSettingsFragment.getPortCfgInteger(1,old[0],10);
                });
                onView(withId(R.id.editTextAddrOut)).perform(replaceText("must-not-be-saved"),androidx.test.espresso.action.ViewActions.closeSoftKeyboard());
                onView(withId(R.id.editTextPortOut)).perform(replaceText("65536"),androidx.test.espresso.action.ViewActions.closeSoftKeyboard());
                onView(withId(R.id.editTextPortIn)).perform(replaceText("0"),androidx.test.espresso.action.ViewActions.closeSoftKeyboard());
                onView(withId(android.R.id.button1)).perform(click());
                onView(withId(R.id.editTextPortOut)).check(matches(hasErrorText("Enter a decimal port from 1 to 65535")));
                onView(withId(R.id.editTextPortIn)).check(matches(hasErrorText("Enter a decimal port from 1 to 65535")));
                scenario.onActivity(a -> {
                    assertEquals(host[0],PortSettingsFragment.getPortCfgString(1,old[0],8));
                    assertEquals(old[1],PortSettingsFragment.getPortCfgInteger(1,old[0],9));
                    assertEquals(old[2],PortSettingsFragment.getPortCfgInteger(1,old[0],10));
                });
                onView(withId(android.R.id.button2)).perform(click());
            } finally {
                scenario.onActivity(a -> {
                    androidx.fragment.app.Fragment f=a.getSupportFragmentManager().findFragmentByTag("PortConfigurationFragment");
                    if(f instanceof androidx.fragment.app.DialogFragment) ((androidx.fragment.app.DialogFragment)f).dismissNow();
                    if(original[0]!=null && !original[0].isEmpty()) // a new calculator has no file to open again
                        assertEquals(1,NativeLib.onFileOpen(original[0],original[1]));
                });
            }
        }
    }
}
