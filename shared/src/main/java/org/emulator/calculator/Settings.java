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
import android.content.Context;
import android.content.SharedPreferences;
import android.net.Uri;
import android.os.ParcelFileDescriptor;
import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;
import android.util.Log;

import androidx.annotation.NonNull;
import androidx.annotation.Nullable;
import androidx.preference.PreferenceDataStore;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;
import org.json.JSONTokener;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStreamReader;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.Collection;
import java.util.Collections;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Iterator;
import java.util.List;
import java.util.Map;
import java.util.Set;

public class Settings extends PreferenceDataStore {

	private static final String TAG = "Settings";
	protected final boolean debug = false;

	private final SharedPreferences androidSettings;

	// Defined the setting keys which are only defined at the application level.
	private static final List<String> APPLICATION_KEYS = Arrays.asList("settings_kml_default", "settings_kml_folder", "lastDocument", "MRU",
			"settings_side_panel", "settings_side_panel_left", // a layout of the window, not of one calculator
			"settings_hide_bar_status", "settings_hide_bar_nav", "settings_hide_button_menu");

	/**
	 * Application keys with one value for every calculator of the app. Each calculator runs in its own process
	 * with its own settings file, so these live in one small file of their own, read when they are asked for.
	 * Without that file (a host that gives none) they are plain application keys.
	 */
	public static final List<String> SHARED_KEYS = Arrays.asList("settings_side_panel", "settings_side_panel_left",
			"settings_hide_bar_status", "settings_hide_bar_nav", "settings_hide_button_menu");

	private final File sharedFile;

	// The settings only defined at the application level.
	private final HashMap<String, Object> applicationSettings = new HashMap<>();

	// The commonSettings are used when no calculator is loaded, and are the default settings of the embeddedStateSettings.
	private final HashMap<String, Object> commonSettings = new HashMap<>();

	// The embeddedStateSettings are saved in the calculator state file.
	private final HashMap<String, Object> embeddedStateSettings = new HashMap<>();

	private boolean isCommonSettings = true;

	public interface OnOneKeyChangedListener {
		void onOneKeyChanged(String keyChanged);
	}
	private OnOneKeyChangedListener oneKeyChangedListener;
	private static final String magic = "MYHP";

	/** Opens a state file for reading its embedded settings. */
	public interface StateFileOpener {
		ParcelFileDescriptor openRead(Context context, String url) throws IOException;
	}

	/** By default, any URL the content resolver accepts (content: and file:). */
	private static final StateFileOpener resolverOpener = (context, url) -> {
		ParcelFileDescriptor pfd = context.getContentResolver().openFileDescriptor(Uri.parse(url), "r");
		if (pfd == null) throw new IOException("No descriptor for the state file");
		return pfd;
	};
	private static volatile StateFileOpener stateFileOpener = resolverOpener;

	/**
	 * Lets an app read state files its own way, for example from a recovery copy
	 * (Emu71+). Pass null to restore the content resolver.
	 */
	public static void setStateFileOpener(@Nullable StateFileOpener opener) {
		stateFileOpener = opener != null ? opener : resolverOpener;
	}



	public Settings(@NonNull SharedPreferences sharedPreferences) {
		this(sharedPreferences, null, Collections.emptyList());
	}

	/**
	 * @param sharedFile where the SHARED_KEYS are kept for all calculators; null keeps them with the other settings
	 * @param older      the settings files of the calculators, as they were before: when sharedFile does not
	 *                   exist yet, a shared key is on if it was on in any of them (and in sharedPreferences)
	 */
	public Settings(@NonNull SharedPreferences sharedPreferences, @Nullable File sharedFile,
	                @NonNull List<SharedPreferences> older) {
		if(debug) Log.d(TAG, "Settings()");
		androidSettings = sharedPreferences;
		this.sharedFile = sharedFile;
		if (sharedFile != null && !sharedFile.exists()) {
			Map<String, String> first = new HashMap<>();
			for (String key : SHARED_KEYS) {
				boolean on = sharedPreferences.getBoolean(key, false);
				for (SharedPreferences other : older) on |= other.getBoolean(key, false);
				if (on) first.put(key, "true");
			}
			writeShared(first);
		}

		loadApplicationSettings();
	}

	private boolean isShared(String key) {
		return sharedFile != null && SHARED_KEYS.contains(key);
	}

