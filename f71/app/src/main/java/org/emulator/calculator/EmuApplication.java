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
import android.content.Context;
import androidx.preference.PreferenceManager;

public class EmuApplication extends Application {

	private static Settings customPreferenceDataStore;
	private static Context context;

	static Context getContext() {
		return context;
	}

	public static Settings getSettings() {
		return customPreferenceDataStore;
	}

	@Override
	public void onCreate() {
		context = this;
		customPreferenceDataStore = new Settings(PreferenceManager.getDefaultSharedPreferences(this));
		// Read embedded settings through the recovery copy of an interrupted save.
		Settings.setStateFileOpener(StateFile::openRead);
		super.onCreate();
	}
}
