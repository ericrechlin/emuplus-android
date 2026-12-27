// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// The number reader of Paste passes over a comma anywhere and over the upper digits of a long exponent: 1,2,3 would
// be 123 and 1E4294967297 would be 10. No Android in here (host test).
#include <string.h>

// Digits, and an exponent of three digits at most. Of two kinds of marks the last one is the decimal mark, and so is a
// single mark; all others group the digits before it by three.
static int PlainNumber(const char *p, const char *end)
{
    const char *last[2] = {0}, *point = 0;
    int count[2] = {0}, digits = 0, run = 0, groups = 0;

    if (p < end && (*p == '+' || *p == '-')) ++p;
    for (const char *q = p; q < end; ++q)
        if (*q == '.' || *q == ',') {
            last[*q == ','] = q;
            ++count[*q == ','];
        }
    if (last[0] > last[1] ? count[0] == 1 : count[1] == 1) point = last[0] > last[1] ? last[0] : last[1];
    else if (count[0] && count[1]) return 0;

    for (; p < end && *p != 'E' && *p != 'e'; ++p) {
        if (*p >= '0' && *p <= '9') {
            ++digits;
            ++run;
        } else if (*p == '.' || *p == ',') {
            if (groups ? run != 3 : p != point && (run < 1 || run > 3)) return 0;
            groups = p != point;
            run = 0;
        } else return 0;
    }
    if (!digits || (groups && run != 3)) return 0;
    if (p == end) return 1;
    if (++p < end && (*p == '+' || *p == '-')) ++p;
    for (digits = run = 0; p < end && *p >= '0' && *p <= '9'; ++p, ++run) digits += digits || *p != '0';
    return p == end && run && digits <= 3;
}

// 0: the text is not a number, whatever the reader makes of it. The text is one of the calculator's characters.
static int ReadsAsNumber(const char *text)
{
    const char *end = text + strlen(text);

    while (text < end && strchr(" \t\r\n", *text)) ++text;
    while (end > text && strchr(" \t\r\n", end[-1])) --end;
    if (end - text > 2 && *text == '(' && end[-1] == ')') {
        const char *mark = memchr(text, ';', (size_t) (end - text));
        if (!mark) mark = memchr(text, ',', (size_t) (end - text));
        else if (memchr(mark + 1, ';', (size_t) (end - mark - 1))) return 0;
        // the point is the decimal mark when a comma stands between the two
        if (mark && *mark == ',' && memchr(mark + 1, ',', (size_t) (end - mark - 1))) return 0;
        return mark && PlainNumber(text + 1, mark) && PlainNumber(mark + 1, end - 1);
    }
    return PlainNumber(text, end);
}
