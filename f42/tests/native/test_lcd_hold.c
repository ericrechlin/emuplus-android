// The display of the 42 is not shown blank for a moment (lcd-hold.h).
#include <stdio.h>
#include "lcd-hold.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

#define TICK LCD_HOLD_T2_PER_TICK

int main(void)
{
    LcdHold h = {0};
    // at the calculator's own speed a blank display is held for 25 ticks and taken at the next (about 410 ms)
    for (int i = 0; i < 25; i++) CHECK(!LcdHoldTake(&h, 1, 0, 0, TICK));
    CHECK(LcdHoldTake(&h, 1, 0, 0, TICK));
    // the time before the display went blank does not count: the task had stopped 270 ms before, the dots still shown
    h = (LcdHold){0};
    CHECK(!LcdHoldTake(&h, 1, 0, 0, 4383));
    CHECK(!LcdHoldTake(&h, 1, 0, 0, TICK));
    CHECK(LcdHoldTake(&h, 0, 0, 0, TICK));
    // the ROM clears and writes: the blank is dropped when the dots come back on the next tick
    h = (LcdHold){0};
    CHECK(!LcdHoldTake(&h, 1, 0, 0, TICK));
    CHECK(LcdHoldTake(&h, 0, 0, 0, TICK));
    CHECK(h.t2 == 0 && h.ticks == 0);
    // after that a new blank waits again from the start
    CHECK(!LcdHoldTake(&h, 1, 0, 0, TICK));
    // a display with dots, and a blank that follows a blank, are taken at once
    CHECK(LcdHoldTake(&h, 0, 1, 0, TICK));
    CHECK(LcdHoldTake(&h, 1, 1, 0, TICK));
    // the calculator stopped its display task: no tick will come, so the blank is taken at once
    h = (LcdHold){0};
    CHECK(LcdHoldTake(&h, 1, 0, 1, TICK));
    // a calculator the phone holds up (it ran a hundredth of its time) is held for as long as it takes to run 400 ms
    h = (LcdHold){0};
    int ticks = 0;
    while (!LcdHoldTake(&h, 1, 0, 0, TICK / 100)) ticks++;
    CHECK(ticks == LCD_HOLD_MAX_TICKS - 1);        // 120 ticks of the clock are less than 400 ms of its time: the cap decides
    h = (LcdHold){0};
    ticks = 0;
    while (!LcdHoldTake(&h, 1, 0, 0, TICK / 4)) ticks++;
    CHECK(ticks == 97);                             // 6554 / 68 frames: the 97th tick after the first
    // a calculator that does not run at all gives the display up at the cap
    h = (LcdHold){0};
    ticks = 0;
    while (!LcdHoldTake(&h, 1, 0, 0, 0)) ticks++;
    CHECK(ticks == LCD_HOLD_MAX_TICKS - 1);
    // a calculator faster than its own speed is not held longer than before
    h = (LcdHold){0};
    ticks = 0;
    while (!LcdHoldTake(&h, 1, 0, 0, 4 * TICK)) ticks++;
    CHECK(ticks == 7);                              // 6554 / 1092 frames, rounded up
    // the timer of a stopped display task waits again while the calculator has run less than 400 ms, up to the cap
    CHECK(LcdHoldRearm(0, 0));
    CHECK(LcdHoldRearm(LCD_HOLD_T2 - 1, 5));
    CHECK(!LcdHoldRearm(LCD_HOLD_T2, 0));
    CHECK(!LcdHoldRearm(0, LCD_HOLD_MAX_TICKS / 6));
    // the timer of a blank does not end the next one
    h = (LcdHold){0};
    CHECK(!LcdHoldTake(&h, 1, 0, 0, TICK));
    unsigned first = LcdHoldArm(&h);
    CHECK(LcdHoldDue(&h, first));
    CHECK(LcdHoldTake(&h, 0, 0, 0, TICK));         // the display is back
    CHECK(!LcdHoldDue(&h, first));
    CHECK(!LcdHoldTake(&h, 1, 0, 0, TICK));        // blank again, the first timer still runs
    CHECK(!LcdHoldDue(&h, first));
    unsigned second = LcdHoldArm(&h);
    CHECK(!LcdHoldDue(&h, first) && LcdHoldDue(&h, second));
    LcdHoldDrop(&h);                                // back with the same dots as before
    CHECK(!LcdHoldDue(&h, second));
    // the 10B shows no number while only annunciators are on, and shows one with any segment of a digit: kinds 0 to 6
    // are the digits, 7 and 8 the point and the comma, 9 and up the annunciators (UpdateDisplayBert in display.c)
    unsigned short segments[24] = {0};
    CHECK(LcdHoldNoNumber(segments));
    for (int i = 9; i < 24; i++) segments[i] = 1;
    CHECK(LcdHoldNoNumber(segments));
    for (int i = 0; i < 9; i++) {
        segments[i] = 1 << 11;
        CHECK(!LcdHoldNoNumber(segments));
        segments[i] = 0;
    }
    if (!failures) printf("lcd hold: all checks passed\n");
    return failures != 0;
}
