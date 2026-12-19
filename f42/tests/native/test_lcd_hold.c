// The display of the 42 is not shown blank for a moment (lcd-hold.h).
#include <stdio.h>
#include "lcd-hold.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

#define TICK LCD_HOLD_T2_PER_TICK

int main(void)
{
    LcdHold h = {0};
    // at the calculator's own speed a blank display is held for five ticks and taken at the sixth (about 100 ms)
    for (int i = 1; i < 6; i++) CHECK(!LcdHoldTake(&h, 1, 0, 0, TICK));
    CHECK(LcdHoldTake(&h, 1, 0, 0, TICK));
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
    // a calculator the phone holds up (it ran a hundredth of its time) is held for as long as it takes to run 90 ms
    h = (LcdHold){0};
    int ticks = 0;
    while (!LcdHoldTake(&h, 1, 0, 0, TICK / 100)) ticks++;
    CHECK(ticks == LCD_HOLD_MAX_TICKS - 1);        // 120 ticks of the clock are less than 90 ms of its time: the cap decides
    h = (LcdHold){0};
    ticks = 0;
    while (!LcdHoldTake(&h, 1, 0, 0, TICK / 4)) ticks++;
    CHECK(ticks == 21);                             // 1475 / 68 frames: the 22nd tick
    // a calculator that does not run at all gives the display up at the cap
    h = (LcdHold){0};
    ticks = 0;
    while (!LcdHoldTake(&h, 1, 0, 0, 0)) ticks++;
    CHECK(ticks == LCD_HOLD_MAX_TICKS - 1);
    // a calculator faster than its own speed is not held longer than before
    h = (LcdHold){0};
    ticks = 0;
    while (!LcdHoldTake(&h, 1, 0, 0, 4 * TICK)) ticks++;
    CHECK(ticks == 1);
    // the timer of a stopped display task waits again while the calculator has run less than 90 ms, up to the cap
    CHECK(LcdHoldRearm(0, 0));
    CHECK(LcdHoldRearm(LCD_HOLD_T2 - 1, 5));
    CHECK(!LcdHoldRearm(LCD_HOLD_T2, 0));
    CHECK(!LcdHoldRearm(0, LCD_HOLD_MAX_TICKS / 6));
    if (!failures) printf("lcd hold: all checks passed\n");
    return failures != 0;
}
