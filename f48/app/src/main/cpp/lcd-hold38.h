// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

// Emu48+ for Android: the display of the HP 38G is not shown blank for a moment.
//
// When an entry begins, the ROM of the 38G clears the whole display and writes it again; in the traced cases that
// took 1 to 14 ms. On the calculator the liquid crystal is too slow to show it, but a phone that draws a frame in
// between flashes. So a display that has gone blank is shown only when it still is after 40 ms and after the
// calculator has run 50 ms of its own time (a busy phone may hold it up in between), or when the calculator sleeps:
// then nothing more is written. After half a second it is shown in any case.
#ifndef LCD_HOLD38_H
#define LCD_HOLD38_H

#define LCD_HOLD38_MS 40
#define LCD_HOLD38_MAX_MS 500
#define LCD_HOLD38_CYCLES 200000			// 50 ms at 4 MHz
#define LCD_HOLD38_POLL 20					// ms between two looks: nothing else may be painted meanwhile

typedef struct {
	int shown;								// the picture on the screen has dots in its display
	int held;								// a blank one waits
	unsigned since, cycles;					// the clock and the calculator's cycles when it went blank
} LcdHold38;

// Whether the picture just painted has to wait.
static inline int LcdHold38Wait(LcdHold38 *h, int blank, int asleep, unsigned now, unsigned cycles)
{
	if (!blank) {
		h->shown = 1;
		h->held = 0;
		return 0;
	}
	if (!h->shown) return 0;
	if (!h->held) {
		h->held = 1;
		h->since = now;
		h->cycles = cycles;
	}
	if (!asleep && now - h->since < LCD_HOLD38_MAX_MS
	    && (now - h->since < LCD_HOLD38_MS || cycles - h->cycles < LCD_HOLD38_CYCLES)) return 1;
	h->shown = h->held = 0;
	return 0;
}

#endif
