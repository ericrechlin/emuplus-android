// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

// The display line of the HP-71B (line-seen.h): a change is reported once, and one that comes while the line is
// being looked at is not lost.

#include <stdio.h>
#include <string.h>

static void hook(void);
#define LINE_SEEN_HOOK() hook()
#include "line-seen.h"

static unsigned char line[LINE_SEEN_NIBBLES], set, address[4];
static LineSeen seen = { .state = -1 };
static unsigned char *hookAt;				// the hook changes this nibble, once
static int failures;

static void hook(void)
{
	if (hookAt) *hookAt ^= 1;
	hookAt = NULL;
}

static int look(int state) { return LineSeenChanged(&seen,state,line,&set,address); }

static void expect(const char *what, int got, int wanted)
{
	if (got != wanted) { printf("FAIL %s: %d, not %d\n",what,got,wanted); ++failures; }
}

// a change that comes while the line is looked at: this look or the next one reports it, and what was kept is it
static void during(const char *what, unsigned char *nibble)
{
	int first, second;

	hookAt = nibble;
	first = look(9);
	second = look(9);
	expect(what,first || second,1);
	expect("quiet again",look(9),0);
}

int main(void)
{
	expect("the first line",look(9),1);
	expect("the same line",look(9),0);
	line[0] = 5; expect("the first character",look(9),1); expect("the same line",look(9),0);
	line[LINE_SEEN_NIBBLES - 1] = 5; expect("the last character",look(9),1); expect("the same line",look(9),0);
	set = 1; expect("the state of the display device",look(9),1); expect("the same line",look(9),0);
	address[3] = 9; expect("the address of the display device",look(9),1); expect("the same line",look(9),0);
	expect("another place",look(11),1); expect("back again",look(9),1); expect("the same line",look(9),0);
	during("the line changes meanwhile",&line[40]);
	during("the display device changes meanwhile",&set);
	during("its address changes meanwhile",&address[0]);
	if (failures) return 1;
	printf("line-seen: a change is reported once, none is lost\n");
	return 0;
}
