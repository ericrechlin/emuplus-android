package org.emulator.calculator;

import org.junit.Test;

import static org.junit.Assert.assertArrayEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

/** The strips Fill Screen leaves beside an LCD get the LCD's own background. */
public class LcdLetterboxTest {

	private static final int DOT = 0xFF000000;

	@Test
	public void eachColumnGetsItsOwnOpaqueShadeNotADot() {
		// A lit row and a column with only one unlit pixel.
		int[] lcd = {
			DOT,        DOT,        DOT,        DOT,
			0x00646058, DOT,        0x10706C64, 0xFF747068,
			DOT,        0xFF68645C, 0xFF706C64, DOT
		};
		int[] out = new int[4];
		LcdLetterbox.columns(lcd, 4, 3, out);
		assertArrayEquals(new int[] {0xFF646058, 0xFF68645C, 0xFF706C64, 0xFF747068}, out);
	}

	@Test
	public void stripsAndTheBackgroundWindow() {
		assertTrue(LcdLetterbox.hasStrips(200, 40, 200, 30));		// above and below
		assertTrue(LcdLetterbox.hasStrips(200, 40, 150, 40));		// beside
		assertFalse(LcdLetterbox.hasStrips(200, 40, 199.7f, 40));	// a rounding, not a strip
		// The background reaches one view pixel beyond the window: 2.5 view pixels per screen pixel across, 4 down.
		assertArrayEquals(new float[] {99.6f, 49.75f, 300.4f, 90.25f},
				LcdLetterbox.window(100, 50, 300, 90, 2.5f, 4f), 1e-4f);
	}
}