	private Map<String, String> readShared() {
		Map<String, String> values = new HashMap<>();
		try (BufferedReader in = new BufferedReader(new InputStreamReader(new FileInputStream(sharedFile), StandardCharsets.UTF_8))) {
			for (String line; (line = in.readLine()) != null; ) {
				int equals = line.indexOf('=');
				if (equals > 0) values.put(line.substring(0, equals), line.substring(equals + 1));
			}
		} catch (IOException ignored) {
			// no file yet: nothing is set
		}
		return values;
	}

	/** Writes the whole file under another name and renames it, so that a reader never sees half of it. */
	private void writeShared(Map<String, String> values) {
		File parent = sharedFile.getAbsoluteFile().getParentFile();
		if (parent != null) parent.mkdirs();
		File temporary = new File(parent, sharedFile.getName() + ".new");
		try (FileOutputStream out = new FileOutputStream(temporary)) {
			StringBuilder text = new StringBuilder();
			for (String key : SHARED_KEYS)
				if (values.containsKey(key)) text.append(key).append('=').append(values.get(key)).append('\n');
			out.write(text.toString().getBytes(StandardCharsets.UTF_8));
			out.getFD().sync();
		} catch (IOException e) {
			if (debug) Log.d(TAG, "Could not write the shared settings", e);
			return;
		}
		if (!temporary.renameTo(sharedFile)) temporary.delete();
	}

	public void registerOnOneKeyChangeListener(OnOneKeyChangedListener listener) {
		if(debug) Log.d(TAG, "registerOnOneKeyChangeListener()");
		oneKeyChangedListener = listener;
	}

	public void unregisterOnOneKeyChangeListener() {
		if(debug) Log.d(TAG, "unregisterOnOneKeyChangeListener()");
		oneKeyChangedListener = null;
	}

	private Map<String, Object> settingsForKey(String key) {
		if (APPLICATION_KEYS.contains(key)) return applicationSettings;
		return isCommonSettings ? commonSettings : embeddedStateSettings;
	}

	private void putValue(String key, @Nullable Object value) {
		if (isShared(key)) {
			Map<String, String> values = readShared();
			if (value == null) values.remove(key); else values.put(key, String.valueOf(value));
			writeShared(values);
		} else
			settingsForKey(key).put(key, value);
		if (oneKeyChangedListener != null)
			oneKeyChangedListener.onOneKeyChanged(key);
	}

	private Object getValue(String key) {
		if (isShared(key)) {
			String text = readShared().get(key);
			return text == null ? null : Boolean.valueOf(text);
		}
		Map<String, Object> settings = settingsForKey(key);
		Object value = settings.get(key);
		return value == null && settings == embeddedStateSettings ? commonSettings.get(key) : value;
	}

	public void removeValue(String key) {
		if (isShared(key)) {
			putValue(key, null);
			return;
		}
		settingsForKey(key).remove(key);
		if (oneKeyChangedListener != null)
			oneKeyChangedListener.onOneKeyChanged(key);
	}

	public boolean hasValue(String key) {
		if (isShared(key)) return readShared().containsKey(key);
		return settingsForKey(key).containsKey(key);
	}

	public boolean getIsDefaultSettings() {
		return isCommonSettings;
	}

	public void setIsDefaultSettings(boolean isDefaultSettings) {
		this.isCommonSettings = isDefaultSettings;
	}

	private static String toJSON(Collection<String> array) {
		StringBuilder json = new StringBuilder();
		json.append("[");
		boolean first = true;
		for (String string : array) {
			if (first)
				first = false;
			else
				json.append(",");
			json.append("\"").append(escapeJsonString(string)).append("\"");
		}
		json.append("]");
		return json.toString();
	}

	static String toJSON(Map<String, Object> map) { // package-private for unit tests
		StringBuilder json = new StringBuilder();
		json.append("{");
		boolean first = true;
		for (String key : map.keySet()) {
			if (first)
				first = false;
			else
				json.append(",");
			json.append("\"").append(escapeJsonString(key)).append("\":");
			Object value = map.get(key);
			if (value instanceof Collection<?>)
				json.append(toJSON((Collection<String>) value));
			else if (value instanceof String)
				json.append("\"").append(escapeJsonString((String) value)).append("\"");
			else
				json.append(value);
		}
		json.append("}");
		return json.toString();
	}

	/** Escape a string for embedding inside a JSON string literal. */
	static String escapeJsonString(String string) {
		StringBuilder sb = new StringBuilder(string.length() + 8);
		for (int i = 0; i < string.length(); i++) {
			char c = string.charAt(i);
			switch (c) {
				case '"': sb.append("\\\""); break;
				case '\\': sb.append("\\\\"); break;
				case '\n': sb.append("\\n"); break;
				case '\r': sb.append("\\r"); break;
				case '\t': sb.append("\\t"); break;
				default:
					if (c < 0x20)
						sb.append(String.format("\\u%04x", (int) c));
					else
						sb.append(c);
			}
		}
		return sb.toString();
	}

