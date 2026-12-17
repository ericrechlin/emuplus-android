// Saturn debugger and disassembler panel: registers, disassembly, breakpoints
// and memory, after the emu-web Debugger and Memory tabs and the Windows
// debugger. Phones get one tabbed pane; screens of 600 dp and wider show the
// code and breakpoints beside the registers and memory.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import android.app.Dialog;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.DialogInterface;
import android.content.res.ColorStateList;
import android.content.res.Configuration;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.text.InputFilter;
import android.text.InputType;
import android.text.SpannableStringBuilder;
import android.text.Spanned;
import android.text.style.ForegroundColorSpan;
import android.text.style.StyleSpan;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.view.WindowManager;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Spinner;
import android.widget.TextView;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.appcompat.app.AppCompatDialogFragment;
import androidx.core.graphics.Insets;
import androidx.core.view.ViewCompat;
import androidx.core.view.WindowInsetsCompat;
import androidx.fragment.app.FragmentManager;

import com.google.android.material.tabs.TabLayout;

import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;

public class DebuggerFragment extends AppCompatDialogFragment {

    public static final String TAG = "DebuggerFragment";

    private static final int PHONE_CODE_LINES = 40;
    private static final int WIDE_CODE_LINES = 120;
    private static final int PHONE_MEM_NIBBLES = 256;    // 16 rows
    private static final int WIDE_MEM_NIBBLES = 512;     // 32 rows
    private static final int POLL_MS = 60;
    private static final int STOP_WAIT_MS = 40;
    private static final int WIDE_LAYOUT_DP = 600;

    // View state, kept across rotation and layout changes
    private boolean followPc = true;      // code pane starts at PC
    private int codeTop = 0;              // first address shown when not following
    private boolean classSyntax = false;  // Windows "class" mnemonics instead of HP
    private int memAddr = 0;
    private int memMapId = 0;
    private int memMapMask = DebuggerModel.SATURN_ADDR_MASK;
    private int tabIndex = 0;
    private int lastPc, lastD0, lastD1;
    private int lastStopSeq = -1;
    private Boolean uiStopped;            // null until first render; mirrors running/stopped controls
    private int[] codeAddrs = new int[0];
    private List<DebuggerModel.MemoryMap> memMaps = new ArrayList<>();
    private boolean settingMapSpinner;
    private int addressValue;            // last address read from an input field

    private boolean sessionClosed;        // native session released
    private boolean pollPending;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Runnable poll = new Runnable() {
        @Override
        public void run() {
            pollPending = false;
            if (sessionClosed || !isAdded()) return;
            if (!DebuggerNative.dbgIsActive()) {
                closeAndDismiss();
            } else if (DebuggerNative.dbgIsStopped()) {
                refreshStopped();
            } else {
                showRunning();
                schedulePoll();
            }
        }
    };

    // Theme colors
    private int colBackground, colCard, colInset, colBorder, colText, colMuted, colAccent;
    private int colPcRow, colChanged, colBreakpoint, colRun, colStop;

    // Controls
    private TextView statusView;
    private Button runStopButton;
    private Button stepIntoButton, stepOverButton, stepOutButton;
    private Button regsApplyButton, memWriteButton;

    // Layout hosts
    private FrameLayout contentHost;
    private boolean wideLayout;
    private TabLayout tabs;

    // Panes
    private LinearLayout codePane, regsPane, breaksPane, memPane;
    private TextView summaryView;
    private EditText codeAddressInput;
    private Button syntaxButton;
    private LinearLayout codeList;
    private TextView regsView;
    private EditText pcInput, d0Input, d1Input, pInput;
    private EditText bpAddressInput;
    private Spinner bpTypeSpinner;
    private int[] bpTypes;
    private LinearLayout bpList;
    private Spinner mapSpinner;
    private TextView mapSizeView;
    private EditText memAddressInput, memWriteInput;
    private TextView memView;

    public static void show(@NonNull FragmentManager manager) {
        if (manager.findFragmentByTag(TAG) != null) return;
        new DebuggerFragment().show(manager, TAG);
    }

    /** Ends the debugger session whenever the calculator's own activity goes away. */
    public static void dismissIfShowing(@NonNull FragmentManager manager) {
        DebuggerFragment fragment = (DebuggerFragment) manager.findFragmentByTag(TAG);
        if (fragment != null) {
            fragment.closeAndDismiss();
        } else if (DebuggerNative.dbgIsActive()) {
            DebuggerNative.dbgClose();
        }
    }

    private int id(String name) {
        return Utils.resId(this, "id", name);
    }

