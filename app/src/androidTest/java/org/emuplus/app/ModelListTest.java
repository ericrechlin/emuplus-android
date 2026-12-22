package org.emuplus.app;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

import android.content.Context;
import android.content.Intent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ListAdapter;
import android.widget.ListView;

import androidx.test.core.app.ActivityScenario;
import androidx.test.ext.junit.runners.AndroidJUnit4;
import androidx.test.platform.app.InstrumentationRegistry;

import org.junit.Test;
import org.junit.runner.RunWith;

import java.util.ArrayList;
import java.util.List;

/** The list of calculators: the first start and New are the same screen, one entry per calculator. */
@RunWith(AndroidJUnit4.class)
public class ModelListTest {
    private static List<String> rows() {
        Context context = InstrumentationRegistry.getInstrumentation().getTargetContext();
        Intent intent = new Intent(context, ModelListActivity.class);
        List<String> out = new ArrayList<>();
        try (ActivityScenario<ModelListActivity> scenario = ActivityScenario.launch(intent)) {
            scenario.onActivity(activity -> {
                ListView list = find(activity.getWindow().getDecorView());
                ListAdapter adapter = list.getAdapter();
                for (int i = 0; i < adapter.getCount(); i++)
                    out.add(((android.widget.TextView) adapter.getView(i, null, list)).getText().toString());
            });
        }
        return out;
    }

    private static ListView find(View view) {
        if (view instanceof ListView) return (ListView) view;
        if (view instanceof ViewGroup) {
            ViewGroup group = (ViewGroup) view;
            for (int i = 0; i < group.getChildCount(); i++) {
                ListView found = find(group.getChildAt(i));
                if (found != null) return found;
            }
        }
        return null;
    }

    @Test public void theListHasOneEntryPerCalculator() {
        List<String> shown = rows();
        // four group headings (shown in capitals) and the 27 main versions
        assertEquals(shown.toString(), 4 + 27, shown.size());
        // a row is the calculator's name, with what sets it apart on a second line
        List<String> names = new ArrayList<>();
        for (String row : shown) names.add(row.split("\n")[0]);
        assertTrue(shown.toString(), names.contains("HP-10B"));
        assertTrue(shown.toString(), names.contains("HP 50g"));
        assertTrue(shown.toString(), names.contains("HP-71B"));
        for (String row : shown)
            assertFalse(row, row.matches(".* (New Style|50th Anniversary|Recessed Bezel|International)"));
    }

    @Test public void theHp28sStandUnderGraphing() throws Exception {
        List<String> names = new ArrayList<>();
        for (String row : rows()) names.add(row.split("\n")[0]);
        int graphing = -1;
        for (int i = 0; i < names.size(); i++) if (names.get(i).equalsIgnoreCase("Graphing")) graphing = i;
        assertTrue(names.toString(), graphing >= 0);
        assertEquals(java.util.Arrays.asList("HP-28C", "HP-28S", "HP 38G"), names.subList(graphing + 1, graphing + 4));
        final int first = graphing - 4;
        Context context = InstrumentationRegistry.getInstrumentation().getTargetContext();
        try (ActivityScenario<ModelListActivity> scenario = ActivityScenario.launch(new Intent(context, ModelListActivity.class))) {
            scenario.onActivity(activity -> find(activity.getWindow().getDecorView()).setSelection(first));
            android.os.SystemClock.sleep(1500);
            java.io.File folder = new java.io.File(context.getExternalFilesDir(null), "shots");
            folder.mkdirs();
            try (java.io.FileOutputStream out = new java.io.FileOutputStream(new java.io.File(folder, "model-list.png"))) {
                InstrumentationRegistry.getInstrumentation().getUiAutomation().takeScreenshot()
                        .compress(android.graphics.Bitmap.CompressFormat.PNG, 90, out);
            }
        }
    }

    @Test public void aScrolledListStaysBelowTheClock() {
        Context context = InstrumentationRegistry.getInstrumentation().getTargetContext();
        try (ActivityScenario<ModelListActivity> scenario = ActivityScenario.launch(new Intent(context, ModelListActivity.class))) {
            android.os.SystemClock.sleep(1500);
            scenario.onActivity(activity -> find(activity.getWindow().getDecorView()).setSelectionFromTop(5, -20));
            android.os.SystemClock.sleep(1500);
            scenario.onActivity(activity -> {
                View decor = activity.getWindow().getDecorView();
                int clock = decor.getRootWindowInsets().getSystemWindowInsetTop();
                assertTrue("the phone shows a status bar", clock > 0);
                ListView list = find(decor);
                assertEquals("the list is scrolled", 5, list.getFirstVisiblePosition());
                for (int i = 0; i < list.getChildCount(); i++) {
                    android.graphics.Rect seen = new android.graphics.Rect();
                    if (list.getChildAt(i).getGlobalVisibleRect(seen))
                        assertTrue("row " + i + " is drawn from " + seen.top + ", the clock ends at " + clock, seen.top >= clock);
                }
            });
        }
    }
}