	static HashMap<String, Object> fromJSON(String json) { // package-private for unit tests
		try {
			HashMap<String, Object> embedded = fromJSON((JSONObject)new JSONTokener(json).nextValue());
			// A document cannot supply the app's recent files or default KML folder.
			embedded.keySet().removeAll(APPLICATION_KEYS);
			return embedded;
		} catch (JSONException e) {
			e.printStackTrace();
		}
		return new HashMap<>();
	}

	private static HashMap<String, Object> fromJSON(JSONObject jsonObject) {
		HashMap<String, Object> result = new HashMap<>();
		Iterator<String> keys = jsonObject.keys();
		while(keys.hasNext()) {
			String key = keys.next();
			try {
				Object value = jsonObject.get(key);
				if (value instanceof Integer || value instanceof Long)
					result.put(key, ((Number)value).longValue());
				else if (value instanceof Boolean)
					result.put(key, (Boolean) value);
				else if (value instanceof Float || value instanceof Double || value instanceof java.math.BigDecimal)
					// BigDecimal: the desktop org.json parses decimals as
					// BigDecimal (Android as Double); normalise to double,
					// or to long when the value is integral.
					result.put(key, (((Number)value).doubleValue() == Math.rint(((Number)value).doubleValue()))
							? (Object) Long.valueOf(((Number)value).longValue())
							: (Object) Double.valueOf(((Number)value).doubleValue()));
				else if (value instanceof JSONObject)
					result.put(key, fromJSON((JSONObject)value));
				else if (value instanceof JSONArray) {
					JSONArray jsonArray = (JSONArray) value;
					int length = jsonArray.length();
					Set<String> valueArray = new HashSet<>();
					for(int i = 0; i < length; i++) {
						try {
							valueArray.add(jsonArray.get(i).toString());
						} catch (JSONException e1) { /* No need */ }
					}
					result.put(key, valueArray);
				} else if (JSONObject.NULL.equals(value))
					result.put(key, null);
				else
					result.put(key, jsonObject.getString(key));
			} catch (JSONException e) {
				e.printStackTrace();
			}
		}
		return result;
	}

	byte[] stateFileTail() {
		Map<String, Object> stateSettings = new HashMap<>();
		stateSettings.putAll(commonSettings);
		stateSettings.putAll(embeddedStateSettings);

		byte[] tail = buildStateFileTail(toJSON(stateSettings), magic);
		if (tail == null) Log.e(TAG, "Embedded settings exceed the 64KB frame");
		return tail;
	}

	/**
	 * Appends the settings tail to a state file the core has just written
	 * (the save path of Emu28+, Emu42+ and Emu48+). Emu71+ writes the native
	 * state and {@link #stateFileTail()} together instead.
	 */
	public void saveInStateFile(Context context, String url) {
		if (debug) Log.d(TAG, "saveInStateFile(url: '" + url + "')");
		byte[] tail = stateFileTail();
		if (tail == null)
			return;
		try {
			ParcelFileDescriptor pfd = context.getContentResolver().openFileDescriptor(Uri.parse(url), "wa");
			if (pfd == null)
				return;
			// One write of the whole tail; FileOutputStream retries short writes.
			try (FileOutputStream out = new ParcelFileDescriptor.AutoCloseOutputStream(pfd)) {
				out.write(tail);
				out.flush();
				try {
					out.getFD().sync();     // the whole file: an older copy may be removed after this
				} catch (IOException notPossibleHere) {
					Log.w(TAG, "The state file was written but not flushed", notPossibleHere);
				}
			}
		} catch (IOException | SecurityException | IllegalArgumentException | IllegalStateException e) {
			Log.e(TAG, "Could not save the embedded settings", e);
		}
	}

	public void clearEmbeddedStateSettings() {
		embeddedStateSettings.clear();
	}

	/**
	 * Build the tail appended to a state file: JSON text, 2-byte big-endian
	 * length, magic. Returns null when JSON plus length and magic exceed the 64 KB read window.
	 */
	static byte[] buildStateFileTail(String json, String magic) {
		byte[] jsonBytes = json.getBytes(StandardCharsets.UTF_8);
		int jsonLength = jsonBytes.length;
		if (jsonLength > 65536 - 2 - magic.length())
			return null;
		byte[] tail = new byte[jsonLength + 2 + magic.length()];
		System.arraycopy(jsonBytes, 0, tail, 0, jsonLength);
		tail[jsonLength] = (byte) ((jsonLength >> 8) & 0xFF);
		tail[jsonLength + 1] = (byte) (jsonLength & 0xFF);
		for (int i = 0; i < magic.length(); i++)
			tail[jsonLength + 2 + i] = (byte) magic.charAt(i);
		return tail;
	}

