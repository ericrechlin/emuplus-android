// Emu42+ for Android: a display that blanks for a moment is not shown blank.
//
// The 10B stops its display task and starts it again around keys, and the 10B, 14B and 17B write the
// display in two steps: the ROM clears every dot, and a moment later writes the new ones. The LCD timer
// can compose the picture between the two steps, and the screen flashed blank for a frame at each key.
// A display with no dot on is therefore taken only when it is still blank after 400 ms of the calculator's own
// time (the 25th tick after the first blank one when it runs at its speed): the 10B was seen to take
// 64 ms as a rule, and longer than 200 ms 4 times in 697, 306 ms at most: 200 ms showed those four blank.
// The time before the first blank one does not count: the 10B often stopped its display task a quarter of a second
// before, and the display still showed something then. The time is the calculator's, not the clock's: a phone that
// holds the emulator thread up between the two steps for a second (a busy phone) would otherwise show the blank.
// A calculator that hardly runs gives the display up after 120 ticks. When the display task stops, no tick
// follows: a timer takes the display after that time unless the display has shown something since. The timer is for
// that one blank only: when it runs out during the next one, it must not end the hold of that.
// The 10B often leaves an annunciator on while its number is cleared and written: that is held like a blank one.
#ifndef LCD_HOLD_H
#define LCD_HOLD_H

#define LCD_HOLD_T2 6554                   // 400 ms of the calculator's time, in frames of its 16384 Hz timer
#define LCD_HOLD_MAX_TICKS 120             // ticks (about 2 s) after which a calculator that hardly runs gives up
#define LCD_HOLD_MS 100                    // how often the timer of a display task that stopped asks: no tick follows
#define LCD_HOLD_T2_PER_TICK 273           // the calculator's time between two ticks at its own speed

#define LCD_HOLD_NUMBER_SEGMENTS 9         // 10B: the first nine kinds of segments make the digits, the others are annunciators

// Whether a display of the 10B shows no number: segments has the digits in which each kind of segment is on.
static inline int LcdHoldNoNumber(const unsigned short *segments)
{
    for (int i = 0; i < LCD_HOLD_NUMBER_SEGMENTS; ++i) if (segments[i]) return 0;
    return 1;
}

typedef struct {
    unsigned t2;                           // time of the calculator the new display has been blank, while the shown one was not
    int ticks;                             // ticks it has been blank
    unsigned serial;                       // counts the blanks: the timer of an earlier one is told apart
} LcdHold;

// The display shows something, or has not changed: whatever was held is over, and so is its timer.
static inline void LcdHoldDrop(LcdHold *hold)
{
    hold->t2 = 0;
    hold->ticks = 0;
    hold->serial++;
}

// Sets the timer for the blank that is held now. The number returned goes with it.
static inline unsigned LcdHoldArm(LcdHold *hold) { return ++hold->serial; }
// The timer with this number has run out: whether the blank it was set for is still held.
static inline int LcdHoldDue(const LcdHold *hold, unsigned serial) { return hold->serial == serial; }

// Whether the display just composed replaces the shown one.
//   nextBlank  no dot and no indicator is on in the new display (10B: no number)
//   shownBlank the same of the display on the screen
//   release    the display task stopped: no further tick will come
//   ranT2      the calculator's time since the last tick, in frames of its 16384 Hz timer
static inline int LcdHoldTake(LcdHold *hold, int nextBlank, int shownBlank, int release, unsigned ranT2)
{
    if (!nextBlank || shownBlank || release) {
        LcdHoldDrop(hold);
        return 1;
    }
    if (hold->ticks) hold->t2 += ranT2;
    if (++hold->ticks < LCD_HOLD_MAX_TICKS && hold->t2 < LCD_HOLD_T2) return 0;
    LcdHoldDrop(hold);
    return 1;
}

// The timer of a stopped display task has run out: whether to wait another LCD_HOLD_MS. The calculator has had
// ranT2 of its own time since the timer was set, and the timer has been set again rearms times.
static inline int LcdHoldRearm(unsigned ranT2, int rearms)
{
    return ranT2 < LCD_HOLD_T2 && rearms < LCD_HOLD_MAX_TICKS / 6;
}

#endif
