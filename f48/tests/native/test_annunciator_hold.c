// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

// An annunciator that goes off for a moment only stays on the screen (annunciator-hold.h).
#include <stdio.h>
#include "annunciator-hold.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)
#define MS 4000u		// cycles in a millisecond
#define INK 0u
#define PALE 0xA8C0B0u

int main(void)
{
	AnnunciatorHold h = {0};
	unsigned t = 0xFFFFFFF0u;												// the clock may wrap
	CHECK(!AnnunciatorHoldReport(&h, 0, INK, 0, INK, t, 0) && !h.held);		// off and stays off
	CHECK(AnnunciatorHoldReport(&h, 0, INK, 1, INK, t, 0) && !h.held);		// a shift key: shown at once
	// the ROM switches it off and on again: nothing to draw
	CHECK(!AnnunciatorHoldReport(&h, 1, INK, 0, INK, t, 0) && h.held);
	CHECK(!AnnunciatorHoldEnds(&h, 0, t + 20, 20 * MS));
	CHECK(!AnnunciatorHoldReport(&h, 0, INK, 0, INK, t + 20, 20 * MS) && h.held && h.since == t);
	CHECK(!AnnunciatorHoldReport(&h, 0, INK, 1, INK, t + 21, 21 * MS) && !h.held);
	CHECK(!AnnunciatorHoldEnds(&h, 1, t + 1000, 1000 * MS));
	// it stays off: taken away after 50 ms of the calculator's time, once
	CHECK(!AnnunciatorHoldReport(&h, 1, INK, 0, INK, t, 0));
	CHECK(!AnnunciatorHoldEnds(&h, 0, t + 49, 49 * MS));
	CHECK(AnnunciatorHoldEnds(&h, 0, t + 50, 50 * MS) && !h.held);
	CHECK(!AnnunciatorHoldEnds(&h, 0, t + 51, 51 * MS));
	// a calculator without a speed limit: not before 40 ms of the clock
	CHECK(!AnnunciatorHoldReport(&h, 1, INK, 0, INK, 0, 0));
	CHECK(!AnnunciatorHoldEnds(&h, 0, 39, 1000 * MS));
	CHECK(AnnunciatorHoldEnds(&h, 0, 40, 1000 * MS));
	// a busy phone: the calculator hardly runs, and half a second is the end
	CHECK(!AnnunciatorHoldReport(&h, 1, INK, 0, INK, 0, 0));
	CHECK(!AnnunciatorHoldEnds(&h, 0, 499, MS));
	CHECK(AnnunciatorHoldEnds(&h, 0, 500, MS));
	// the calculator sleeps
	CHECK(!AnnunciatorHoldReport(&h, 1, INK, 0, INK, 0, 0));
	CHECK(AnnunciatorHoldEnds(&h, 1, 5, 5 * MS));
	// it is switched off, or the contrast changes: at once, held or not
	CHECK(AnnunciatorHoldReport(&h, 1, INK, 0, PALE, 0, 0) && !h.held);
	CHECK(!AnnunciatorHoldReport(&h, 1, INK, 0, INK, 0, 0) && h.held);
	CHECK(AnnunciatorHoldReport(&h, 0, INK, 0, PALE, 1, MS) && !h.held);
	CHECK(AnnunciatorHoldReport(&h, 1, INK, 1, PALE, 0, 0));
	if (!failures) printf("annunciator hold: all checks passed\n");
	return failures != 0;
}
