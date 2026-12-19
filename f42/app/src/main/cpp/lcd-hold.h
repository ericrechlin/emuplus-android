// Emu42+ for Android: a display that blanks for a moment is not shown blank.
//
// The 10B stops its display task and starts it again around keys, and the 10B, 14B and 17B write the
// display in two steps: the ROM clears every dot, and a moment later writes the new ones. The LCD timer
// can compose the picture between the two steps, and the screen flashed blank for a frame at each key.
// A display with no dot on is therefore taken only when it is still blank after 90 ms of the calculator's own
// time (the sixth tick when it runs at its speed). The time is the calculator's, not the clock's: a phone that
// holds the emulator thread up between the two steps for a second (a busy phone) would otherwise show the blank.
// A calculator that hardly runs gives the display up after 120 ticks. When the display task stops, no tick
// follows: a timer takes the display after 100 ms unless the task has started again.
#ifndef LCD_HOLD_H
#define LCD_HOLD_H

#define LCD_HOLD_T2 1475                   // 90 ms of the calculator's time, in frames of its 16384 Hz timer
#define LCD_HOLD_MAX_TICKS 120             // ticks (about 2 s) after which a calculator that hardly runs gives up
#define LCD_HOLD_MS 100                    // the same hold for a display task that stopped: no tick follows
#define LCD_HOLD_T2_PER_TICK 273           // the calculator's time between two ticks at its own speed

typedef struct {
    unsigned t2;                           // time of the calculator the new display has been blank, while the shown one was not
    int ticks;                             // ticks it has been blank
} LcdHold;

// Whether the display just composed replaces the shown one.
//   nextBlank  no dot and no indicator is on in the new display
//   shownBlank the same of the display on the screen
//   release    the display task stopped: no further tick will come
//   ranT2      the calculator's time since the last tick, in frames of its 16384 Hz timer
static inline int LcdHoldTake(LcdHold *hold, int nextBlank, int shownBlank, int release, unsigned ranT2)
{
    if (!nextBlank || shownBlank || release) {
        hold->t2 = 0;
        hold->ticks = 0;
        return 1;
    }
    hold->t2 += ranT2;
    if (++hold->ticks < LCD_HOLD_MAX_TICKS && hold->t2 < LCD_HOLD_T2) return 0;
    hold->t2 = 0;
    hold->ticks = 0;
    return 1;
}

// The timer of a stopped display task has run out: whether to wait another LCD_HOLD_MS. The calculator has had
// ranT2 of its own time since the timer was set, and the timer has been set again rearms times.
static inline int LcdHoldRearm(unsigned ranT2, int rearms)
{
    return ranT2 < LCD_HOLD_T2 && rearms < LCD_HOLD_MAX_TICKS / 6;
}

#endif
