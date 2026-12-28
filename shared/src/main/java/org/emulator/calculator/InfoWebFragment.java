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

import android.annotation.SuppressLint;
import android.annotation.TargetApi;
import android.app.Dialog;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.view.Window;
import android.webkit.RenderProcessGoneDetail;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.TextView;

import androidx.annotation.NonNull;
import androidx.appcompat.app.AppCompatDialogFragment;
import androidx.appcompat.widget.Toolbar;
import androidx.core.text.HtmlCompat;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.Locale;

public class InfoWebFragment extends AppCompatDialogFragment {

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

	@SuppressLint("SetJavaScriptEnabled")
	@Override
	public View onCreateView(@NonNull LayoutInflater inflater, ViewGroup container, Bundle savedInstanceState) {

		String title = getString(Utils.resId(this, "string", "title_web_fragment_info"));
		Dialog dialog = getDialog();
		if(dialog != null)
			dialog.setTitle(title);

		View view;
		try {
			view = inflater.inflate(Utils.resId(this, "layout", "fragment_web_info"), container, false);
		} catch (RuntimeException e) {
			// Android System WebView is missing, switched off, being updated or broken.
			Log.w("InfoWebFragment", "No WebView, Help is shown as text", e);
			view = inflater.inflate(Utils.resId(this, "layout", "fragment_info"), container, false);
			TextView text = view.findViewById(Utils.resId(this, "id", "textViewInfo"));
			text.setText(HtmlCompat.fromHtml(androidHelp(), HtmlCompat.FROM_HTML_MODE_LEGACY));
		}

		// Toolbar

		Toolbar toolbar = view.findViewById(Utils.resId(this, "id", "my_toolbar"));
		toolbar.setTitle(title);
		Utils.colorizeDrawableWithColor(requireContext(), toolbar.getNavigationIcon(), android.R.attr.colorForeground);
		toolbar.setNavigationOnClickListener(v -> dismiss());

		WebView webView = view.findViewById(Utils.resId(this, "id", "webViewInfo"));
		if (webView == null) return view;
		webView.getSettings().setJavaScriptEnabled(true);
		webView.setWebViewClient(new WebViewClient() {
			@Override
			public void onPageFinished(WebView view, String url) {
				super.onPageFinished(view, url);

				if(url != null)
					// Inject a CSS style to wrap the table of content if needed
					view.evaluateJavascript("javascript:(function(){var css=document.createElement(\"style\");css.type=\"text/css\";css.innerHTML=\".nav1{overflow-wrap:break-word;}\";document.head.appendChild(css);})();", null);
			}

			// Android ended the process that draws the page, for example when memory is short: only Help goes, not the calculator.
			@TargetApi(Build.VERSION_CODES.O)
			@Override
			public boolean onRenderProcessGone(WebView view, RenderProcessGoneDetail detail) {
				if(isAdded())
					dismissAllowingStateLoss();
				if(view.getParent() != null)
					((ViewGroup)view.getParent()).removeView(view);
				view.destroy();
				return true;
			}

			@Override
			public boolean shouldOverrideUrlLoading(WebView view, String url) {
				if(url != null && url.toLowerCase(Locale.ENGLISH).matches("^https?://.*")) {
					// External pages should be loaded in external web browser.
					try {
						startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(url)));
					} catch (ActivityNotFoundException e) {
						Utils.showAlert(requireContext(), url);  // no web browser: the address, to type it elsewhere
					}
					return true;
				}
				return super.shouldOverrideUrlLoading(view, url);
			}
		});
		webView.loadUrl(getString(Utils.resId(this, "string", "help_url")));

		return view;
	}

	/** The part of the help page for Android. The manual of the Windows program after it needs a WebView. */
	private String androidHelp() {
		String url = getString(Utils.resId(this, "string", "help_url"));
		try (InputStream in = requireContext().getAssets().open(url.substring(url.lastIndexOf('/') + 1))) {
			ByteArrayOutputStream bytes = new ByteArrayOutputStream();
			byte[] buffer = new byte[8192];
			for (int n; (n = in.read(buffer)) > 0; ) bytes.write(buffer, 0, n);
			String page = new String(bytes.toByteArray(), StandardCharsets.ISO_8859_1);
			int begin = page.indexOf("<h1>"), end = page.indexOf("<hr>", begin);
			return begin < 0 || end < 0 ? "" : page.substring(begin, end);
		} catch (IOException e) {
			return "";
		}
	}
}
