// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// The number reader of Paste passes over the other decimal mark wherever it stands and over the upper digits of a long
// exponent: 1,2,3 would be 123, (1.5;2.5) would be (15,25) and 1E4294967297 would be 10. No Android in here (host test).
#include <string.h>

static int SpaceByte(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

// One number with this decimal mark; the other mark groups the digits before it by three. An exponent of three digits at most.
static int PlainNumber(const char *p, const char *end, char decimal)
{
    const char group = decimal == '.' ? ',' : '.';
    int digits = 0, run = 0, groups = 0;

    while (p < end && SpaceByte(*p)) ++p;
    while (p < end && SpaceByte(end[-1])) --end;
    if (p < end && (*p == '+' || *p == '-')) ++p;
    for (; p < end && ((*p >= '0' && *p <= '9') || *p == group); ++p) {
        if (*p != group) {
            ++digits;
            ++run;
        } else {
            if (groups ? run != 3 : run < 1 || run > 3) return 0;
            groups = 1;
            run = 0;
        }
    }
    if (groups && run != 3) return 0;
    if (p < end && *p == decimal) for (++p; p < end && *p >= '0' && *p <= '9'; ++p) ++digits;
    if (!digits) return 0;
    if (p == end) return 1;
    if (*p != 'E' && *p != 'e') return 0;
    if (++p < end && (*p == '+' || *p == '-')) ++p;
    for (digits = run = 0; p < end && *p >= '0' && *p <= '9'; ++p, ++run) digits += digits || *p != '0';
    return p == end && run && digits <= 3;
}

// 0: the text is not a number, whatever the reader makes of it. The text is one of the calculator's characters.
static int ReadsAsNumber(const char *text)
{
    const char *end = text + strlen(text);

    while (text < end && SpaceByte(*text)) ++text;
    while (end > text && SpaceByte(end[-1])) --end;
    if (end - text > 2 && *text == '(' && end[-1] == ')') {
        // as the reader has it: with ; between the two the decimal mark is the comma, else the point
        const char *mark = memchr(text, ';', (size_t) (end - text));
        const char decimal = mark ? ',' : '.';
        if (!mark) mark = memchr(text, ',', (size_t) (end - text));
        if (!mark || memchr(mark + 1, *mark, (size_t) (end - mark - 1))) return 0;
        return PlainNumber(text + 1, mark, decimal) && PlainNumber(mark + 1, end - 1, decimal);
    }
    return PlainNumber(text, end, '.') || PlainNumber(text, end, ',');
}
