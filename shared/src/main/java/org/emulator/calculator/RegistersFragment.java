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
import android.graphics.Typeface;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.util.TypedValue;
import android.view.ViewGroup;
import android.widget.ScrollView;
import android.widget.TextView;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.appcompat.app.AlertDialog;
import androidx.appcompat.app.AppCompatDialogFragment;
import androidx.fragment.app.FragmentManager;

/**
 * Stack and Registers of the open calculator, refreshed four times a second while it runs, as the
 * Windows window of the same name. The text comes from the core (registers.c), so every model it knows
 * shows what Windows shows.
 */
public class RegistersFragment extends AppCompatDialogFragment {

    private static final String TAG = "registers";
    private static final long REFRESH_MS = 250;

    private final Handler handler = new Handler(Looper.getMainLooper());
    private TextView view;
    private String last = "";

    private final Runnable refresh = new Runnable() {
        @Override
        public void run() {
            if (view == null) return;
            update();
            handler.postDelayed(this, REFRESH_MS);
        }
    };

    public static void show(@NonNull FragmentManager manager) {
        if (manager.findFragmentByTag(TAG) != null) return;
        new RegistersFragment().show(manager, TAG);
    }

    private void update() {
        String text = RegistersText.lines(RegistersNative.text());
        if (view == null || text == null || text.equals(last)) return;
        last = text;
        view.setText(text);
    }

    @NonNull
    @Override
    public Dialog onCreateDialog(@Nullable Bundle savedInstanceState) {
        int pad = Math.round(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, 16,
                getResources().getDisplayMetrics()));
        view = new TextView(requireContext());
        view.setContentDescription("Stack and Registers");
        view.setTypeface(Typeface.MONOSPACE);
        view.setTextSize(TypedValue.COMPLEX_UNIT_SP, 14);
        view.setTextIsSelectable(true);
        view.setPadding(pad, pad, pad, pad);
        ScrollView scroll = new ScrollView(requireContext());
        scroll.addView(view, new ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.WRAP_CONTENT));
        update();
        return new AlertDialog.Builder(requireContext())
                .setTitle(Utils.resId(this, "string", "nav_registers"))
                .setView(scroll)
                .setPositiveButton(android.R.string.ok, null)
                .create();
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
        view = null;
        super.onDestroyView();
    }
}
