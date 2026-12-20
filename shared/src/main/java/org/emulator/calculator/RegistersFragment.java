// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.


package org.emulator.calculator;

import android.app.Dialog;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.SharedPreferences;
import android.graphics.Typeface;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.text.InputType;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ArrayAdapter;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.TextView;
import android.widget.Toast;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.appcompat.app.AlertDialog;
import androidx.appcompat.app.AppCompatDialogFragment;
import androidx.fragment.app.FragmentManager;

import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * Stack and Registers of the open calculator, refreshed four times a second while it runs, as the
 * Windows window of the same name: the stack above, the registers in a list below it, Copy to Clipboard
 * and Edit Mode. The text comes from the core (registers.c), so every model it knows shows what Windows
 * shows. Edit Mode is off by default (kept between visits); a tap on a value then changes it, but only
 * when the calculator is idle, else it says that it is busy.
 */
public class RegistersFragment extends AppCompatDialogFragment {

    private static final String TAG = "registers";
    private static final String PREFS = "registers";
    private static final String EDIT_MODE = "editMode";
    private static final long REFRESH_MS = 250;

    private final Handler handler = new Handler(Looper.getMainLooper());
    private final ExecutorService writer = Executors.newSingleThreadExecutor();
    private LinearLayout stackView;
    private TextView noteView;
    private ListView listView;
    private ArrayAdapter<String> adapter;
    CheckBox editBox;                       // for the tests of this package
    android.widget.Button copyButton;
    AlertDialog editDialog;
    EditText editInput;
    private String last = "";
    private RegistersText.Parsed parsed = new RegistersText.Parsed();
    private boolean editMode;

    private final Runnable refresh = new Runnable() {
        @Override
        public void run() {
            if (stackView == null) return;
            update();
            handler.postDelayed(this, REFRESH_MS);
        }
    };

    public static void show(@NonNull FragmentManager manager) {
        if (manager.findFragmentByTag(TAG) != null) return;
        new RegistersFragment().show(manager, TAG);
    }

