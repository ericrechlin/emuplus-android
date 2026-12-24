package org.emulator.calculator;

import java.util.HashMap;
import java.util.Map;

/**
 * Each finger on the faceplate holds its own calculator key, as on the calculator: hold ALPHA or a
 * shift with one finger and type with another, and the held key stays down until its finger lifts.
 *
 * <p>The core's mouse model has one pointer: a button going up releases every button held
 * ({@code MouseButtonUpAt}). So a finger's key is released alone ({@code KmlReleaseButton}) while
 * other fingers still hold theirs, and only the last finger up goes through the mouse model, which
 * also releases anything else left down. Fingers are told apart by their pointer id, which, unlike
 * the pointer index, stays the same while other fingers go down and up.
 *
 * <p>A mouse has one pointer id, so a right-click that holds a key and a left click that follows
 * behave as on Windows: the left button going up releases both.
 */
public final class TouchKeys {

	/** What a finger pressed: nothing. */
	public static final int NOTHING = -1;
	/** What a finger pressed: something other than a faceplate button, such as a Large Screen key hint. */
	public static final int OTHER = -2;

	/** The calculator side, the app's NativeLib. Coordinates are the faceplate's. */
	public interface Calculator {
		/** A finger goes down at (x, y): the button it pressed, {@link #OTHER}, or {@link #NOTHING}. */
		int touchDown(int x, int y);

		/** Release what one finger pressed, a button or {@link #OTHER}, while other fingers hold theirs. */
		void releaseButton(int button);

		/** The last finger goes up at (x, y): the mouse button going up, which releases everything held. */
		void buttonUp(int x, int y);
	}

	private final Calculator calculator;
	private final Map<Integer, Integer> held = new HashMap<>();   // pointer id -> what it pressed
	private long lastUp = Long.MIN_VALUE / 2;                      // System.nanoTime() of the last finger lifted

	public TouchKeys(Calculator calculator) {
		this.calculator = calculator;
	}

	/** Finger {@code pointerId} goes down at (x, y); true if it pressed something. */
	public boolean down(int pointerId, int x, int y) {
		if (held.containsValue(OTHER)) {          // a key hint is held alone
			held.remove(pointerId);
			return false;
		}
		int pressed = calculator.touchDown(x, y);
		if (pressed == NOTHING) {
			held.remove(pointerId);
			return false;
		}
		held.put(pointerId, pressed);
		return true;
	}

	/** Finger {@code pointerId} goes up at (x, y). */
	public void up(int pointerId, int x, int y) {
		Integer pressed = held.remove(pointerId);
		lastUp = System.nanoTime();
		if (held.isEmpty()) {
			calculator.buttonUp(x, y);            // the last finger: as a single pointer always did
			return;
		}
		if (pressed == null) return;              // it held nothing; the others keep theirs
		if (pressed >= 0 && held.containsValue(pressed)) return;   // another finger is on the same button
		calculator.releaseButton(pressed);
	}

	/** Every finger is gone at once (the gesture was taken away): release whatever they held. */
	public void cancel() {
		if (held.isEmpty()) return;
		held.clear();
		calculator.buttonUp(-1, -1);              // on no button: releases everything held
	}

	/** Forget the fingers without telling the calculator, which has released everything itself. */
	public void clear() {
		held.clear();
	}

	/** True if this finger pressed a button or something else on the faceplate and has not lifted. */
	public boolean holds(int pointerId) {
		return held.containsKey(pointerId);
	}

	/** Milliseconds since a finger last lifted from the faceplate. */
	public long millisSinceLastUp() {
		return (System.nanoTime() - lastUp) / 1000000L;
	}

	/** True while a finger holds something on the faceplate. */
	public boolean isHolding() {
		return !held.isEmpty();
	}
}
