// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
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
import android.os.Bundle;
import android.text.method.ScrollingMovementMethod;
import android.text.util.Linkify;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.widget.TextView;

import androidx.annotation.NonNull;
import androidx.appcompat.app.AppCompatDialogFragment;
import androidx.appcompat.widget.Toolbar;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;

public class InfoFragment extends AppCompatDialogFragment {

	@Override
	public void onCreate(Bundle savedInstanceState) {
		super.onCreate(savedInstanceState);
		setStyle(AppCompatDialogFragment.STYLE_NO_FRAME, Utils.resId(this, "style", "AppTheme"));
	}

	@NonNull
	@Override
	public Dialog onCreateDialog(Bundle savedInstanceState) {
		Dialog dialog = super.onCreateDialog(savedInstanceState);
		dialog.requestWindowFeature(Window.FEATURE_NO_TITLE);
		return dialog;
	}

	@Override
	public View onCreateView(@NonNull LayoutInflater inflater, ViewGroup container, Bundle savedInstanceState) {

		String title = getString(Utils.resId(this, "string", "title_fragment_info"));
		Dialog dialog = getDialog();
		if(dialog != null)
			dialog.setTitle(title);

		View view = inflater.inflate(Utils.resId(this, "layout", "fragment_info"), container, false);

		// Toolbar

		Toolbar toolbar = view.findViewById(Utils.resId(this, "id", "my_toolbar"));
		toolbar.setTitle(title);
		Utils.colorizeDrawableWithColor(requireContext(), toolbar.getNavigationIcon(), android.R.attr.colorForeground);
		toolbar.setNavigationOnClickListener(v -> dismiss());

		// The same screen in all four calculators: the app's version, the version of each component and the
		// credits of every calculator (the open one first).
		{
			android.content.Context context = requireContext();
			String appVersion = "?";
			try {
				appVersion = context.getPackageManager().getPackageInfo(context.getPackageName(), 0).versionName;
			} catch (android.content.pm.PackageManager.NameNotFoundException ignored) { }
			java.util.List<String> components = new java.util.ArrayList<>();
			try (BufferedReader in = new BufferedReader(new InputStreamReader(context.getAssets().open("components.tsv"), StandardCharsets.UTF_8))) {
				for (String line; (line = in.readLine()) != null; ) components.add(line);
			} catch (IOException ignored) { }
			String[] credits = new String[AboutText.CALCULATORS.length];
			for (int i = 0; i < credits.length; i++) {
				try (InputStream is = context.getAssets().open(AboutText.creditsAsset(AboutText.CALCULATORS[i][0]))) {
					java.io.ByteArrayOutputStream bytes = new java.io.ByteArrayOutputStream();
					byte[] buffer = new byte[8192];
					for (int n; (n = is.read(buffer)) > 0; ) bytes.write(buffer, 0, n);
					credits[i] = new String(bytes.toByteArray(), StandardCharsets.UTF_8);
				} catch (IOException ignored) { }
			}
			String text = AboutText.build(appVersion, components, credits, Family.id());
			TextView textViewInfo = view.findViewById(Utils.resId(this, "id", "textViewInfo"));
			textViewInfo.setMovementMethod(new ScrollingMovementMethod());
			textViewInfo.setText(text);
			Linkify.addLinks(textViewInfo, Linkify.WEB_URLS);
		}
        return view;
	}
}