    private int dp(int n) {
        return Math.round(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, n, getResources().getDisplayMetrics()));
    }

    private void update() {
        String text = RegistersText.lines(RegistersNative.text());
        if (stackView == null || text == null || text.equals(last)) return;
        last = text;
        parsed = RegistersText.parse(text);
        showStack();
        noteView.setText(parsed.note);
        noteView.setVisibility(parsed.note.isEmpty() ? View.GONE : View.VISIBLE);
        adapter.clear();
        for (String[] r : parsed.registers) adapter.add(r[0] + ":  " + r[1]);
        listView.setVisibility(parsed.registers.isEmpty() ? View.GONE : View.VISIBLE);
    }

    private void showStack() {
        stackView.removeAllViews();
        for (String[] level : parsed.stack) {
            TextView row = new TextView(requireContext());
            row.setTypeface(Typeface.MONOSPACE);
            row.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
            row.setText(level[0] + ":  " + level[1]);
            row.setPadding(0, dp(4), 0, dp(4));
            if (editMode) row.setOnClickListener(v -> edit(true, level[0], level[1]));
            stackView.addView(row);
        }
    }

    /** Edit Mode: asks for a new value of a stack level or register, and writes it when the calculator is idle. */
    private void edit(boolean stack, String label, String value) {
        if (!editMode) return;
        writer.execute(() -> {
            boolean can = RegistersNative.canWrite(stack, label);
            handler.post(() -> {
                if (stackView == null) return;
                if (!can) {
                    Toast.makeText(requireContext(), getString(Utils.resId(this, "string", "registers_cannot_change")),
                            Toast.LENGTH_SHORT).show();
                    return;
                }
                EditText input = new EditText(requireContext());
                editInput = input;
                input.setTypeface(Typeface.MONOSPACE);
                input.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
                input.setSingleLine(true);
                input.setText(value);
                input.selectAll();
                editDialog = new AlertDialog.Builder(requireContext())
                        .setTitle(label)
                        .setView(input)
                        .setPositiveButton(Utils.resId(this, "string", "registers_set"),
                                (d, w) -> write(stack, label, input.getText().toString().trim()))
                        .setNegativeButton(android.R.string.cancel, null)
                        .show();
            });
        });
    }

    /** What the screen shows, the stack rows and then the register rows, one per line (for the tests). */
    String shownText() {
        StringBuilder out = new StringBuilder();
        for (int i = 0; i < stackView.getChildCount(); i++) out.append(((TextView) stackView.getChildAt(i)).getText()).append('\n');
        for (int i = 0; i < adapter.getCount(); i++) out.append(adapter.getItem(i)).append('\n');
        return out.toString();
    }

    LinearLayout stackViewForTest() {
        return stackView;
    }

    /** How many register rows the list holds, and whether it is longer than its window (for the tests). */
    int[] listSize() {
        return new int[]{adapter.getCount(), listView.getLastVisiblePosition() - listView.getFirstVisiblePosition() + 1};
    }

    private void write(boolean stack, String label, String value) {
        writer.execute(() -> {
            String error = RegistersNative.write(stack, label, value);
            handler.post(() -> {
                if (stackView == null) return;
                if (error != null) {
                    new AlertDialog.Builder(requireContext()).setMessage(error.replace("\r\n", "\n"))
                            .setPositiveButton(android.R.string.ok, null).show();
                }
                last = "";          // show the calculator's value again
                update();
            });
        });
    }

    private void copy() {
        ClipboardManager clipboard = (ClipboardManager) requireContext().getSystemService(Context.CLIPBOARD_SERVICE);
        if (clipboard == null) return;
        clipboard.setPrimaryClip(ClipData.newPlainText("Stack and Registers", RegistersText.copyText(last)));
    }

    @NonNull
    @Override
    public Dialog onCreateDialog(@Nullable Bundle savedInstanceState) {
        Context context = requireContext();
        LinearLayout column = content(context);
        // a tall dialog: the list takes what the stack leaves
        int height = Math.round(getResources().getDisplayMetrics().heightPixels * 0.7f);
        column.setLayoutParams(new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, height));
        update();
        return new AlertDialog.Builder(context)
                .setTitle(Utils.resId(this, "string", "nav_registers"))
                .setView(column)
                .setPositiveButton(android.R.string.ok, null)
                .create();
    }

    /** As a part of a screen (the side panel) instead of a dialog. */
    @Nullable
    @Override
    public View onCreateView(@NonNull LayoutInflater inflater, @Nullable ViewGroup container,
                             @Nullable Bundle savedInstanceState) {
        if (getShowsDialog()) return null;
        LinearLayout column = content(inflater.getContext());
        update();
        return column;
    }

    private LinearLayout content(Context context) {
        last = "";
        SharedPreferences prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE);
        editMode = prefs.getBoolean(EDIT_MODE, false);       // off by default

        LinearLayout column = new LinearLayout(context);
        column.setOrientation(LinearLayout.VERTICAL);
        column.setPadding(dp(16), dp(8), dp(16), 0);

        stackView = new LinearLayout(context);
        stackView.setOrientation(LinearLayout.VERTICAL);
        stackView.setContentDescription("Stack");
        column.addView(stackView, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));

        noteView = new TextView(context);
        noteView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        noteView.setPadding(0, dp(4), 0, dp(4));
        column.addView(noteView);

        adapter = new ArrayAdapter<String>(context, android.R.layout.simple_list_item_1, new ArrayList<>()) {
            @NonNull
            @Override
            public View getView(int position, @Nullable View convertView, @NonNull ViewGroup parent) {
                TextView row = (TextView) super.getView(position, convertView, parent);
                row.setTypeface(Typeface.MONOSPACE);
                row.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
                row.setMinHeight(0);
                row.setPadding(0, dp(4), 0, dp(4));
                return row;
            }
        };
        listView = new ListView(context);
        listView.setAdapter(adapter);
        listView.setContentDescription("Registers");
        listView.setOnItemClickListener((p, v, position, id) -> {
            if (position < parsed.registers.size()) {
                String[] r = parsed.registers.get(position);
                edit(false, r[0], r[1]);
            }
        });
        column.addView(listView, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        LinearLayout buttons = new LinearLayout(context);
        // one above the other in the narrow side panel
        buttons.setOrientation(getShowsDialog() ? LinearLayout.HORIZONTAL : LinearLayout.VERTICAL);
        buttons.setGravity(Gravity.CENTER_VERTICAL);
        android.widget.Button copy = new android.widget.Button(context);
        copy.setText(Utils.resId(this, "string", "registers_copy"));
        copy.setAllCaps(false);
        copy.setOnClickListener(v -> copy());
        copyButton = copy;
        buttons.addView(copy);
        editBox = new CheckBox(context);
        editBox.setText(Utils.resId(this, "string", "registers_edit_mode"));
        editBox.setChecked(editMode);
        editBox.setOnCheckedChangeListener((b, on) -> {
            editMode = on;
            prefs.edit().putBoolean(EDIT_MODE, on).apply();
            showStack();
        });
        buttons.addView(editBox);
        column.addView(buttons);

        return column;
    }

    @Override
    public void onResume() {
        super.onResume();
        handler.post(refresh);
    }

    @Override
    public void onPause() {
        handler.removeCallbacks(refresh);
        super.onPause();
    }

    @Override
    public void onDestroyView() {
        handler.removeCallbacks(refresh);
        stackView = null;
        super.onDestroyView();
    }

    @Override
    public void onDestroy() {
        writer.shutdown();
        super.onDestroy();
    }
}
