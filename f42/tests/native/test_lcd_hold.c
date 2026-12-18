// The display of the 42 is not shown blank for one tick (lcd-hold.h).
#include <stdio.h>
#include "lcd-hold.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

int main(void)
{
    LcdHold h = {0};
    // a blank display after one with dots waits LCD_HOLD_TICKS - 1 ticks, the next takes it
    for (int i = 1; i < LCD_HOLD_TICKS; i++) CHECK(!LcdHoldTake(&h, 1, 0, 0));
    CHECK(LcdHoldTake(&h, 1, 0, 0));
    // the ROM clears and writes: the blank is dropped when the dots come back on the next tick
    h = (LcdHold){0};
    CHECK(!LcdHoldTake(&h, 1, 0, 0));
    CHECK(LcdHoldTake(&h, 0, 0, 0));
    CHECK(h.blankTicks == 0);
    // after that a new blank waits again from the start
    CHECK(!LcdHoldTake(&h, 1, 0, 0));
    // a display with dots, and a blank that follows a blank, are taken at once
    CHECK(LcdHoldTake(&h, 0, 1, 0));
    CHECK(LcdHoldTake(&h, 1, 1, 0));
    // the calculator stopped its display task: no tick will come, so the blank is taken at once
    h = (LcdHold){0};
    CHECK(LcdHoldTake(&h, 1, 0, 1));
    // the hold never lasts more than LCD_HOLD_TICKS ticks, whatever happened before
    for (int start = 0; start < 5; start++) {
        h = (LcdHold){0};
        int ticks = 0;
        while (!LcdHoldTake(&h, 1, 0, 0)) ticks++;
        CHECK(ticks == LCD_HOLD_TICKS - 1);
    }
    if (!failures) printf("lcd hold: all checks passed\n");
    return failures != 0;
}
