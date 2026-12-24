// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

// Whether the HP-71B has taken the keyboard as it is now.
//
// Its key scan, KEYSCN, reads the keys in a short loop and stores them at KEYSAV, a nibble for each column with a
// bit for each row. A read of a key's row alone does not say that a key was taken: the wait for a steady keyboard
// before the scan reads the rows too, and stores nothing. KEYSAV can still show a key from before, so a press also
// needs a scan that began after it.
//
// ON is different. It has a line of its own, which the scan sees in every row it reads, so more is stored than the
// one key; and the calculator stays inside KEYSCN, behind the loop, for as long as ON is down. No other scan starts in
// that time: a key that goes down or comes up beside ON is never stored, so there is nothing to wait for.
#ifndef KEYS_TAKEN_H
#define KEYS_TAKEN_H

#define KEYS_TAKEN_ROWS		4
#define KEYS_TAKEN_COLUMNS	14
#define KEYSCN_LOOP_FIRST	0x00D4D			// the loop and the store at KEYSAV
#define KEYSCN_LOOP_END		0x00DC5

typedef struct {
	int on;									// the line of ON is up
	int press;								// the last change was a key going down, but not beside ON,
	int begun;								// and a scan has begun since
	int busy;								// the calculator is inside KEYSCN,
	unsigned long pc;						// at this place
} KeysScan;

// rows: the keys that are down, a bit for each column. saved: KEYSAV, the nibble of column 0 first.
static inline int KeysTaken(const KeysScan *scan, const unsigned short rows[KEYS_TAKEN_ROWS], const unsigned char saved[KEYS_TAKEN_COLUMNS])
{
	int inLoop = scan->pc >= KEYSCN_LOOP_FIRST && scan->pc < KEYSCN_LOOP_END;
	int row, col;

	if (scan->on && !scan->press) return 1;
	if (scan->press && (!scan->begun || (scan->on ? inLoop : scan->busy))) return 0;
	for (col = 0; col < KEYS_TAKEN_COLUMNS; ++col)
	{
		int down = 0;
		for (row = 0; row < KEYS_TAKEN_ROWS; ++row)
			if (rows[row] & (1u << col)) down |= 1 << row;
		if (scan->on ? (saved[col] & down) != down : (saved[col] & 0xF) != down) return 0;
	}
	return 1;
}

#endif
