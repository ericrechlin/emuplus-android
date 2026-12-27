// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// The text of a Paste for the HP-71B, which takes the characters from blank to '~'. No Android in here (host test).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// A character as NewStringUTF() reads it: one above U+FFFF is two of three bytes there. Returns the end.
static char *PasteChar(char *out, unsigned unit)
{
	if (unit < 0x80) *out++ = (char) unit;
	else if (unit < 0x800)
	{
		*out++ = (char) (0xC0 | unit >> 6);
		*out++ = (char) (0x80 | (unit & 0x3F));
	}
	else
	{
		*out++ = (char) (0xE0 | unit >> 12);
		*out++ = (char) (0x80 | (unit >> 6 & 0x3F));
		*out++ = (char) (0x80 | (unit & 0x3F));
	}
	return out;
}

// The lines that have more than blanks, each with its 0 at the end; row[i] is the place of the line in the text.
// To be freed with PasteFree().
typedef struct
{
	char *text, **line;
	unsigned *row, lines;
} PASTETEXT;

static void PasteFree(PASTETEXT *paste)
{
	free(paste->text);
	free(paste->line);
	free(paste->row);
	memset(paste,0,sizeof(*paste));
}

// 0, with the reason in why, when the text has a character that the calculator does not have, or there is no memory.
// A tab and a no-break space are blanks. A line ends with CR, LF or both.
static int PasteRead(const unsigned short *units, size_t n, PASTETEXT *paste, char *why, size_t size)
{
	size_t i = n > 0 && units[0] == 0xFEFF, first = i, used = 0, rows = 1;
	unsigned row = 1, badRow = 0, code = 0;
	char shown[7] = "";

	why[0] = 0;
	for (size_t k = i; k < n; ++k) rows += units[k] == '\r' || units[k] == '\n';
	paste->text = malloc(n + 1);
	paste->line = calloc(rows,sizeof(*paste->line));
	paste->row = calloc(rows,sizeof(*paste->row));
	paste->lines = 0;
	if (!paste->text || !paste->line || !paste->row)
	{
		PasteFree(paste);
		snprintf(why,size,"There is not enough memory. Nothing was pasted.");
		return 0;
	}
	for (; i <= n; ++i)
	{
		unsigned c = i < n ? units[i] : '\n';

		if (c == '\r' || c == '\n')
		{
			char *line = paste->text + used;
			int blank = 1;

			for (size_t k = first; k < i; ++k)
			{
				line[k - first] = units[k] == '\t' || units[k] == 0xA0 ? ' ' : (char) units[k];
				blank &= line[k - first] == ' ';
			}
			line[i - first] = 0;
			if (!blank)
			{
				used += i - first + 1;
				paste->line[paste->lines] = line;
				paste->row[paste->lines++] = row;
			}
			if (c == '\r' && i + 1 < n && units[i + 1] == '\n') ++i;
			first = i + 1;
			++row;
		}
		else if ((c < 32 || c > 126) && c != '\t' && c != 0xA0 && !badRow)
		{
			badRow = row;
			code = c;
			if (c != 0) *PasteChar(shown,c) = 0;
			if (c >= 0xD800 && c < 0xDC00 && i + 1 < n && units[i + 1] >= 0xDC00 && units[i + 1] < 0xE000)
			{
				*PasteChar(PasteChar(shown,c),units[i + 1]) = 0;
				code = 0x10000 + ((c - 0xD800) << 10) + (units[i + 1] - 0xDC00);
			}
		}
	}
	if (!badRow) return 1;

	{
		char where[40] = "The text", what[24];

		if (paste->lines > 1) snprintf(where,sizeof(where),"Line %u of the text",badRow);
		if (shown[0]) snprintf(what,sizeof(what),": \"%s\" (U+%04X)",shown,code);
		else snprintf(what,sizeof(what)," (U+%04X)",code);
		snprintf(why,size,"%s has a character that the HP-71B does not take%s. Nothing was pasted.",where,what);
	}
	PasteFree(paste);
	return 0;
}
