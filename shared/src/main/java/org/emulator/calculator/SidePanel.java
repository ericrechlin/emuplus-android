// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import android.content.Context;
import android.content.SharedPreferences;
import android.content.res.Configuration;
import android.graphics.Color;
import android.util.TypedValue;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;
import android.widget.LinearLayout;

import androidx.annotation.NonNull;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.graphics.Insets;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowInsetsCompat;
import androidx.fragment.app.Fragment;
import androidx.fragment.app.FragmentManager;

import com.google.android.material.tabs.TabLayout;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

/**
 * The optional side panel: the printer or Stack and Registers beside the calculator, as the side pane of
 * Nonpareil+. It shows only what the open calculator has, and nothing when it has neither.
 */
public final class SidePanel {

    public static final int PRINTER = 1, REGISTERS = 2;
    private static final String PREFS = "side-panel", TOOL = "tool", TAG = "side-panel";
    private static final long POLL_MS = 500;

    private final AppCompatActivity activity;
    private final PrinterSimulator printer;
    private final LinearLayout split, panel;
    private final View calculator;
    private final View splitter;
    private final TabLayout tabs;
    private final SharedPreferences prefs;
    private final List<Integer> tools = new ArrayList<>();
    private boolean enabled, filling, left;
    private int shown;                                  // the tool in the panel, 0: none

    private final Runnable poll = new Runnable() {
        @Override
        public void run() {
            if (!enabled || activity.isDestroyed()) return;
            update();
            split.postDelayed(this, POLL_MS);
        }
    };

    /** Puts the (closed) panel beside the calculator's view. */
    public static SidePanel install(@NonNull AppCompatActivity activity, @NonNull View calculator,
                                    @NonNull PrinterSimulator printer) {
        return new SidePanel(activity, calculator, printer);
    }

    private SidePanel(AppCompatActivity activity, View calculator, PrinterSimulator printer) {
        this.activity = activity;
        this.printer = printer;
        prefs = activity.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
        // a panel brought back with a recreated activity belongs to the old one
        FragmentManager manager = activity.getSupportFragmentManager();
        Fragment old = manager.findFragmentByTag(TAG);
        if (old != null) manager.beginTransaction().remove(old).commitNowAllowingStateLoss();

        ViewGroup parent = (ViewGroup) calculator.getParent();
        int index = parent.indexOfChild(calculator);
        ViewGroup.LayoutParams params = calculator.getLayoutParams();
        parent.removeView(calculator);
        split = new LinearLayout(activity) {
            @Override
            protected void onSizeChanged(int w, int h, int oldWidth, int oldHeight) {
                super.onSizeChanged(w, h, oldWidth, oldHeight);
                post(SidePanel.this::resize);
            }
        };
        split.setOrientation(LinearLayout.HORIZONTAL);
        this.calculator = calculator;
        splitter = new View(activity);
        splitter.setBackgroundColor(Color.rgb(68, 76, 84));
        splitter.setContentDescription("Side panel splitter");
        splitter.setOnTouchListener(this::drag);
        split.addView(splitter, new LinearLayout.LayoutParams(dp(10), ViewGroup.LayoutParams.MATCH_PARENT));

        panel = new LinearLayout(activity);
        panel.setOrientation(LinearLayout.VERTICAL);
        // the keys of a hardware keyboard stay with the calculator
        panel.setDescendantFocusability(ViewGroup.FOCUS_BLOCK_DESCENDANTS);
        panel.setBackgroundColor(themeColor());
        ViewCompat.setOnApplyWindowInsetsListener(panel, (v, insets) -> {
            Insets bars = insets.getInsets(WindowInsetsCompat.Type.systemBars() | WindowInsetsCompat.Type.displayCutout());
            // the side of the window it is on has the bars (the edge it shares with the calculator has none)
            v.setPadding(left ? bars.left : 0, bars.top, left ? 0 : bars.right, bars.bottom);
            return insets;
        });
        tabs = new TabLayout(activity);
        tabs.setTabMode(TabLayout.MODE_AUTO);
        tabs.addOnTabSelectedListener(new TabLayout.OnTabSelectedListener() {
            @Override
            public void onTabSelected(TabLayout.Tab tab) {
                if (!filling) select((Integer) tab.getTag());
            }

            @Override
            public void onTabUnselected(TabLayout.Tab tab) {
            }

            @Override
            public void onTabReselected(TabLayout.Tab tab) {
            }
        });
        panel.addView(tabs, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
        FrameLayout content = new FrameLayout(activity);
        content.setId(R.id.side_panel_content);
        panel.addView(content, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));
        arrange();
        parent.addView(split, index, params);
        splitter.setVisibility(View.GONE);
        panel.setVisibility(View.GONE);
    }

