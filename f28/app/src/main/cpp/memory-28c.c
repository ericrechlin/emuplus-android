// SPDX-License-Identifier: GPL-2.0-or-later
// A new or reset HP-28C with 64 KB has both of its 32 KB modules on the first half of the external RAM until the core maps
// the memory again, and the core does that whenever the calculator goes on after a pause. The first module is then on
// the second half, which is empty, and the stack and the memory are gone.
// The app pauses the calculator through these two functions only. Before it goes on, or is saved, the second half gets
// what the module had: every address reads the same before and after the pause.
#include "pch.h"
#include "Emu28.h"
#include "calculator-pause.h"

UINT __real_SwitchToState(UINT state);
BOOL __real_WaitForSleepState(VOID);

static VOID KeepModules(VOID) {
    DWORD size = Chipset.Ext2Size;      // in nibbles
    if (!pbyRamExt || !size || Chipset.Ext1Size != size || !Chipset.Ext1Cfig || !Chipset.Ext2Cfig) return;
    UINT pages = size >> ADDR_BITS, first = Chipset.Ext1Base & ~(pages - 1);
    if (first == (Chipset.Ext2Base & ~(pages - 1))) return;
    for (UINT i = first; i < first + pages && i < ARRAYSIZEOF(RMap); ++i)
        if (RMap[i] >= pbyRamExt && RMap[i] < pbyRamExt + size) {
            memcpy(pbyRamExt + size, pbyRamExt, size);
            return;
        }
}

UINT __wrap_SwitchToState(UINT state) {
    UINT before = __real_SwitchToState(state);
    if (before == SM_RUN && (state == SM_INVALID || state == SM_SLEEP)) KeepModules();
    return before;
}

BOOL __wrap_WaitForSleepState(VOID) {
    BOOL busy = CalculatorWorks() || __real_WaitForSleepState();
    if (!busy) KeepModules();
    return busy;
}
