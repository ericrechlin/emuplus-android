// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

// When the HP-71B has taken a key (keys-taken.h). The stored nibbles and the places in the key scan are those the
// ROM showed in the running app.

#include <stdio.h>
#include <string.h>

#include "keys-taken.h"

static unsigned short rows[KEYS_TAKEN_ROWS];
static unsigned char saved[KEYS_TAKEN_COLUMNS];
static KeysScan scan;
static int failures;

static void expect(const char *what, int wanted)
{
	int got = KeysTaken(&scan,rows,saved);
	if (got != wanted) { printf("FAIL %s: %d, not %d\n",what,got,wanted); ++failures; }
}

static void at(int on, int press, int begun, int busy, unsigned long pc)
{
	KeysScan s = { on, press, begun, busy, pc };
	scan = s;
}

int main(void)
{
	// ON: row 0, column 0, and its own line
	rows[0] = 1;
	at(1,1,0,0,0x00D2F);						expect("ON, still in the wait for a steady keyboard",0);
	at(1,1,1,1,0x00D77);						expect("ON, inside the loop",0);
	saved[0] = 5;								expect("ON, stored, but the loop still runs",0);
	at(1,1,1,1,0x00DC5);						expect("ON, stored, behind the loop",1);
	at(1,1,1,1,0x00F9A);						expect("ON held: the calculator stays inside the scan",1);
	at(1,1,0,1,0x00F9A);						expect("ON again, only the ON from before is stored",0);
	saved[0] = 4; at(1,1,1,1,0x00F9A);			expect("another key of the column is not ON",0);
	saved[0] = 5; rows[2] = 0x10;				expect("ON is stored, the key beside it not yet",0);
	saved[4] = 4;								expect("ON and the key beside it are stored",1);
	saved[4] = 0; at(1,0,0,1,0x00F9A);			expect("a key beside ON goes down: the scan will not see it",1);
	rows[2] = 0;								expect("the key beside ON comes up again",1);
	rows[0] = 0;
	at(0,0,0,0,0x006ED);						expect("ON is up, but still stored",0);
	saved[0] = 0;								expect("ON is up, and seen so",1);

	// a digit: the whole scan must be over, and nothing else be stored
	rows[1] = 1 << 5;
	at(0,1,1,1,0x00F00); saved[5] = 2;			expect("a digit, stored, the scan not over",0);
	at(0,1,1,0,0x006ED);						expect("a digit, the scan is over",1);
	at(0,1,0,0,0x006ED);						expect("the same digit again, not scanned yet",0);
	at(0,1,1,0,0x006ED); saved[7] = 1;			expect("an older key is still stored",0);
	saved[7] = 0; rows[1] = 0; at(0,0,1,0,0x006ED); expect("the digit is up, but still stored",0);
	saved[5] = 0;								expect("the digit is up, and seen so",1);
	if (failures) return 1;
	printf("keys-taken: a key is taken when a scan that began after it has stored it\n");
	return 0;
}