    /** Calculator, splitter and panel in a row; the panel first when it is on the left. */
    private void arrange() {
        split.removeAllViews();
        LinearLayout.LayoutParams calculatorPlace = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.MATCH_PARENT, 1f);
        LinearLayout.LayoutParams splitterPlace = new LinearLayout.LayoutParams(dp(10), ViewGroup.LayoutParams.MATCH_PARENT);
        LinearLayout.LayoutParams panelPlace = new LinearLayout.LayoutParams(
                panel.getLayoutParams() == null ? dp(180) : panel.getLayoutParams().width, ViewGroup.LayoutParams.MATCH_PARENT);
        if (left) {
            split.addView(panel, panelPlace);
            split.addView(splitter, splitterPlace);
            split.addView(calculator, calculatorPlace);
        } else {
            split.addView(calculator, calculatorPlace);
            split.addView(splitter, splitterPlace);
            split.addView(panel, panelPlace);
        }
        ViewCompat.requestApplyInsets(panel);
    }

    /** True when the panel is on the left of the calculator. */
    public boolean isLeft() {
        return left;
    }

    /** The setting "Side panel on the left": the panel and the calculator change places. */
    public void setLeft(boolean onTheLeft) {
        if (left == onTheLeft) return;
        left = onTheLeft;
        arrange();
        split.post(this::resize);
    }

    /** The color of the window behind the panel, which the calculator takes too while the panel is there. */
    private int themeColor() {
        TypedValue background = new TypedValue();
        activity.getTheme().resolveAttribute(android.R.attr.colorBackground, background, true);
        return background.data;
    }

    private void followTheme(boolean on) {
        View view = calculator.findViewById(R.id.main_screen_view);
        if (view instanceof MainScreenView) ((MainScreenView) view).setThemeBackground(on ? themeColor() : 0);
    }

    /**
     * The two settings as they are now. They are one value for every calculator, and another calculator
     * (another process) may have changed them while this one was behind it.
     */
    public void refresh(boolean on, boolean onTheLeft) {
        setLeft(onTheLeft);
        if (on != enabled) setEnabled(on);
    }

    /** The setting. */
    public void setEnabled(boolean on) {
        enabled = on;
        split.removeCallbacks(poll);
        if (on) poll.run();
        else close();
    }

    /** Shows the tool in the panel; false when the panel does not have it (the caller opens its screen). */
    public boolean show(int tool) {
        if (!enabled) return false;
        update();
        if (!tools.contains(tool)) return false;
        TabLayout.Tab tab = tabs.getTabAt(tools.indexOf(tool));
        if (tab != null) tab.select();
        return true;
    }

    /** The HP calculators with an infrared printer port. The model letters mean different things in each family. */
    static boolean hasPrinter(String family, int model, String title) {
        switch (family) {
            case "f28":
                return true;
            case "f42":                                     // 17B 17BII 19BII 27S 28S 42S
                return "TUYMOD".indexOf(model) >= 0;
            case "f48":                                     // 38G 48SX 48G/GX 48gII 49g+/50g, 39G but not 40G
                if (model == 'E') return title == null || !title.toLowerCase(Locale.ROOT).contains("40g");
                return "6SG2Q".indexOf(model) >= 0;
            default:
                return false;
        }
    }

    /** Stack and Registers is an Emu42+ screen, not there for the HP-28S. */
    static boolean hasRegisters(String family, int model) {
        return "f42".equals(family) && model != 'O';
    }

    private void update() {
        List<Integer> now = new ArrayList<>();
        if (NativeLib.isDocumentAvailable()) {
            int model = NativeLib.getCurrentModel();
            String family = Family.id();
            if (hasPrinter(family, model, NativeLib.getKMLTitle())) now.add(PRINTER);
            if (hasRegisters(family, model)) now.add(REGISTERS);
        }
        FragmentManager manager = activity.getSupportFragmentManager();
        if (manager.isStateSaved()) return;
        if (now.equals(tools) && (now.isEmpty() || shown != 0)) return;
        tools.clear();
        tools.addAll(now);
        if (tools.isEmpty()) {
            close();
            return;
        }
        filling = true;
        tabs.removeAllTabs();
        int wanted = prefs.getInt(TOOL, PRINTER);
        if (!tools.contains(wanted)) wanted = tools.get(0);
        for (int tool : tools) {
            TabLayout.Tab tab = tabs.newTab().setTag(tool).setText(tool == PRINTER
                    ? R.string.side_panel_printer : R.string.side_panel_registers);
            tabs.addTab(tab, tool == wanted);
        }
        filling = false;
        splitter.setVisibility(View.VISIBLE);
        panel.setVisibility(View.VISIBLE);
        followTheme(true);
        resize();
        fill(wanted);
    }

    private void select(int tool) {
        prefs.edit().putInt(TOOL, tool).apply();
        if (tool != shown) fill(tool);
    }

    private void fill(int tool) {
        FragmentManager manager = activity.getSupportFragmentManager();
        if (manager.isStateSaved()) return;
        Fragment fragment;
        if (tool == PRINTER) {
            PrinterSimulatorFragment page = new PrinterSimulatorFragment();
            page.setPrinterSimulator(printer);
            fragment = page;
        } else
            fragment = new RegistersFragment();
        shown = tool;
        manager.beginTransaction().replace(R.id.side_panel_content, fragment, TAG).commitNowAllowingStateLoss();
    }

    private void close() {
        tools.clear();
        shown = 0;
        splitter.setVisibility(View.GONE);
        panel.setVisibility(View.GONE);
        followTheme(false);
        FragmentManager manager = activity.getSupportFragmentManager();
        Fragment old = manager.findFragmentByTag(TAG);
        if (old != null && !manager.isStateSaved()) manager.beginTransaction().remove(old).commitNowAllowingStateLoss();
    }

    private boolean landscape() {
        return activity.getResources().getConfiguration().orientation == Configuration.ORIENTATION_LANDSCAPE;
    }

    private String shareKey() {
        return landscape() ? "shareL" : "shareP";
    }

    /** The panel's width: the wanted share of the window, both sides staying usable. */
    static int width(int window, int wanted, int splitter, int panelMin, int calculatorMin) {
        int available = Math.max(0, window - splitter);
        int low = Math.min(panelMin, available * 3 / 10);
        int high = available - Math.min(calculatorMin, available * 52 / 100);
        return Math.max(low, Math.min(high, wanted));
    }

    private void resize() {
        int window = split.getWidth();
        if (window <= 0 || panel.getVisibility() != View.VISIBLE) return;
        float share = prefs.getFloat(shareKey(), landscape() ? 0.38f : 0.45f);
        setWidth(width(window, Math.round(window * share), dp(10), dp(180), dp(240)));
    }

    private void setWidth(int width) {
        ViewGroup.LayoutParams params = panel.getLayoutParams();
        if (params.width == width) return;
        params.width = width;
        panel.setLayoutParams(params);
    }

    private float downX;
    private int downWidth;

    private boolean drag(View bar, MotionEvent event) {
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                downX = event.getRawX();
                downWidth = panel.getWidth();
                bar.getParent().requestDisallowInterceptTouchEvent(true);
                return true;
            case MotionEvent.ACTION_MOVE: {
                int window = split.getWidth();
                int moved = Math.round(event.getRawX() - downX);
                int width = width(window, downWidth + (left ? moved : -moved), dp(10), dp(180), dp(240));
                setWidth(width);
                prefs.edit().putFloat(shareKey(), width / (float) window).apply();
                return true;
            }
            default:
                return true;
        }
    }

    private int dp(int n) {
        return Math.round(n * activity.getResources().getDisplayMetrics().density);
    }
}
