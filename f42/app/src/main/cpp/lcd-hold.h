// Emu42+ for Android: a display that blanks for a moment is not shown blank.
//
// The 10B stops its display task and starts it again around keys, and the 10B, 14B and 17B write the
// display in two steps: the ROM clears every dot, and a moment later writes the new ones. The LCD timer
// can compose the picture between the two steps, and the screen flashed blank for a frame at each key.
// A display with no dot on is therefore taken only when it is still blank at the sixth tick (about 100 ms;
// the emulator thread can be held up between the two steps). When the display task stops, no tick follows:
// a timer takes the display after the same time unless the task has started again.
#ifndef LCD_HOLD_H
#define LCD_HOLD_H

#define LCD_HOLD_TICKS 6
#define LCD_HOLD_MS 100                    // the same hold for a display task that stopped: no tick follows

typedef struct {
    int blankTicks;                        // ticks the new display has been blank while the shown one was not
} LcdHold;

// Whether the display just composed replaces the shown one.
//   nextBlank  no dot and no indicator is on in the new display
//   shownBlank the same of the display on the screen
//   release    the display task stopped: no further tick will come
static inline int LcdHoldTake(LcdHold *hold, int nextBlank, int shownBlank, int release)
{
    if (!nextBlank || shownBlank || release) {
        hold->blankTicks = 0;
        return 1;
    }
    if (++hold->blankTicks < LCD_HOLD_TICKS) return 0;
    hold->blankTicks = 0;
    return 1;
}

#endif
