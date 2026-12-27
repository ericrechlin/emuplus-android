// SPDX-License-Identifier: GPL-2.0-or-later
#include <stdio.h>
#include "paste-number.h"

int main(void)
{
    static const char *const numbers[] = {"77", "-12", "+5", "12.5", "12,5", "1234,5", "1,234.5", "1.234,5", "1,234,567", "1.234.567,89",
        "-1,234,567.", ".5", "5.", "0,0001", "1.5E-3", "1.5e+003", "2E499", "0E0", " 12 \r\n", "(1,2)", "(1.5E3,-2)", "(1,5;2,5)", "( 1.5 , -2.5 )", "(1.234,5;2)", "12345678901234567890"};
    static const char *const others[] = {"", ".", "1,,234.5", "1,2,3", "12,34,567", "1234,567.8", "1.234.56", "1,234.567.8", "1.2,3.4", "0.0+1",
        "1E4294967297", "1E1000", "1E", "1.234,567,890", "1.5,234", "1E5.5", "(1,2,3)", "(1;2;3)", "(1.5;2.5)", "(-1.5;2.5)", "(1,5;2.5)", "(1.234.5;2)", "()", "(1)", "12?", "1 2", "E5", "12-", "1,23.4", "AB"};
    int failures = 0;

    for (unsigned i = 0; i < sizeof(numbers) / sizeof(*numbers); ++i)
        if (!ReadsAsNumber(numbers[i])) { ++failures; printf("a number: %s\n", numbers[i]); }
    for (unsigned i = 0; i < sizeof(others) / sizeof(*others); ++i)
        if (ReadsAsNumber(others[i])) { ++failures; printf("no number: %s\n", others[i]); }
    printf("Numbers to paste: %d failures\n", failures);
    return failures != 0;
}
