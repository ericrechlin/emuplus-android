// SPDX-License-Identifier: GPL-2.0-or-later
// The app stops the calculator for a moment to save it or to turn its picture. The core sets the calculator's clock
// each time it goes on, and a save has the calculator as it stood. So the app chooses the moment:
// - It waits a little until the calculator sleeps, and does not cut into an operation such as Paste or a look at the clock.
// - When the calculator works for longer, a program for example, or counts down a WAIT (HP-71B), its clock is left as it
//   is. The next pause at rest sets it. So it is with one that is opened in the middle of its work.
// - The processor can go to sleep just while it is told to stop. It would then wait for a key, and the app with it.
// The linker puts the functions __wrap_X in front of X (CMakeLists.txt).
#include "core/pch.h"
#include "emu.h"
#include "core/debugger.h"
#include "core/io.h"
#include "win32-layer.h"
#include "calculator-pause.h"

#define REST_WAIT 300                       // ms, the app stands still meanwhile

DWORD __real_WaitForSingleObject(HANDLE handle, DWORD milliseconds);
BOOL __real_WaitForSleepState(VOID);
#if EMUXX == 48
#define SET_CLOCK(prefix) prefix##SetHP48Time
#else
#define SET_CLOCK(prefix) prefix##SetHPTime
#endif
VOID SET_CLOCK(__real_)(VOID);
#if EMUXX == 71
extern BOOL CursorBlinks(VOID);
#endif
#if EMUXX != 71
extern VOID KeyboardFinish(VOID);
#endif

static int asleep;                          // the processor waits in SHUTDN
static int runsOn;                          // it was woken without a reason to: it works, but still counts as asleep
static int clockStays;                      // the next time it goes on

#define GET(flag)       __atomic_load_n(&(flag), __ATOMIC_SEQ_CST)
#define SET(flag, on)   __atomic_store_n(&(flag), (on), __ATOMIC_SEQ_CST)

// Only the processor's thread waits for this event, while it runs only in SHUTDN.
DWORD __wrap_WaitForSingleObject(HANDLE handle, DWORD milliseconds) {
    if (handle != hEventShutdn || nState != SM_RUN) return __real_WaitForSingleObject(handle, milliseconds);
    SET(runsOn, FALSE);
    SET(asleep, TRUE);
    // Its timer ran out while it was stopped, or it is told to stop now: nobody would wake it again. The short wait
    // is for an order that is given at this very moment.
    DWORD result = WAIT_TIMEOUT;
    if (Chipset.bShutdnWake || nNextState != SM_RUN) {
        __real_WaitForSingleObject(handle, 0);
        result = WAIT_OBJECT_0;
    } else if (milliseconds == INFINITE) {
        result = __real_WaitForSingleObject(handle, 100);
        if (result == WAIT_TIMEOUT && nNextState != SM_RUN) result = WAIT_OBJECT_0;
    }
    if (result == WAIT_TIMEOUT) result = __real_WaitForSingleObject(handle, milliseconds);
    SET(runsOn, nNextState == SM_RUN && Chipset.Shutdn && !Chipset.bShutdnWake);
    SET(asleep, FALSE);
    return result;
}

static BOOL WaitForRest(DWORD limit) {
    DWORD start = timeGetTime();
    while (!GET(asleep) || !Chipset.Shutdn || Chipset.SoftInt || Chipset.bShutdnWake) {
        if (timeGetTime() - start >= limit) return FALSE;
        Sleep(1);
    }
    return TRUE;
}

VOID WaitForShutdown(VOID) {
    for (DWORD start = timeGetTime(); !Chipset.Shutdn && timeGetTime() - start < 3000; ) Sleep(1);
}

BOOL CalculatorSleeps(VOID) {
    return GET(asleep) && Chipset.Shutdn;
}

// Paste, Copy and the like. The core looks only at the flag that the processor sleeps, see runsOn.
BOOL CalculatorWorks(VOID) {
    return nState == SM_RUN && nDbgState == DBG_OFF && !WaitForRest(1500);
}

#if EMUXX != 28                             // there in memory-28c.c
BOOL __wrap_WaitForSleepState(VOID) {
    return CalculatorWorks() || __real_WaitForSleepState();
}
#endif

static BOOL AtRest(VOID) {
#if EMUXX == 71
    // WAIT sleeps too, and the clock holds its end
    if ((Chipset.dd[MASTER].IORam[DD1CTL & 0xFF] & DON) && !CursorBlinks()) return FALSE;
#endif
    return Chipset.Shutdn;
}

VOID CalculatorOpened(VOID) {
    SET(clockStays, !AtRest());
}

UINT PauseCalculator(VOID) {
#if EMUXX != 71
    if (nState == SM_RUN) KeyboardFinish(); // the keys that wait first, as SwitchToState() does it
#endif
    if (nState == SM_RUN && nDbgState == DBG_OFF) WaitForRest(REST_WAIT);
    UINT before = SwitchToState(SM_INVALID);
    if (before != SM_RUN) return before;
    // A saved calculator that works must not say that it sleeps: it would stay in the middle of its work.
    if (GET(runsOn) || Chipset.bShutdnWake) Chipset.Shutdn = Chipset.bShutdnWake = FALSE;
    SET(runsOn, FALSE);
    SET(clockStays, !AtRest());
    return before;
}

VOID ResumeCalculator(UINT before) {
    SwitchToState(before);
}

VOID SET_CLOCK(__wrap_)(VOID) {
    if (__atomic_exchange_n(&clockStays, FALSE, __ATOMIC_SEQ_CST)) return;
#if EMUXX == 48
    // the HP 38G with 64 KB has its clock in the upper half of the memory; the core sets it in the lower one
    if (cCurrentRomType == '6' && Chipset.Port0Size == 64) {
        LPBYTE memory = Port0;
        Port0 += 0x10000;
        SET_CLOCK(__real_)();
        Port0 = memory;
        return;
    }
#endif
    SET_CLOCK(__real_)();
}
