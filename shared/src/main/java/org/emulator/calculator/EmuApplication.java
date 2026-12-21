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

import android.app.Application;
import android.app.Activity;
import android.content.Context;
import android.os.Bundle;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import androidx.preference.PreferenceManager;
import android.content.SharedPreferences;
import java.util.List;
import java.util.ArrayList;

public class EmuApplication extends Application {

	private static Settings customPreferenceDataStore;
	private static Context context;

	static Context getContext() {
		return context;
	}

	public static Settings getSettings() {
		return customPreferenceDataStore;
	}

	/** The settings files of the four calculators, from before some settings were shared. */
	private List<SharedPreferences> olderSettings() {
		List<SharedPreferences> older = new ArrayList<>();
		for (String family : new String[]{"f28", "f42", "f48", "f71"})
			older.add(getSharedPreferences("prefs-" + family, MODE_PRIVATE));
		older.add(PreferenceManager.getDefaultSharedPreferences(this));
		return older;
	}

	@Override
	public void onCreate() {
		context = this;
		Family.init(this);
		// Each family has its own settings file: the processes must not write one file together.
		customPreferenceDataStore = new Settings(Family.id().isEmpty()
				? PreferenceManager.getDefaultSharedPreferences(this)
				: getSharedPreferences("prefs-" + Family.id(), MODE_PRIVATE),
				// the side panel settings are one value for every calculator (see Settings.SHARED_KEYS); the first
				// time they are made from the settings files the calculators had of their own
				new File(getFilesDir(), "app-settings"), olderSettings());
		// Read embedded settings through the recovery copy of an interrupted save.
		Settings.setStateFileOpener(StateFile::openRead);
		if (!Family.id().isEmpty()) {
			// The launcher process opens the family that was in front last.
			registerActivityLifecycleCallbacks(new ActivityLifecycleCallbacks() {
				@Override public void onActivityResumed(Activity activity) {
					try (FileOutputStream out = new FileOutputStream(new File(getFilesDir(), "last-family"))) {
						out.write(Family.id().getBytes(StandardCharsets.UTF_8));
					} catch (IOException ignored) { }
				}
				@Override public void onActivityCreated(Activity a, Bundle b) { }
				@Override public void onActivityStarted(Activity a) { }
				@Override public void onActivityPaused(Activity a) { }
				@Override public void onActivityStopped(Activity a) { }
				@Override public void onActivitySaveInstanceState(Activity a, Bundle b) { }
				@Override public void onActivityDestroyed(Activity a) { }
			});
		}
		PrinterSimulatorFragment.extraPage = new PrinterPaperView.Page();
		super.onCreate();
	}
}
