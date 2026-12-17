package org.emulator.calculator;

import org.junit.Test;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNull;
import static org.junit.Assert.assertTrue;

/** View > Rotate Calculator and the layout a faceplate with both orientations starts in. */
public class CalculatorOrientationTest {

	/** A faceplate with two layouts (or one), and a document that keeps a choice. */
	private static final class Fake implements CalculatorOrientation.Face, CalculatorOrientation.Store {
		boolean twoLayouts = true;
		boolean landscape;
		String choice;
		int orients;

		@Override public int shown() {
			if (!twoLayouts) return CalculatorOrientation.ONE_LAYOUT;
			return landscape ? CalculatorOrientation.SHOWS_LANDSCAPE : CalculatorOrientation.SHOWS_PORTRAIT;
		}
		@Override public void orient(boolean landscape) { this.landscape = landscape; orients++; }
		@Override public String get() { return choice; }
		@Override public void set(String choice) { this.choice = choice; }
	}

	private static final boolean PHONE_PORTRAIT = false, PHONE_LANDSCAPE = true;
	private static final boolean PHONE = false, TABLET = true;

	@Test
	public void aPhoneFollowsItsOrientationAndATabletShowsTheStandardView() {
		for (boolean standard : new boolean[] {false, true}) {
			Fake f = new Fake();
			CalculatorOrientation o = new CalculatorOrientation(f, f, standard);
			o.apply(PHONE_LANDSCAPE, PHONE);
			assertTrue(f.landscape);
			o.apply(PHONE_PORTRAIT, PHONE);
			assertFalse(f.landscape);
			// A tablet uses the standard view even when the device faces the other way.
			f.landscape = !standard;
			o.apply(!standard, TABLET);
			assertEquals(standard, f.landscape);
		}
		assertTrue(CalculatorOrientation.wantLandscape("sideways", PHONE_LANDSCAPE, PHONE, false));
	}

	@Test
	public void rotateIsKeptUntilRotatedBack() {
		Fake f = new Fake();
		CalculatorOrientation o = new CalculatorOrientation(f, f, true);
		o.apply(PHONE_PORTRAIT, PHONE);
		o.rotate(PHONE_PORTRAIT, PHONE);
		assertTrue(f.landscape);
		assertEquals(CalculatorOrientation.LANDSCAPE, f.choice);
		o.apply(PHONE_PORTRAIT, PHONE);			// the document opens again, or the phone turns back
		assertTrue(f.landscape);
		o.rotate(PHONE_PORTRAIT, PHONE);		// rotating back follows the phone again
		assertFalse(f.landscape);
		assertNull(f.choice);
		o.apply(PHONE_LANDSCAPE, PHONE);
		assertTrue(f.landscape);

		for (boolean standard : new boolean[] {false, true}) {
			Fake tablet = new Fake();
			CalculatorOrientation view = new CalculatorOrientation(tablet, tablet, standard);
			view.apply(PHONE_LANDSCAPE, TABLET);
			view.rotate(PHONE_LANDSCAPE, TABLET);
			assertEquals(standard ? CalculatorOrientation.PORTRAIT : CalculatorOrientation.LANDSCAPE, tablet.choice);
			view.apply(PHONE_PORTRAIT, TABLET);
			assertEquals(!standard, tablet.landscape);
		}
	}

	@Test
	public void oneLayoutIsLeftAlone() {
		Fake f = new Fake();
		f.twoLayouts = false;
		CalculatorOrientation o = new CalculatorOrientation(f, f, true);
		assertFalse(o.canRotate());
		o.apply(PHONE_PORTRAIT, PHONE);
		o.rotate(PHONE_PORTRAIT, PHONE);
		assertEquals(0, f.orients);
		assertNull(f.choice);
	}
}