	/**
	 * Extract the JSON text from the last chunk of a state file (the chunk is
	 * right-aligned in the buffer, with validLength bytes of real data).
	 * Returns null when the magic is absent or the framing is inconsistent
	 * (truncated or damaged file) - never throws, never reads out of bounds.
	 */
	static String extractStateFileJson(byte[] lastChunk, int validLength, String magic) {
		int magicLength = magic.length();
		if (lastChunk == null || validLength < magicLength + 2 || validLength > lastChunk.length)
			return null;
		int chunkEnd = lastChunk.length;
		for (int i = 0; i < magicLength; i++) {
			if (lastChunk[chunkEnd - magicLength + i] != (byte) magic.charAt(i))
				return null;
		}
		int jsonLength = ((lastChunk[chunkEnd - magicLength - 2] << 8) & 0xFF00)
				| (lastChunk[chunkEnd - magicLength - 1] & 0xFF);
		if (jsonLength <= 0 || jsonLength > validLength - magicLength - 2)
			return null;							// length inconsistent with the file size
		int jsonStart = chunkEnd - jsonLength - magicLength - 2;
		if (jsonStart < lastChunk.length - validLength)
			return null;							// would read before the file start
		return new String(lastChunk, jsonStart, jsonLength, StandardCharsets.UTF_8);
	}

	/**
	 * The JSON text at the end of a state file read into the end of {@code tail}
	 * ({@code valid} bytes of it came from the file), or null.
	 */
	static String embeddedJson(byte[] tail, int valid) {
		return extractStateFileJson(tail, valid, magic);
	}

	@SuppressLint("ApplySharedPref")
	public void clearCommonDefaultSettings() {
		embeddedStateSettings.clear();
		commonSettings.clear();
	}

	public void loadFromStateFile(Context context, String url) {
		if (debug) Log.d(TAG, "loadFromStateFile(url: '" + url + "')");
		try (ParcelFileDescriptor pfd = stateFileOpener.openRead(context, url)) {
			long fileSize = pfd.getStatSize();
			if (fileSize <= 0) return;

			byte[] lastChunk = new byte[64 * 1024];
			int length = (int) Math.min(fileSize, lastChunk.length);
			Os.lseek(pfd.getFileDescriptor(), fileSize - length, OsConstants.SEEK_SET);
			int offset = lastChunk.length - length;
			while (offset < lastChunk.length) {
				int count = Os.read(pfd.getFileDescriptor(), lastChunk, offset, lastChunk.length - offset);
				if (count <= 0) return;
				offset += count;
			}

			String json = extractStateFileJson(lastChunk, length, magic);
			if (json != null) embeddedStateSettings.putAll(fromJSON(json));
		} catch (IOException | ErrnoException | RuntimeException e) {
			if (debug) Log.d(TAG, "Could not read embedded settings", e);
		}
	}

	private void loadApplicationSettings() {
		commonSettings.clear();
		Map<String, ?> keyValuePairs = androidSettings.getAll();
		for (String key : keyValuePairs.keySet()) {
			if (isShared(key))
				continue;   // kept in the shared file; the old value is dropped when the settings are saved
			if (APPLICATION_KEYS.contains(key))
				applicationSettings.put(key, keyValuePairs.get(key));
			else
				commonSettings.put(key, keyValuePairs.get(key));
		}
	}

	public void saveApplicationSettings() {
		if(debug) Log.d(TAG, "saveApplicationSettings()");
		applicationSettingsEditor().apply();
	}

	/** Returns when the settings are on the disk; false if they could not be written. */
	public boolean saveApplicationSettingsNow() {
		return applicationSettingsEditor().commit();
	}

	private SharedPreferences.Editor applicationSettingsEditor() {
		SharedPreferences.Editor settingsEditor = androidSettings.edit();
		// What is no longer set goes from the file too: a value that Reset to default or a "none" choice
		// took away was only gone in memory, and was back with the next start of the app.
		for (String key : androidSettings.getAll().keySet()) {
			if (!commonSettings.containsKey(key) && !APPLICATION_KEYS.contains(key))
				settingsEditor.remove(key);
		}
		for (String key : commonSettings.keySet()) {
			Object value = commonSettings.get(key);
			putKeyValueInEditor(settingsEditor, key, value);
		}
		for (String key : APPLICATION_KEYS) {
			Object value = applicationSettings.get(key);
			putKeyValueInEditor(settingsEditor, key, value);
		}

		return settingsEditor;
	}

