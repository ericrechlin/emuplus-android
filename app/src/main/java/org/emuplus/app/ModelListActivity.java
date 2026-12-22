package org.emuplus.app;

import android.app.Activity;
import android.text.SpannableString;
import android.text.style.ForegroundColorSpan;
import android.text.style.RelativeSizeSpan;
import android.os.Bundle;
import android.view.View;
import android.view.ViewGroup;
import android.widget.ArrayAdapter;
import android.widget.ListView;
import android.widget.TextView;
import android.widget.Toast;

import java.io.IOException;
import java.util.ArrayList;
import java.util.List;

/**
 * One list of the calculators, grouped by kind, one entry per calculator. Nobody needs to know which engine a
 * model uses. The first start and New in a calculator are this same screen. The other versions of a calculator
 * (New Style, 50th Anniversary, Recessed Bezel, International) are faceplates of it: View > Change KML Script.
 */
public class ModelListActivity extends Activity {
    private static final class Row {
        final String text;
        final Models.Model model;   // null for a group heading

        Row(String text, Models.Model model) {
            this.text = text;
            this.model = model;
        }

        /** The name, and under it the kind of calculator; a heading is its text. */
        CharSequence label() {
            if (model == null || model.description.isEmpty()) return text;
            SpannableString s = new SpannableString(text + "\n" + model.description);
            s.setSpan(new RelativeSizeSpan(0.75f), text.length() + 1, s.length(), 0);
            s.setSpan(new ForegroundColorSpan(0xFF757575), text.length() + 1, s.length(), 0);
            return s;
        }
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setTitle(R.string.choose_model);
        List<Row> rows = new ArrayList<>();
        try {
            String group = null;
            List<Models.Model> models = Models.load(this);
            for (Models.Model m : Models.mainVersions(models)) {
                if (!m.group.equals(group)) {
                    group = m.group;
                    rows.add(new Row(group, null));
                }
                rows.add(new Row(m.name, m));
            }
        } catch (IOException e) {
            Toast.makeText(this, e.toString(), Toast.LENGTH_LONG).show();
        }
        ListView list = new ListView(this);
        // The window draws under the status and navigation bars. The list begins below the clock, also when it is
        // scrolled; at the bottom it goes on under the navigation bar, and its last line can be moved out from there.
        android.widget.FrameLayout page = new android.widget.FrameLayout(this);
        page.addView(list);
        list.setClipToPadding(false);
        page.setOnApplyWindowInsetsListener((v, insets) -> {
            page.setPadding(0, insets.getSystemWindowInsetTop(), 0, 0);
            list.setPadding(0, 0, 0, insets.getSystemWindowInsetBottom());
            return insets;
        });
        list.setAdapter(new ArrayAdapter<Row>(this, android.R.layout.simple_list_item_1, rows) {
            @Override
            public View getView(int position, View convertView, ViewGroup parent) {
                TextView view = (TextView) super.getView(position, convertView, parent);
                Row row = getItem(position);
                boolean heading = row.model == null;
                view.setText(row.label());
                view.setTextSize(heading ? 14 : 18);
                view.setAllCaps(heading);
                view.setPadding(heading ? 48 : 96, heading ? 40 : 16, 48, heading ? 8 : 16);
                return view;
            }

            @Override
            public boolean isEnabled(int position) {
                return getItem(position).model != null;
            }
        });
        list.setOnItemClickListener((parent, view, position, id) -> {
            Row row = rows.get(position);
            if (row.model == null) return;
            startActivity(Models.openNew(this, row.model));
            finish();
        });
        setContentView(page);
    }
}
