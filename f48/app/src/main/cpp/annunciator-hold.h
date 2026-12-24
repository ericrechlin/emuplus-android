// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

// Emu48+ for Android: an annunciator that goes off for a moment only stays on the screen.
//
// When a shift key or alpha is pressed, the ROM of the 38G, 39G, 48SX and 48GX switches the annunciator on, off and
// on again. In the traced cases it was off for 8,000 to 80,000 cycles, 2 to 20 ms at 4 MHz. The liquid crystal of
// the calculator is probably too slow to show it, but a phone that draws a frame in between flickers. So an
// annunciator that has gone off is taken away only when it still is off after 40 ms and after the calculator has run
// 50 ms of its own time (a busy phone may hold it up in between), or when the calculator sleeps: then nothing more
// is written. After half a second it is taken away in any case.
#ifndef ANNUNCIATOR_HOLD_H
#define ANNUNCIATOR_HOLD_H

#define ANNUNCIATOR_HOLD_MS 40
#define ANNUNCIATOR_HOLD_MAX_MS 500
#define ANNUNCIATOR_HOLD_CYCLES 200000		// 50 ms at 4 MHz
#define ANNUNCIATOR_HOLD_POLL 20			// ms between two looks

typedef struct {
	int held;								// off, and still on the screen
	unsigned ink;							// the ink it is shown with
	unsigned since, cycles;					// the clock and the calculator's cycles when it went off
} AnnunciatorHold;

// An annunciator is reported. was, is: shown before and now; the inks likewise. Returns whether the picture changes.
static inline int AnnunciatorHoldReport(AnnunciatorHold *h, int was, unsigned wasInk, int is, unsigned ink,
                                        unsigned now, unsigned cycles)
{
	if (h->held) {
		was = 1;
		wasInk = h->ink;
	}
	if (was && !is && ink == wasInk) {		// another ink: the display goes off or its contrast changes
		if (!h->held) {
			h->held = 1;
			h->ink = ink;
			h->since = now;
			h->cycles = cycles;
		}
		return 0;
	}
	h->held = 0;
	return was != is || (is && ink != wasInk);
}

// Whether a held annunciator has been off long enough; it is no longer held then.
static inline int AnnunciatorHoldEnds(AnnunciatorHold *h, int asleep, unsigned now, unsigned cycles)
{
	if (!h->held) return 0;
	if (!asleep && now - h->since < ANNUNCIATOR_HOLD_MAX_MS
	    && (now - h->since < ANNUNCIATOR_HOLD_MS || cycles - h->cycles < ANNUNCIATOR_HOLD_CYCLES)) return 0;
	h->held = 0;
	return 1;
}

#endif