	private void putKeyValueInEditor(SharedPreferences.Editor settingsEditor, String key, Object value) {
		if (value instanceof Integer)
			settingsEditor.putInt(key, ((Number)value).intValue());
		else if (value instanceof Long)
			settingsEditor.putLong(key, ((Number)value).longValue());
		else if (value instanceof Boolean)
			settingsEditor.putBoolean(key, (Boolean) value);
		else if (value instanceof Float || value instanceof Double)
			settingsEditor.putFloat(key, ((Number)value).floatValue());
		else if (value instanceof String)
			settingsEditor.putString(key, (String) value);
		else if (value instanceof Set<?>)
			settingsEditor.putStringSet(key, (Set<String>) value);
		else
			settingsEditor.putString(key, null);
	}


	// PreferenceDataStore

	@Override
	public void putString(String key, @Nullable String value) {
		if(debug) Log.d(TAG, (isCommonSettings ? "DEFAULT" : "LOCAL") + " putString(key: '" + key + "' value: '" + value + "')");
		putValue(key, value);
	}

	@Override
	public void putStringSet(String key, @Nullable Set<String> value) {
		if(debug) Log.d(TAG, (isCommonSettings ? "DEFAULT" : "LOCAL") + " putStringSet(key: '" + key + "' value: '" + "" + "')");
		putValue(key, value);
	}

	@Override
	public void putInt(String key, int value) {
		if(debug) Log.d(TAG, (isCommonSettings ? "DEFAULT" : "LOCAL") + " putInt(key: '" + key + "' value: '" + value + "')");
		putValue(key, value);
	}

	@Override
	public void putLong(String key, long value){
		if(debug) Log.d(TAG, (isCommonSettings ? "DEFAULT" : "LOCAL") + " putLong(key: '" + key + "' value: '" + value + "')");
		putValue(key, value);
	}

	@Override
	public void putFloat(String key, float value){
		if(debug) Log.d(TAG, (isCommonSettings ? "DEFAULT" : "LOCAL") + " putFloat(key: '" + key + "' value: '" + value + "')");
		putValue(key, value);
	}

	@Override
	public void putBoolean(String key, boolean value){
		if(debug) Log.d(TAG, (isCommonSettings ? "DEFAULT" : "LOCAL") + " putBoolean(key: '" + key + "' value: '" + value + "')");
		putValue(key, value);
	}

	@Nullable
	@Override
	public String getString(String key, @Nullable String defValue) {
		Object result = getValue(key);
		if(debug) Log.d(TAG, "getString(key: '" + key + "') -> " + result);
		if(result instanceof String)
			return (String) result;
		return defValue;
	}

	@SuppressWarnings("unchecked")
	@Nullable
	@Override
	public Set<String> getStringSet(String key, @Nullable Set<String> defValues) {
		if(debug) Log.d(TAG, "getStringSet(key: '" + key + "')");
		Object result = getValue(key);
		if(result instanceof Set<?>)
			try {
				return (Set<String>) result;
			} catch (Exception ignored) {}
		return defValues;
	}

	@Override
	public int getInt(String key, int defValue) {
		Object result = getValue(key);
		if(debug) Log.d(TAG, "getInt(key: '" + key + "') -> " + result);
		if(result != null)
			try {
				return ((Number) result).intValue();
			} catch (Exception ignored) {}
		return defValue;
	}

	@Override
	public long getLong(String key, long defValue) {
		Object result = getValue(key);
		if(debug) Log.d(TAG, "getLong(key: '" + key + "') -> " + result);
		if(result != null)
			try {
				return ((Number) result).longValue();
			} catch (Exception ignored) {}
		return defValue;
	}

	@Override
	public float getFloat(String key, float defValue) {
		Object result = getValue(key);
		if(debug) Log.d(TAG, "getFloat(key: '" + key + "') -> " + result);
		if(result != null)
			try {
				return ((Number) result).floatValue();
			} catch (Exception ignored) {}
		return defValue;
	}

	@Override
	public boolean getBoolean(String key, boolean defValue) {
		Object result = getValue(key);
		if(debug) Log.d(TAG, "getBoolean(key: '" + key + "') -> " + result);
		if(result != null)
			try {
				return (Boolean) result;
			} catch (Exception ignored) {}
		return defValue;
	}
}
