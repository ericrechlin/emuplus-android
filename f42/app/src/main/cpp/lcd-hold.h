// Emu42+ for Android: a display that blanks for one tick of the LCD timer is not shown blank.
//
// Some calculators of the family (the HP-10B, 14B and 17B among them) write the display in two steps: the ROM
// clears every dot, and a moment later writes the new ones. The LCD timer can compose the picture between the
// two steps, and the screen flashed blank for one frame at each key. A display with no dot on is therefore taken
// only when it is still blank at the third tick (about 48 ms) or when the calculator stops its display task.
#ifndef LCD_HOLD_H
#define LCD_HOLD_H

#define LCD_HOLD_TICKS 3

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
