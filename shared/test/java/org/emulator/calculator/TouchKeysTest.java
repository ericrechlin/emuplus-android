package org.emulator.calculator;

import org.junit.Test;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertTrue;

/** Each finger on the faceplate holds its own key until it lifts. */
public class TouchKeysTest {

	/** A faceplate of buttons 10 wide in a row: x / 10 is the button, x 100 and up is outside, 90..99 a key hint. */
	private static final class Calculator implements TouchKeys.Calculator {
		final List<String> calls = new ArrayList<>();
		@Override public int touchDown(int x, int y) {
			int pressed = x >= 100 ? TouchKeys.NOTHING : x >= 90 ? TouchKeys.OTHER : x / 10;
			calls.add("down " + pressed);
			return pressed;
		}
		@Override public void releaseButton(int button) { calls.add("release " + button); }
		@Override public void buttonUp(int x, int y) { calls.add("up all"); }
	}

	@Test
	public void aHeldKeyStaysDownWhileAnotherFingerTaps() {
		Calculator c = new Calculator();
		TouchKeys keys = new TouchKeys(c);
		assertTrue(keys.down(0, 15, 0));       // ALPHA, held
		for (int x : new int[] {25, 35, 45}) { // three letters with a second finger
			assertTrue(keys.down(1, x, 0));
			keys.up(1, x, 0);
		}
		assertTrue(keys.isHolding());
		keys.up(0, 15, 0);
		assertFalse(keys.isHolding());
		assertEquals(Arrays.asList("down 1", "down 2", "release 2", "down 3", "release 3", "down 4", "release 4", "up all"), c.calls);
	}

	@Test
	public void fingersAreKnownByIdNotByIndex() {
		Calculator c = new Calculator();
		TouchKeys keys = new TouchKeys(c);
		keys.down(0, 15, 0);                   // finger 0 on button 1
		keys.down(1, 25, 0);                   // finger 1 on button 2
		keys.down(2, 35, 0);                   // finger 2 on button 3
		keys.up(0, 15, 0);                     // finger 0 lifts: finger 2 is now at index 1
		keys.up(2, 35, 0);
		keys.up(1, 25, 0);
		assertEquals(Arrays.asList("down 1", "down 2", "down 3", "release 1", "release 3", "up all"), c.calls);
	}

	@Test
	public void aFingerOffTheButtonsReleasesNothingHeld() {
		Calculator c = new Calculator();
		TouchKeys keys = new TouchKeys(c);
		keys.down(0, 15, 0);
		assertFalse(keys.down(1, 150, 0));     // on the display, say
		keys.up(1, 150, 0);
		keys.up(0, 15, 0);
		assertEquals(Arrays.asList("down 1", "down -1", "up all"), c.calls);
	}

	@Test
	public void twoFingersOnOneButtonHoldItUntilBothLift() {
		Calculator c = new Calculator();
		TouchKeys keys = new TouchKeys(c);
		keys.down(0, 15, 0);
		keys.down(1, 25, 0);
		keys.down(2, 26, 0);
		keys.up(1, 25, 0);                     // finger 2 still on button 2
		keys.up(2, 26, 0);
		keys.up(0, 15, 0);
		assertEquals(Arrays.asList("down 1", "down 2", "down 2", "release 2", "up all"), c.calls);
	}

	@Test
	public void somethingElsePressedIsReleasedByItsFinger() {
		Calculator c = new Calculator();
		TouchKeys keys = new TouchKeys(c);
		keys.down(0, 15, 0);
		assertTrue(keys.down(1, 95, 0));       // a Large Screen key hint
		keys.up(1, 95, 0);
		keys.up(0, 15, 0);
		assertEquals(Arrays.asList("down 1", "down -2", "release -2", "up all"), c.calls);
	}

	@Test
	public void cancelReleasesEverythingOnce() {
		Calculator c = new Calculator();
		TouchKeys keys = new TouchKeys(c);
		keys.cancel();                         // nothing held: nothing to tell
		keys.down(0, 15, 0);
		keys.down(1, 25, 0);
		keys.cancel();
		assertFalse(keys.isHolding());
		keys.clear();
		assertEquals(Arrays.asList("down 1", "down 2", "up all"), c.calls);
	}

	@Test
	public void aSingleFingerIsTheMouseAsBefore() {
		Calculator c = new Calculator();
		TouchKeys keys = new TouchKeys(c);
		keys.down(0, 15, 0);
		keys.up(0, 15, 0);
		keys.down(0, 150, 0);
		keys.up(0, 150, 0);
		assertEquals(Arrays.asList("down 1", "up all", "down -1", "up all"), c.calls);
	}
}
