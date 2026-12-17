package org.emulator.calculator;

import android.content.res.Configuration;

import androidx.annotation.Nullable;

/**
 * Which layout a faceplate with both a portrait and a landscape layout shows (View &gt; Rotate
 * Calculator). Only the calculator turns: the phone keeps its orientation, and the status bar,
 * the navigation bar and the drawer stay where they are.
 *
 * <p>The layout comes from, in order:
 * <ol>
 * <li>the document's own choice, made with Rotate Calculator and kept in its state file;</li>
 * <li>on a large screen (a tablet), the calculator's standard view: landscape for the HP-71B,
 * portrait for every other calculator;</li>
 * <li>otherwise, the orientation of the phone.</li>
 * </ol>
 * A rotation that comes back to what the rules would show forgets the document's choice, so
 * the calculator follows the phone again.
 */
public final class CalculatorOrientation {

	/** The document setting: {@link #PORTRAIT}, {@link #LANDSCAPE}, or none (follow the rules). */
	public static final String KEY = "settings_calculator_orientation";
	static final String PORTRAIT = "portrait";
	static final String LANDSCAPE = "landscape";

	/** {@link Face#shown()}: the faceplate has one layout only, or no calculator is loaded. */
	public static final int ONE_LAYOUT = 0;
	/** {@link Face#shown()}: the portrait layout is shown, a landscape one is there too. */
	public static final int SHOWS_PORTRAIT = 1;
	/** {@link Face#shown()}: the landscape layout is shown, a portrait one is there too. */
	public static final int SHOWS_LANDSCAPE = 2;

	/** The smallest width, in dp, of a large screen (Android's sw600dp tablet class). */
	public static final int LARGE_SCREEN_DP = 600;

	/** The native side of the app: NativeLib.getFaceOrientation and NativeLib.orientFace. */
	public interface Face {
		int shown();
		void orient(boolean landscape);
	}

	/** Where the document's choice is kept. */
	interface Store {
		@Nullable String get();
		void set(@Nullable String choice);
	}

	private final Store store;
	private final Face face;
	private final boolean standardLandscape;

	/**
	 * @param settings the app's settings; with a document open they are the document's own
	 * @param face the app's native calls
	 * @param standardLandscape the standard view of the app's calculators is landscape (Emu71+)
	 */
	public CalculatorOrientation(Settings settings, Face face, boolean standardLandscape) {
		this(new Store() {
			@Nullable @Override public String get() { return settings.getString(KEY, null); }
			@Override public void set(@Nullable String choice) {
				if (choice == null) settings.removeValue(KEY);
				else settings.putString(KEY, choice);
			}
		}, face, standardLandscape);
	}

	CalculatorOrientation(Store store, Face face, boolean standardLandscape) {
		this.store = store;
		this.face = face;
		this.standardLandscape = standardLandscape;
	}

	public static boolean isLargeScreen(Configuration configuration) {
		return configuration.smallestScreenWidthDp >= LARGE_SCREEN_DP;
	}

	static boolean phoneLandscape(Configuration configuration) {
		return configuration.orientation == Configuration.ORIENTATION_LANDSCAPE;
	}

	/** What the calculator shows without a choice of the document. */
	static boolean automaticLandscape(boolean phoneLandscape, boolean largeScreen, boolean standardLandscape) {
		return largeScreen ? standardLandscape : phoneLandscape;
	}

	static boolean wantLandscape(@Nullable String choice, boolean phoneLandscape, boolean largeScreen, boolean standardLandscape) {
		if (LANDSCAPE.equals(choice)) return true;
		if (PORTRAIT.equals(choice)) return false;
		return automaticLandscape(phoneLandscape, largeScreen, standardLandscape);
	}

	/** The document's choice after the calculator turned to {@code landscape}; null: follow the rules. */
	@Nullable
	static String choiceAfterRotate(boolean landscape, boolean phoneLandscape, boolean largeScreen, boolean standardLandscape) {
		if (landscape == automaticLandscape(phoneLandscape, largeScreen, standardLandscape)) return null;
		return landscape ? LANDSCAPE : PORTRAIT;
	}

	/** The faceplate has both layouts: View &gt; Rotate Calculator is shown. */
	public boolean canRotate() {
		return face.shown() != ONE_LAYOUT;
	}

	/** After a document opened or the configuration changed: show the layout the rules give. */
	public void apply(Configuration configuration) {
		apply(phoneLandscape(configuration), isLargeScreen(configuration));
	}

	void apply(boolean phoneLandscape, boolean largeScreen) {
		if (face.shown() == ONE_LAYOUT) return;
		face.orient(wantLandscape(store.get(), phoneLandscape, largeScreen, standardLandscape));
	}

	/** View &gt; Rotate Calculator: show the other layout, and keep it with the document. */
	public void rotate(Configuration configuration) {
		rotate(phoneLandscape(configuration), isLargeScreen(configuration));
	}

	void rotate(boolean phoneLandscape, boolean largeScreen) {
		int shown = face.shown();
		if (shown == ONE_LAYOUT) return;
		boolean landscape = shown != SHOWS_LANDSCAPE;
		store.set(choiceAfterRotate(landscape, phoneLandscape, largeScreen, standardLandscape));
		face.orient(landscape);
	}
}
