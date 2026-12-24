// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

// The display of the HP 38G is not shown blank for a moment (lcd-hold38.h).
#include <stdio.h>
#include "lcd-hold38.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)
#define MS 4000u		// cycles in a millisecond

int main(void)
{
	LcdHold38 h = {0};
	unsigned t = 0xFFFFFFF0u;									// the clock may wrap
	CHECK(!LcdHold38Wait(&h, 1, 0, t, 0));						// blank from the start: a new calculator
	CHECK(!LcdHold38Wait(&h, 0, 0, t, 0));
	// the ROM clears the display and writes it again
	CHECK(LcdHold38Wait(&h, 1, 0, t, 0));
	CHECK(LcdHold38Wait(&h, 1, 0, t + 14, 14 * MS));
	CHECK(!LcdHold38Wait(&h, 0, 0, t + 15, 15 * MS));
	CHECK(!h.held);
	// it stays blank: shown after 50 ms of the calculator's time, and then at once
	CHECK(LcdHold38Wait(&h, 1, 0, t + 100, 100 * MS));
	CHECK(LcdHold38Wait(&h, 1, 0, t + 149, 149 * MS));
	CHECK(!LcdHold38Wait(&h, 1, 0, t + 150, 150 * MS));
	CHECK(!LcdHold38Wait(&h, 1, 0, t + 151, 151 * MS));
	// a calculator without a speed limit: not before 40 ms of the clock
	h = (LcdHold38){.shown = 1};
	CHECK(LcdHold38Wait(&h, 1, 0, 0, 0));
	CHECK(LcdHold38Wait(&h, 1, 0, 39, 1000 * MS));
	CHECK(!LcdHold38Wait(&h, 1, 0, 40, 1000 * MS));
	// a busy phone: the calculator hardly runs, and half a second is the end
	h = (LcdHold38){.shown = 1};
	CHECK(LcdHold38Wait(&h, 1, 0, 0, 0));
	CHECK(LcdHold38Wait(&h, 1, 0, 499, MS));
	CHECK(!LcdHold38Wait(&h, 1, 0, 500, MS));
	// it was switched off
	h = (LcdHold38){.shown = 1};
	CHECK(LcdHold38Wait(&h, 1, 0, 0, 0));
	CHECK(!LcdHold38Wait(&h, 1, 1, 5, 5 * MS));
	if (!failures) printf("lcd hold 38G: all checks passed\n");
	return failures != 0;
}
