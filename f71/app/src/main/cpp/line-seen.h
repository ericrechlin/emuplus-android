// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

// Whether the display line of the HP-71B is another one than at the last call.
//
// The thread of the display timer asks at every tick, and the calculator writes the line at the same time. The
// line is therefore copied once, and the copy is both compared and kept. Comparing the calculator's memory and
// then copying it would lose a change between the two: it would be kept as seen and never painted. A line that
// is caught half written differs again at the next tick.
#ifndef LINE_SEEN_H
#define LINE_SEEN_H

#include <stdatomic.h>
#include <string.h>

#ifndef LINE_SEEN_HOOK
#define LINE_SEEN_HOOK()					// the test changes the calculator's memory here
#endif

#define LINE_SEEN_NIBBLES 192				// 96 characters, two nibbles each

typedef struct {
	int state;								// where the line is shown
	unsigned char line[LINE_SEEN_NIBBLES];
	unsigned char device[5];				// the ROM's display device: its state and its address
} LineSeen;

// line, set (1 nibble) and address (4 nibbles) are the calculator's memory.
static inline int LineSeenChanged(LineSeen *seen, int state, const unsigned char *line, const unsigned char *set, const unsigned char *address)
{
	LineSeen now;
	int changed;

	now.state = state;
	memcpy(now.line,line,sizeof(now.line));
	now.device[0] = *set;
	memcpy(now.device + 1,address,4);
	// the compiler must not read the calculator's memory a second time in place of the copy
	atomic_signal_fence(memory_order_seq_cst);
	LINE_SEEN_HOOK();
	changed = seen->state != now.state || memcmp(seen->line,now.line,sizeof(now.line)) != 0 ||
		memcmp(seen->device,now.device,sizeof(now.device)) != 0;
	*seen = now;
	return changed;
}

#endif
