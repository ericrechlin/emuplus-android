package org.emulator.calculator;

import android.os.Bundle;
import android.view.accessibility.AccessibilityNodeInfo;
import androidx.test.core.app.ActivityScenario;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;
import org.emulator.seventy.one.MainActivity;
import org.emulator.seventy.one.R;
import org.junit.Test;
import org.junit.runner.RunWith;
import static androidx.test.espresso.Espresso.onView;
import static androidx.test.espresso.action.ViewActions.click;
import static androidx.test.espresso.matcher.ViewMatchers.*;
import static androidx.test.espresso.assertion.ViewAssertions.matches;
import static org.hamcrest.Matchers.*;
import static org.junit.Assert.*;

@RunWith(AndroidJUnit4.class)
public class LifUiTest {
    private AccessibilityNodeInfo find(AccessibilityNodeInfo node,String text,boolean edit) {
        if(node==null) return null;
        if(edit ? node.isEditable() : text.equalsIgnoreCase(String.valueOf(node.getText())) || text.equalsIgnoreCase(String.valueOf(node.getContentDescription()))) return node;
        for(int i=0;i<node.getChildCount();i++) {
            AccessibilityNodeInfo found=find(node.getChild(i),text,edit);
            if(found!=null) return found;
        }
        return null;
    }
    private AccessibilityNodeInfo scrollable(AccessibilityNodeInfo node) {
        if(node==null) return null;
        AccessibilityNodeInfo best=node.isScrollable()?node:null;
        android.graphics.Rect rect=new android.graphics.Rect();
        int height=0; if(best!=null) {best.getBoundsInScreen(rect);height=rect.height();}
        for(int i=0;i<node.getChildCount();i++) {
            AccessibilityNodeInfo found=scrollable(node.getChild(i));
            if(found!=null) {found.getBoundsInScreen(rect);if(rect.height()>height){best=found;height=rect.height();}}
        }
        return best;
    }
    private void dump(AccessibilityNodeInfo n) {
        if(n==null) return;
        android.util.Log.i("LifPicker","text="+n.getText()+" desc="+n.getContentDescription()+" scroll="+n.isScrollable()+" class="+n.getClassName());
        for(int i=0;i<n.getChildCount();i++) dump(n.getChild(i));
    }
    private AccessibilityNodeInfo waitNode(String text,boolean edit) throws Exception {
        for(int i=0;i<100;i++) {
            AccessibilityNodeInfo n=find(InstrumentationRegistry.getInstrumentation().getUiAutomation().getRootInActiveWindow(),text,edit);
            if(n!=null) return n;
            if(text.endsWith(".lif") && i%5==4) {
                AccessibilityNodeInfo list=scrollable(InstrumentationRegistry.getInstrumentation().getUiAutomation().getRootInActiveWindow());
                if(list!=null) android.util.Log.i("LifPicker","scroll="+list.performAction(AccessibilityNodeInfo.ACTION_SCROLL_FORWARD));
            }
            Thread.sleep(100);
        }
        dump(InstrumentationRegistry.getInstrumentation().getUiAutomation().getRootInActiveWindow());
        throw new AssertionError("system picker missing "+text);
    }
    private void tap(String text) throws Exception {
        AccessibilityNodeInfo n=waitNode(text,false);
        while(n!=null && !n.isClickable()) n=n.getParent();
        assertNotNull(n); assertTrue(n.performAction(AccessibilityNodeInfo.ACTION_CLICK));
    }
    private void menu(ActivityScenario<MainActivity> scenario,int id) {
        onView(withId(R.id.drawer_layout)).perform(androidx.test.espresso.contrib.DrawerActions.open());
        onView(withId(R.id.nav_view)).perform(androidx.test.espresso.contrib.NavigationViewActions.navigateTo(id));
    }
    /** Where the system's file picker saves on a device nobody has used it on yet. */
    private static final String EXPORTED="/sdcard/Download/lif-ui-export.lif";
    private static String shell(String command) throws Exception {
        try(java.util.Scanner out=new java.util.Scanner(new android.os.ParcelFileDescriptor.AutoCloseInputStream(
                InstrumentationRegistry.getInstrumentation().getUiAutomation().executeShellCommand(command))).useDelimiter("\\A")) {
            return out.hasNext()?out.next():"";
        }
    }
    @Test public void actualDrawerAndSystemPickerExport() throws Exception {
        org.junit.Assume.assumeTrue("true".equals(InstrumentationRegistry.getArguments().getString("reviewConfiguredState")));
        try(ActivityScenario<MainActivity> scenario=ActivityScenario.launch(MainActivity.class)) {
            Thread.sleep(1500);
            String[] original=new String[3];
            scenario.onActivity(a -> {
                original[0]=NativeLib.getCurrentFilename(); original[1]=NativeLib.getEmuDirectory(); original[2]=NativeLib.getCurrentKml();
                for(char c:"10 A=1\n".toCharArray()) ((MainScreenView)a.findViewById(R.id.main_screen_view)).processCharInput(c); // a WORKFILE to export
            });
            shell("rm -f "+EXPORTED);
            Thread.sleep(3000);
            try {
                menu(scenario,R.id.nav_save_object);
                onView(withId(android.R.id.button1)).check(matches(not(isEnabled())));
                onView(withText(startsWith("workfile"))).perform(click());
                onView(withId(android.R.id.button1)).check(matches(isEnabled())).perform(click());
                Bundle args=new Bundle(); args.putCharSequence(AccessibilityNodeInfo.ACTION_ARGUMENT_SET_TEXT_CHARSEQUENCE,"lif-ui-export.lif");
                assertTrue(waitNode("filename",true).performAction(AccessibilityNodeInfo.ACTION_SET_TEXT,args));
                tap("Save"); Thread.sleep(1200);
                assertEquals("1024",shell("stat -c %s "+EXPORTED).trim());
                shell("rm -f "+EXPORTED);
            } finally {
                AccessibilityNodeInfo root=InstrumentationRegistry.getInstrumentation().getUiAutomation().getRootInActiveWindow();
                if(root!=null && String.valueOf(root.getPackageName()).contains("documentsui")) {
                    InstrumentationRegistry.getInstrumentation().getUiAutomation().executeShellCommand("input keyevent 4").close();
                    Thread.sleep(500);
                }
                scenario.onActivity(a -> SavedState.openAgain(original[0],original[1]));
            }
        }
    }
}