    private int dp(int value) {
        return Math.round(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, value,
                getResources().getDisplayMetrics()));
    }

    private GradientDrawable box(int fill, int border, int radiusDp) {
        GradientDrawable drawable = new GradientDrawable();
        drawable.setColor(fill);
        drawable.setCornerRadius(dp(radiusDp));
        if (border != 0) drawable.setStroke(dp(1), border);
        return drawable;
    }

    private void readColors(Context context) {
        boolean dark = (context.getResources().getConfiguration().uiMode & Configuration.UI_MODE_NIGHT_MASK)
                == Configuration.UI_MODE_NIGHT_YES;
        if (dark) {
            colBackground = 0xFF121417; colCard = 0xFF1C2026; colInset = 0xFF0C0E10; colBorder = 0xFF363C46;
            colText = 0xFFE6E9EE; colMuted = 0xFF9AA3B0; colAccent = 0xFF64B5F6; colPcRow = 0xFF17324F;
            colChanged = 0xFFFFB74D; colBreakpoint = 0xFFEF5350; colRun = 0xFF2E7D32; colStop = 0xFFC62828;
        } else {
            colBackground = 0xFFEEF1F5; colCard = 0xFFFFFFFF; colInset = 0xFFF7F9FC; colBorder = 0xFFC6CFDA;
            colText = 0xFF1B1F24; colMuted = 0xFF5B6673; colAccent = 0xFF1565C0; colPcRow = 0xFFD3E4FA;
            colChanged = 0xFFBF360C; colBreakpoint = 0xFFC62828; colRun = 0xFF2E7D32; colStop = 0xFFC62828;
        }
    }

    @Override
    public void onCreate(@Nullable Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setStyle(AppCompatDialogFragment.STYLE_NO_FRAME, Utils.resId(this, "style", "AppTheme"));
        if (savedInstanceState != null) {
            followPc = savedInstanceState.getBoolean("followPc");
            codeTop = savedInstanceState.getInt("codeTop");
            classSyntax = savedInstanceState.getBoolean("classSyntax");
            memAddr = savedInstanceState.getInt("memAddr");
            memMapId = savedInstanceState.getInt("memMapId");
            tabIndex = savedInstanceState.getInt("tabIndex");
        }
    }

    @Override
    public void onSaveInstanceState(@NonNull Bundle outState) {
        super.onSaveInstanceState(outState);
        outState.putBoolean("followPc", followPc);
        outState.putInt("codeTop", followPc ? lastPc : codeTop);
        outState.putBoolean("classSyntax", classSyntax);
        outState.putInt("memAddr", memAddr);
        outState.putInt("memMapId", memMapId);
        outState.putInt("tabIndex", tabIndex);
    }

    @NonNull
    @Override
    public Dialog onCreateDialog(@Nullable Bundle savedInstanceState) {
        Dialog dialog = super.onCreateDialog(savedInstanceState);
        dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
        return dialog;
    }

    @Override
    public void onStart() {
        super.onStart();
        Window window = requireDialog().getWindow();
        if (window != null) {
            window.setLayout(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT);
            window.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE
                    | WindowManager.LayoutParams.SOFT_INPUT_STATE_ALWAYS_HIDDEN);
        }
    }

    @Nullable
    @Override
    public View onCreateView(@NonNull LayoutInflater inflater, @Nullable ViewGroup container,
                             @Nullable Bundle savedInstanceState) {
        Context context = requireContext();
        readColors(context);

        LinearLayout root = new LinearLayout(context);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(colBackground);
        // Keep the panel clear of the status, navigation and display bars.
        ViewCompat.setOnApplyWindowInsetsListener(root, (v, insets) -> {
            Insets bars = insets.getInsets(WindowInsetsCompat.Type.systemBars()
                    | WindowInsetsCompat.Type.displayCutout() | WindowInsetsCompat.Type.ime());
            v.setPadding(bars.left, bars.top, bars.right, bars.bottom);
            return WindowInsetsCompat.CONSUMED;
        });

        root.addView(buildHeader(context));
        root.addView(buildControls(context));

        codePane = buildCodePane(context);
        regsPane = buildRegsPane(context);
        breaksPane = buildBreaksPane(context);
        memPane = buildMemPane(context);

        contentHost = new FrameLayout(context);
        root.addView(contentHost, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));
        arrangePanes(context);

        // The first visit stops before the next instruction, as the Windows debugger does;
        // a recreated panel re-attaches to the open session and leaves the CPU as it was.
        if (!DebuggerNative.dbgOpen(savedInstanceState == null)) {
            scheduleDismiss();
            return root;
        }
        sessionClosed = false;
        if (DebuggerNative.dbgWaitForStop(STOP_WAIT_MS) || DebuggerNative.dbgIsStopped()) {
            refreshStopped();
        } else {
            showRunning();
            schedulePoll();
        }
        return root;
    }

    private void scheduleDismiss() {
        statusView.setText("No calculator to debug.");
        handler.post(this::closeAndDismiss);
    }

    @Override
    public void onConfigurationChanged(@NonNull Configuration newConfig) {
        super.onConfigurationChanged(newConfig);
        if (contentHost != null) arrangePanes(requireContext());
    }

    private void arrangePanes(Context context) {
        wideLayout = getResources().getConfiguration().screenWidthDp >= WIDE_LAYOUT_DP;
        detach(codePane);
        detach(regsPane);
        detach(breaksPane);
        detach(memPane);
        contentHost.removeAllViews();
        tabs = null;
        summaryView.setVisibility(wideLayout ? View.GONE : View.VISIBLE);

        if (wideLayout) {
            LinearLayout columns = new LinearLayout(context);
            columns.setOrientation(LinearLayout.HORIZONTAL);
            columns.setPadding(dp(6), dp(6), dp(6), dp(6));

            LinearLayout left = paneColumn(context, codePane, breaksPane);
            LinearLayout right = paneColumn(context, regsPane, memPane);
            LinearLayout.LayoutParams leftParams = new LinearLayout.LayoutParams(0,
                    ViewGroup.LayoutParams.MATCH_PARENT, 1.2f);
            leftParams.setMarginEnd(dp(6));
            columns.addView(left, leftParams);
            columns.addView(right, new LinearLayout.LayoutParams(0,
                    ViewGroup.LayoutParams.MATCH_PARENT, 1f));
            contentHost.addView(columns, new FrameLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
        } else {
            LinearLayout phone = new LinearLayout(context);
            phone.setOrientation(LinearLayout.VERTICAL);

            tabs = new TabLayout(context);
            tabs.setId(id("dbg_tabs"));
            tabs.setBackgroundColor(colCard);
            tabs.setSelectedTabIndicatorColor(colAccent);
            // MODE_AUTO fills the width when all tabs fit on one line (320-411 dp)
            // and falls back to scrolling at large accessibility font scales.
            tabs.setTabMode(TabLayout.MODE_AUTO);
            tabs.setTabGravity(TabLayout.GRAVITY_FILL);
            ColorStateList tabColors = new ColorStateList(
                    new int[][]{new int[]{android.R.attr.state_selected}, new int[]{}},
                    new int[]{colAccent, colMuted});
            String[] tabLabels = {"Code", "Regs", "Breaks", "Memory"};
            String[] tabDescriptions = {"Code", "Registers", "Breakpoints", "Memory"};
            for (int i = 0; i < tabLabels.length; i++) {
                TextView label = textView(context, tabLabels[i], 13, colMuted, false);
                label.setTextColor(tabColors);
                label.setTypeface(Typeface.DEFAULT_BOLD);
                label.setAllCaps(false);
                label.setSingleLine(true);
                label.setMaxLines(1);
                label.setGravity(Gravity.CENTER);
                label.setEllipsize(null);
                label.setPadding(dp(4), 0, dp(4), 0);
                TabLayout.Tab tab = tabs.newTab().setCustomView(label).setContentDescription(tabDescriptions[i]);
                tabs.addTab(tab);
            }
            final LinearLayout body = new LinearLayout(context);
            body.setPadding(dp(6), dp(6), dp(6), dp(6));
            final Runnable attachSelected = () -> {
                body.removeAllViews();
                detach(currentPane());
                body.addView(currentPane(), new LinearLayout.LayoutParams(
                        ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            };
            tabs.addOnTabSelectedListener(new TabLayout.OnTabSelectedListener() {
                @Override
                public void onTabSelected(TabLayout.Tab tab) {
                    tabIndex = tab.getPosition();
                    attachSelected.run();
                }

                @Override
                public void onTabUnselected(TabLayout.Tab tab) {
                }

                @Override
                public void onTabReselected(TabLayout.Tab tab) {
                }
            });
            phone.addView(tabs, new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
            phone.addView(body, new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));
            contentHost.addView(phone, new FrameLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));
            tabIndex = Math.max(0, Math.min(tabIndex, 3));
            TabLayout.Tab selected = tabs.getTabAt(tabIndex);
            if (selected != null) selected.select();
            attachSelected.run();
        }
    }

    private LinearLayout paneColumn(Context context, LinearLayout top, LinearLayout bottom) {
        LinearLayout column = new LinearLayout(context);
        column.setOrientation(LinearLayout.VERTICAL);
        LinearLayout.LayoutParams topParams = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1.25f);
        topParams.bottomMargin = dp(6);
        column.addView(top, topParams);
        column.addView(bottom, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));
        return column;
    }

    private LinearLayout currentPane() {
        switch (tabIndex) {
            case 1: return regsPane;
            case 2: return breaksPane;
            case 3: return memPane;
            default: return codePane;
        }
    }

    private void showTab(int index) {
        if (tabs != null) {
            TabLayout.Tab tab = tabs.getTabAt(index);
            if (tab != null) tab.select();
        }
    }

    private static void detach(View view) {
        if (view.getParent() instanceof ViewGroup) {
            ((ViewGroup) view.getParent()).removeView(view);
        }
    }


    // ---- chrome ------------------------------------------------------------------

    private TextView textView(Context context, String text, float sp, int color, boolean mono) {
        TextView view = new TextView(context);
        view.setText(text);
        view.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        view.setTextColor(color);
        if (mono) view.setTypeface(Typeface.MONOSPACE);
        return view;
    }

    private Button button(Context context, String text, String idName, View.OnClickListener listener) {
        Button button = new Button(context);
        if (idName != null) button.setId(id(idName));
        button.setText(text);
        button.setAllCaps(false);
        button.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        button.setTextColor(colText);
        button.setMinWidth(0);
        button.setMinimumWidth(0);
        button.setMinHeight(0);
        button.setMinimumHeight(0);
        button.setPadding(dp(10), 0, dp(10), 0);
        button.setBackground(box(colCard, colBorder, 6));
        button.setOnClickListener(listener);
        return button;
    }

    private EditText hexInput(Context context, String hint, int maxLength, String idName) {
        EditText edit = new EditText(context);
        if (idName != null) edit.setId(id(idName));
        edit.setHint(hint);
        edit.setHintTextColor(colMuted);
        edit.setTextColor(colText);
        edit.setTypeface(Typeface.MONOSPACE);
        edit.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        edit.setSingleLine(true);
        edit.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS
                | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        edit.setFilters(new InputFilter[]{new InputFilter.LengthFilter(maxLength)});
        edit.setPadding(dp(6), 0, dp(6), 0);
        edit.setBackground(box(colInset, colBorder, 4));
        return edit;
    }

    private LinearLayout row(Context context) {
        LinearLayout row = new LinearLayout(context);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_VERTICAL);
        return row;
    }

    private LinearLayout.LayoutParams weighted() {
        return new LinearLayout.LayoutParams(0, dp(36), 1f);
    }

    private LinearLayout.LayoutParams wrap() {
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, dp(36));
        params.setMarginEnd(dp(4));
        return params;
    }

    /** A titled card; its scrollable body gets the remaining height. */
    private LinearLayout pane(Context context, String title, List<View> toolRows, View body) {
        LinearLayout card = new LinearLayout(context);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setPadding(dp(8), dp(6), dp(8), dp(8));
        card.setBackground(box(colCard, colBorder, 8));

        card.addView(textView(context, title, 11, colMuted, false),
                new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                        ViewGroup.LayoutParams.WRAP_CONTENT));
        for (View toolRow : toolRows) {
            LinearLayout.LayoutParams rowParams = new LinearLayout.LayoutParams(
                    ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
            rowParams.topMargin = dp(4);
            card.addView(toolRow, rowParams);
        }

        ScrollView scroller = new ScrollView(context);
        scroller.setBackground(box(colInset, colBorder, 4));
        HorizontalScrollView sideways = new HorizontalScrollView(context);
        sideways.addView(body, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
        scroller.addView(sideways, new FrameLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
        card.addView(scroller, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));
        return card;
    }

    private View buildHeader(Context context) {
        LinearLayout header = row(context);
        header.setPadding(dp(12), dp(6), dp(8), dp(6));
        header.setBackgroundColor(colCard);

        header.addView(textView(context, "Debugger", 18, colText, false),
                new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                        ViewGroup.LayoutParams.WRAP_CONTENT));
        statusView = textView(context, "", 12, colMuted, true);
        statusView.setId(id("dbg_status"));
        statusView.setPadding(dp(8), 0, dp(8), 0);
        header.addView(statusView, new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        header.addView(button(context, "Close", "dbg_close", v -> closeAndDismiss()), wrap());
        return header;
    }

    private View buildControls(Context context) {
        LinearLayout strip = row(context);
        strip.setPadding(dp(6), dp(6), dp(6), dp(6));
        strip.setBackgroundColor(colBackground);

        runStopButton = button(context, "Run", "dbg_run_stop", v -> {
            if (DebuggerNative.dbgIsStopped()) {
                if (DebuggerNative.dbgRun()) afterCommand();
            } else if (DebuggerNative.dbgBreak()) {
                afterCommand();
            }
        });
        stepIntoButton = button(context, "Step", "dbg_step_into", v -> run(DebuggerNative.dbgStepInto()));
        stepOverButton = button(context, "Over", "dbg_step_over", v -> run(DebuggerNative.dbgStepOver()));
        stepOutButton = button(context, "Out", "dbg_step_out", v -> run(DebuggerNative.dbgStepOut()));

        runStopButton.setContentDescription("Run, or stop before the next instruction");
        stepIntoButton.setContentDescription("Step into the next instruction");
        stepOverButton.setContentDescription("Step over the subroutine call at PC");
        stepOutButton.setContentDescription("Run until the current subroutine returns");

        for (Button control : new Button[]{runStopButton, stepIntoButton, stepOverButton, stepOutButton}) {
            LinearLayout.LayoutParams params = weighted();
            params.setMargins(dp(3), 0, dp(3), 0);
            strip.addView(control, params);
        }
        return strip;
    }

    /** Releases a stopped CPU, then waits briefly so a single step paints at once. */
    private void run(boolean accepted) {
        if (accepted) afterCommand();
    }

    private void afterCommand() {
        if (DebuggerNative.dbgWaitForStop(STOP_WAIT_MS)) {
            refreshStopped();
        } else {
            showRunning();
            schedulePoll();
        }
    }

    private void schedulePoll() {
        if (sessionClosed || pollPending) return;
        pollPending = true;
        handler.postDelayed(poll, POLL_MS);
    }

    /** Mirrors the run state in the controls; everything else keeps the last stopped values. */
    private void showRunning() {
        if (!Boolean.FALSE.equals(uiStopped)) {
            uiStopped = Boolean.FALSE;
            runStopButton.setText("Stop");
            runStopButton.setBackground(box(colStop, 0, 6));
            runStopButton.setTextColor(0xFFFFFFFF);
            for (Button control : new Button[]{stepIntoButton, stepOverButton, stepOutButton, regsApplyButton, memWriteButton}) {
                control.setEnabled(false);
                control.setAlpha(0.45f);
            }
            regsView.setAlpha(0.55f);
            summaryView.setAlpha(0.55f);
            codeList.setAlpha(0.7f);
        }
        statusView.setText("Running. Stop breaks before the next instruction.");
        statusView.setTextColor(colAccent);
    }

    private void showStopped(int reason, int pc) {
        if (!Boolean.TRUE.equals(uiStopped)) {
            uiStopped = Boolean.TRUE;
            runStopButton.setText("Run");
            runStopButton.setBackground(box(colRun, 0, 6));
            runStopButton.setTextColor(0xFFFFFFFF);
            for (Button control : new Button[]{stepIntoButton, stepOverButton, stepOutButton, regsApplyButton}) {
                control.setEnabled(true);
                control.setAlpha(1f);
            }
            regsView.setAlpha(1f);
            summaryView.setAlpha(1f);
            codeList.setAlpha(1f);
        }
        String state;
        switch (reason) {
            case DebuggerNative.STOP_REASON_CODE: state = "Code breakpoint"; break;
            case DebuggerNative.STOP_REASON_RPL: state = "RPL breakpoint"; break;
            case DebuggerNative.STOP_REASON_CODE | DebuggerNative.STOP_REASON_RPL:
                state = "Code and RPL breakpoint"; break;
            default: state = "Stopped"; break;
        }
        statusView.setText(String.format(Locale.US, "%s at %05X", state, pc));
        statusView.setTextColor(colText);
    }

    // ---- panes --------------------------------------------------------------------

    private LinearLayout buildCodePane(Context context) {
        codeAddressInput = hexInput(context, "Address", 5, "dbg_code_address");
        codeAddressInput.setOnEditorActionListener((v, actionId, event) -> {
            goToCode(codeAddressInput.getText().toString());
            return true;
        });
        Button go = button(context, "Go", "dbg_code_go", v -> goToCode(codeAddressInput.getText().toString()));
        Button atPc = button(context, "At PC", "dbg_code_at_pc", v -> {
            followPc = true;
            codeTop = lastPc;
            renderCode();
        });
        syntaxButton = button(context, classSyntax ? "Class" : "HP", "dbg_code_syntax", v -> {
            classSyntax = !classSyntax;
            syntaxButton.setText(classSyntax ? "Class" : "HP");
            renderCode();
        });
        syntaxButton.setContentDescription("Mnemonic syntax: HP or class");
        Button next = button(context, "Next", "dbg_code_next", v -> {
            if (codeAddrs.length == 0) return;
            followPc = false;
            codeTop = codeAddrs[codeAddrs.length - 1];
            renderCode();
        });

        LinearLayout tools = row(context);
        tools.addView(codeAddressInput, new LinearLayout.LayoutParams(dp(72), dp(36)));
        tools.addView(go, wrap());
        tools.addView(atPc, wrap());
        tools.addView(syntaxButton, wrap());
        tools.addView(next, wrap());

        summaryView = textView(context, "", 12, colText, true);
        summaryView.setId(id("dbg_summary"));
        summaryView.setPadding(dp(8), dp(4), dp(8), dp(4));
        codeList = new LinearLayout(context);
        codeList.setId(id("dbg_code_list"));
        codeList.setOrientation(LinearLayout.VERTICAL);

        LinearLayout body = new LinearLayout(context);
        body.setOrientation(LinearLayout.VERTICAL);
        body.addView(summaryView);
        body.addView(codeList);
        return pane(context, "Disassembly", Collections.singletonList(tools), body);
    }

    private LinearLayout buildRegsPane(Context context) {
        pcInput = hexInput(context, "PC", 5, "dbg_reg_pc");
        d0Input = hexInput(context, "D0", 5, "dbg_reg_d0");
        d1Input = hexInput(context, "D1", 5, "dbg_reg_d1");
        pInput = hexInput(context, "P", 1, "dbg_reg_p");
        regsApplyButton = button(context, "Apply", "dbg_reg_apply", v -> applyRegisters());
        Button copy = button(context, "Copy", "dbg_reg_copy", v -> copyRegisters());

        LinearLayout fields = row(context);
        for (EditText field : new EditText[]{pcInput, d0Input, d1Input, pInput}) {
            fields.addView(field, new LinearLayout.LayoutParams(field == pInput ? dp(44) : dp(64), dp(36)));
        }
        LinearLayout.LayoutParams applyParams = wrap();
        applyParams.leftMargin = dp(8);
        fields.addView(regsApplyButton, applyParams);
        fields.addView(copy, wrap());

        HorizontalScrollView scrollable = new HorizontalScrollView(context);
        scrollable.addView(fields);
        scrollable.setHorizontalScrollBarEnabled(false);

        regsView = textView(context, "", 12, colText, true);
        regsView.setId(id("dbg_registers"));
        regsView.setTextIsSelectable(true);
        regsView.setPadding(dp(8), dp(6), dp(8), dp(6));
        return pane(context, "Registers", Collections.singletonList(scrollable), regsView);
    }

    private LinearLayout buildBreaksPane(Context context) {
        bpAddressInput = hexInput(context, "Address", 5, "dbg_bp_address");
        bpTypeSpinner = new Spinner(context);
        bpTypeSpinner.setId(id("dbg_bp_type"));
        bpTypeSpinner.setBackground(box(colInset, colBorder, 4));
        final boolean rpl = DebuggerNative.dbgSupportsRpl();
        bpTypes = rpl
                ? new int[]{DebuggerNative.BP_EXEC, DebuggerNative.BP_READ, DebuggerNative.BP_WRITE,
                    DebuggerNative.BP_ACCESS, DebuggerNative.BP_RPL}
                : new int[]{DebuggerNative.BP_EXEC, DebuggerNative.BP_READ, DebuggerNative.BP_WRITE,
                    DebuggerNative.BP_ACCESS};
        String[] labels = new String[bpTypes.length];
        for (int i = 0; i < bpTypes.length; i++) labels[i] = DebuggerModel.typeName(bpTypes[i]);
        ArrayAdapter<String> types = new ArrayAdapter<>(context, android.R.layout.simple_spinner_item, labels);
        types.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        bpTypeSpinner.setAdapter(types);

        LinearLayout add = row(context);
        add.addView(bpAddressInput, new LinearLayout.LayoutParams(dp(72), dp(36)));
        LinearLayout.LayoutParams spinnerParams = weighted();
        spinnerParams.setMarginEnd(dp(4));
        add.addView(bpTypeSpinner, spinnerParams);
        add.addView(button(context, "Set", "dbg_bp_set", v -> addBreakpoint()), wrap());

        List<View> toolRows = new ArrayList<>();
        toolRows.add(add);
        if (rpl) {
            CheckBox rplBox = new CheckBox(context);
            rplBox.setId(id("dbg_bp_rpl"));
            rplBox.setText("Stop when the calculator enters an RPL object");
            rplBox.setTextColor(colText);
            rplBox.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
            rplBox.setChecked(DebuggerNative.dbgGetRplBreak());
            rplBox.setOnCheckedChangeListener((buttonView, checked) -> DebuggerNative.dbgSetRplBreak(checked));

            LinearLayout options = row(context);
            LinearLayout.LayoutParams boxParams = new LinearLayout.LayoutParams(0,
                    ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
            options.addView(rplBox, boxParams);
            options.addView(button(context, "Clear all", "dbg_bp_clear", v -> {
                DebuggerNative.dbgClearBreakpoints();
                renderCodeAndBreakpoints();
            }), wrap());
            toolRows.add(options);
        } else {
            LinearLayout options = row(context);
            options.addView(new View(context), new LinearLayout.LayoutParams(0, 1, 1f));
            options.addView(button(context, "Clear all", "dbg_bp_clear", v -> {
                DebuggerNative.dbgClearBreakpoints();
                renderCodeAndBreakpoints();
            }), wrap());
            toolRows.add(options);
        }

        bpList = new LinearLayout(context);
        bpList.setId(id("dbg_bp_list"));
        bpList.setOrientation(LinearLayout.VERTICAL);
        bpList.setPadding(dp(6), dp(4), dp(6), dp(4));
        return pane(context, "Breakpoints", toolRows, bpList);
    }

    private LinearLayout buildMemPane(Context context) {
        mapSpinner = new Spinner(context);
        mapSpinner.setId(id("dbg_mem_map"));
        mapSpinner.setBackground(box(colInset, colBorder, 4));
        mapSpinner.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override
            public void onItemSelected(AdapterView<?> parent, View view, int position, long id) {
                if (settingMapSpinner || position >= memMaps.size()) return;
                selectMap(memMaps.get(position));
            }

            @Override
            public void onNothingSelected(AdapterView<?> parent) {
            }
        });
        mapSizeView = textView(context, "", 11, colMuted, true);
        mapSizeView.setId(id("dbg_mem_size"));

        LinearLayout maps = row(context);
        maps.addView(mapSpinner, new LinearLayout.LayoutParams(0, dp(36), 1f));
        maps.addView(mapSizeView, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));

        memAddressInput = hexInput(context, "Address", 7, "dbg_mem_address");
        Button go = button(context, "Go", "dbg_mem_go", v -> goToMemory(memAddressInput.getText().toString()));
        LinearLayout navigation = row(context);
        navigation.addView(memAddressInput, new LinearLayout.LayoutParams(dp(80), dp(36)));
        navigation.addView(go, wrap());
        navigation.addView(button(context, "PC", "dbg_mem_at_pc", v -> showMemoryAt(lastPc)), wrap());
        navigation.addView(button(context, "D0", "dbg_mem_at_d0", v -> showMemoryAt(lastD0)), wrap());
        navigation.addView(button(context, "D1", "dbg_mem_at_d1", v -> showMemoryAt(lastD1)), wrap());
        navigation.addView(button(context, "Prev", "dbg_mem_prev", v -> showMemoryAt(memAddr - memNibbles())), wrap());
        navigation.addView(button(context, "Next", "dbg_mem_next", v -> showMemoryAt(memAddr + memNibbles())), wrap());
        HorizontalScrollView navigationScroll = new HorizontalScrollView(context);
        navigationScroll.addView(navigation);
        navigationScroll.setHorizontalScrollBarEnabled(false);

        memWriteInput = hexInput(context, "Hex nibbles to write", 128, "dbg_mem_write_input");
        memWriteButton = button(context, "Write", "dbg_mem_write", v -> writeMemory());
        LinearLayout write = row(context);
        LinearLayout.LayoutParams writeParams = weighted();
        writeParams.setMarginEnd(dp(4));
        write.addView(memWriteInput, writeParams);
        write.addView(memWriteButton, wrap());

        List<View> toolRows = new ArrayList<>();
        toolRows.add(maps);
        toolRows.add(navigationScroll);
        toolRows.add(write);

        memView = textView(context, "", 12, colText, true);
        memView.setId(id("dbg_mem_dump"));
        memView.setTextIsSelectable(true);
        memView.setPadding(dp(8), dp(6), dp(8), dp(6));
        return pane(context, "Memory", toolRows, memView);
    }

    private int memNibbles() {
        return wideLayout ? WIDE_MEM_NIBBLES : PHONE_MEM_NIBBLES;
    }

    // ---- commands -----------------------------------------------------------------

    /** Reads the hexadecimal address of an input field into addressValue. */
    private boolean addressOf(EditText input, int maxValue) {
        int value = DebuggerModel.parseHex(input.getText().toString().trim(),
                maxValue == DebuggerModel.SATURN_ADDR_MASK ? 5 : 7, maxValue);
        if (value < 0) {
            input.setError("Enter a hexadecimal address up to " + DebuggerModel.hex(maxValue, 5));
            return false;
        }
        input.setError(null);
        addressValue = value;
        return true;
    }

    private void goToCode(String text) {
        codeAddressInput.setText(text.trim());
        if (!addressOf(codeAddressInput, DebuggerModel.SATURN_ADDR_MASK)) return;
        followPc = false;
        codeTop = addressValue;
        renderCode();
    }

    private void addBreakpoint() {
        if (!addressOf(bpAddressInput, DebuggerModel.SATURN_ADDR_MASK)) return;
        int type = bpTypes[Math.max(0, bpTypeSpinner.getSelectedItemPosition())];
        if (DebuggerNative.dbgAddBreakpoint(type, addressValue) < 0) {
            toast("The breakpoint table is full.");
            return;
        }
        renderCodeAndBreakpoints();
    }

    private void applyRegisters() {
        if (!DebuggerNative.dbgIsStopped()) return;
        int pc = DebuggerModel.parseAddress(pcInput.getText().toString().trim());
        int d0 = DebuggerModel.parseAddress(d0Input.getText().toString().trim());
        int d1 = DebuggerModel.parseAddress(d1Input.getText().toString().trim());
        int p = DebuggerModel.parseHex(pInput.getText().toString().trim(), 1, 0xF);
        if (pc < 0 || d0 < 0 || d1 < 0 || p < 0) {
            toast("PC, D0 and D1 take up to 5 hex digits; P takes one.");
            return;
        }
        DebuggerNative.dbgSetReg(DebuggerNative.SET_PC, pc);
        DebuggerNative.dbgSetReg(DebuggerNative.SET_D0, d0);
        DebuggerNative.dbgSetReg(DebuggerNative.SET_D1, d1);
        DebuggerNative.dbgSetReg(DebuggerNative.SET_P, p);
        followPc = true;
        refreshStopped();
    }

    private void copyRegisters() {
        ClipboardManager clipboard = (ClipboardManager) requireContext().getSystemService(Context.CLIPBOARD_SERVICE);
        if (clipboard != null) {
            clipboard.setPrimaryClip(ClipData.newPlainText("Saturn registers", regsView.getText()));
        }
    }

    private void goToMemory(String text) {
        memAddressInput.setText(text.trim());
        if (addressOf(memAddressInput, memMapMask)) showMemoryAt(addressValue);
    }

    private void showMemoryAt(int address) {
        memAddr = address & memMapMask;
        memAddressInput.setText(DebuggerModel.hex(memAddr, 5));
        memAddressInput.setError(null);
        renderMemory();
    }

    private void selectMap(DebuggerModel.MemoryMap map) {
        if (!DebuggerNative.dbgSetMemMap(map.id)) {
            toast("This model has no such memory module.");
            return;
        }
        memMapId = map.id;
        memMapMask = map.mask();
        mapSizeView.setText(map.sizeLabel());
        showMemoryAt(memAddr);
        updateWriteControl();
    }

    private void writeMemory() {
        String hex = memWriteInput.getText().toString().trim();
        if (!DebuggerModel.isHexNibbles(hex)) {
            memWriteInput.setError("Enter hexadecimal nibbles");
            return;
        }
        memWriteInput.setError(null);
        int written = DebuggerNative.dbgWriteMem(memAddr, hex);
        if (written < 0) {
            toast("Memory can only be written through the MMU view.");
            return;
        }
        memWriteInput.setText("");
        toast("Wrote " + written + " nibbles at " + DebuggerModel.hex(memAddr, 5) + ".");
        renderMemory();
        renderCode();
    }

    private void toast(String message) {
        Context context = getContext();
        if (context != null) android.widget.Toast.makeText(context, message, android.widget.Toast.LENGTH_SHORT).show();
    }

    private void updateWriteControl() {
        boolean writable = memMapId == 0;
        memWriteInput.setVisibility(writable ? View.VISIBLE : View.GONE);
        memWriteButton.setVisibility(writable ? View.VISIBLE : View.GONE);
        boolean enabled = writable && Boolean.TRUE.equals(uiStopped);
        memWriteButton.setEnabled(enabled);
        memWriteButton.setAlpha(enabled ? 1f : 0.45f);
    }

    // ---- rendering ----------------------------------------------------------------

    /** Reads everything the panel shows from a stopped CPU. */
    private void refreshStopped() {
        int[] regs = DebuggerNative.dbgGetRegs();
        if (regs == null || regs.length < DebuggerNative.REGS_COUNT) {
            showRunning();
            schedulePoll();
            return;
        }
        lastPc = regs[DebuggerNative.REG_PC] & DebuggerModel.SATURN_ADDR_MASK;
        lastD0 = regs[DebuggerNative.REG_D0] & DebuggerModel.SATURN_ADDR_MASK;
        lastD1 = regs[DebuggerNative.REG_D1] & DebuggerModel.SATURN_ADDR_MASK;
        showStopped(regs[DebuggerNative.REG_STOP_REASON], lastPc);

        if (regs[DebuggerNative.REG_STOP_SEQ] != lastStopSeq) {
            lastStopSeq = regs[DebuggerNative.REG_STOP_SEQ];
            if (followPc) codeTop = lastPc;
        }

        DebuggerModel.RegisterText text = DebuggerModel.registers(regs);
        SpannableStringBuilder shown = new SpannableStringBuilder(text.text);
        for (DebuggerModel.Span span : text.changed) {
            shown.setSpan(new ForegroundColorSpan(colChanged), span.start, span.end, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
            shown.setSpan(new StyleSpan(Typeface.BOLD), span.start, span.end, Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
        }
        regsView.setText(shown);
        summaryView.setText(DebuggerModel.summary(regs));

        pcInput.setText(DebuggerModel.hex(lastPc, 5));
        d0Input.setText(DebuggerModel.hex(lastD0, 5));
        d1Input.setText(DebuggerModel.hex(lastD1, 5));
        pInput.setText(DebuggerModel.hex(regs[DebuggerNative.REG_P] & 0xF, 1));

        if (memMaps.isEmpty()) loadMaps();
        renderCodeAndBreakpoints();
        renderMemory();
        updateWriteControl();
    }

    private void renderCodeAndBreakpoints() {
        renderCode();
        renderBreakpoints();
    }

    private void renderCode() {
        Context context = getContext();
        if (codeList == null || context == null) return;
        String[] lines = DebuggerNative.dbgDisassemble(codeTop, wideLayout ? WIDE_CODE_LINES : PHONE_CODE_LINES,
                classSyntax);
        if (lines == null) return;

        Map<Integer, Boolean> codeBreakpoints = new HashMap<>();
        for (DebuggerModel.Breakpoint bp : DebuggerModel.breakpoints(DebuggerNative.dbgGetBreakpoints())) {
            if ((bp.type & DebuggerNative.BP_EXEC) != 0) codeBreakpoints.put(bp.addr, bp.enabled);
        }

        codeList.removeAllViews();
        codeAddrs = new int[lines.length];
        for (int i = 0; i < lines.length; i++) {
            final DebuggerModel.CodeLine line = DebuggerModel.codeLine(lines[i]);
            if (line == null) continue;
            codeAddrs[i] = line.addr;
            Boolean breakpoint = codeBreakpoints.get(line.addr);
            boolean atPc = line.addr == lastPc;

            SpannableStringBuilder styled = new SpannableStringBuilder(
                    (breakpoint == null ? " " : breakpoint ? "\u25CF" : "\u25CB")
                            + " " + DebuggerModel.hex(line.addr, 5) + (atPc ? " > " : "   ") + line.mnemonic);
            if (breakpoint != null) {
                styled.setSpan(new ForegroundColorSpan(breakpoint ? colBreakpoint : colMuted), 0, 1,
                        Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
            }
            if (atPc) {
                styled.setSpan(new StyleSpan(Typeface.BOLD), 0, styled.length(), Spanned.SPAN_EXCLUSIVE_EXCLUSIVE);
            }

            TextView rowView = textView(context, styled.toString(), 12, colText, true);
            rowView.setText(styled);
            rowView.setPadding(dp(6), dp(3), dp(8), dp(3));
            rowView.setBackgroundColor(atPc ? colPcRow : Color.TRANSPARENT);
            rowView.setOnClickListener(v -> {
                DebuggerNative.dbgToggleCodeBreakpoint(line.addr);
                renderCodeAndBreakpoints();
            });
            rowView.setOnLongClickListener(v -> {
                showLineActions(rowView, line.addr);
                return true;
            });
            rowView.setContentDescription("Address " + DebuggerModel.hex(line.addr, 5) + ", " + line.mnemonic);
            codeList.addView(rowView, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT));
        }
        if (followPc) codeAddressInput.setText(DebuggerModel.hex(codeTop, 5));
    }

    /** The Windows code window's commands for one address. */
    private void showLineActions(View anchor, final int address) {
        Context context = getContext();
        if (context == null) return;
        android.widget.PopupMenu menu = new android.widget.PopupMenu(context, anchor);
        menu.getMenu().add("Run to " + DebuggerModel.hex(address, 5));
        menu.getMenu().add("Set PC to " + DebuggerModel.hex(address, 5));
        menu.getMenu().add("Show in memory");
        menu.setOnMenuItemClickListener(item -> {
            String title = item.getTitle().toString();
            if (title.startsWith("Run to")) {
                if (DebuggerNative.dbgRunTo(address)) afterCommand();
            } else if (title.startsWith("Set PC")) {
                if (DebuggerNative.dbgSetReg(DebuggerNative.SET_PC, address)) {
                    followPc = true;
                    refreshStopped();
                }
            } else {
                showMemoryAt(address);
                showTab(3);
            }
            return true;
        });
        menu.show();
    }

    private void renderBreakpoints() {
        Context context = getContext();
        if (bpList == null || context == null) return;
        bpList.removeAllViews();
        List<DebuggerModel.Breakpoint> breakpoints = DebuggerModel.breakpoints(DebuggerNative.dbgGetBreakpoints());
        if (breakpoints.isEmpty()) {
            bpList.addView(textView(context, "No breakpoints.", 12, colMuted, false));
            return;
        }
        for (final DebuggerModel.Breakpoint bp : breakpoints) {
            LinearLayout rowView = row(context);

            CheckBox enabled = new CheckBox(context);
            enabled.setChecked(bp.enabled);
            enabled.setContentDescription("Enable breakpoint at " + DebuggerModel.hex(bp.addr, 5));
            enabled.setOnCheckedChangeListener((buttonView, checked) -> {
                DebuggerNative.dbgSetBreakpointEnabled(bp.index, checked);
                renderCodeAndBreakpoints();
            });
            rowView.addView(enabled);

            TextView label = textView(context, bp.label(), 12, bp.enabled ? colText : colMuted, true);
            label.setPadding(dp(4), dp(8), dp(4), dp(8));
            label.setOnClickListener(v -> {
                if ((bp.type & (DebuggerNative.BP_READ | DebuggerNative.BP_WRITE)) != 0) {
                    showMemoryAt(bp.addr);
                    showTab(3);
                } else {
                    goToCode(DebuggerModel.hex(bp.addr, 5));
                    showTab(0);
                }
            });
            rowView.addView(label, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

            Button remove = button(context, "Remove", null, v -> {
                DebuggerNative.dbgRemoveBreakpoint(bp.index);
                renderCodeAndBreakpoints();
            });
            rowView.addView(remove, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.WRAP_CONTENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT));
            bpList.addView(rowView, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                    ViewGroup.LayoutParams.WRAP_CONTENT));
        }
    }

    private void loadMaps() {
        Context context = getContext();
        if (mapSpinner == null || context == null) return;
        memMaps = DebuggerModel.memoryMaps(DebuggerNative.dbgGetMemMaps());
        if (memMaps.isEmpty()) return;
        DebuggerModel.MemoryMap selected = memMaps.get(0);
        for (DebuggerModel.MemoryMap map : memMaps) {
            if (map.id == memMapId) selected = map;
        }

        ArrayAdapter<DebuggerModel.MemoryMap> adapter = new ArrayAdapter<>(context,
                android.R.layout.simple_spinner_item, memMaps);
        adapter.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        settingMapSpinner = true;
        mapSpinner.setAdapter(adapter);
        mapSpinner.setSelection(memMaps.indexOf(selected));
        settingMapSpinner = false;
        selectMap(selected);
    }

    private void renderMemory() {
        if (memView == null) return;
        String hex = DebuggerNative.dbgReadMem(memAddr, memNibbles());
        if (hex == null) return;
        memView.setText(DebuggerModel.memory(memAddr, memMapMask, hex));
    }

    // ---- cleanup ------------------------------------------------------------------

    /** Ends the session, so the calculator runs on without checking breakpoints, and closes the panel. */
    public void closeAndDismiss() {
        releaseSession();
        if (isAdded()) dismissAllowingStateLoss();
    }

    private void releaseSession() {
        if (sessionClosed) return;
        sessionClosed = true;
        handler.removeCallbacks(poll);
        if (DebuggerNative.dbgIsActive()) DebuggerNative.dbgClose();
    }

    @Override
    public void onDismiss(@NonNull DialogInterface dialog) {
        releaseSession();
        super.onDismiss(dialog);
    }

    @Override
    public void onDestroyView() {
        // A rotation recreates the view of an open session; only a removed panel ends it.
        if (isRemoving()) releaseSession();
        super.onDestroyView();
    }
}
