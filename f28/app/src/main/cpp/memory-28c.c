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

// Emu+ 1.0 did not do that. A file it saved then has the second module empty although the calculator uses it, and what
// belongs there in the first one as well. This only recognizes such a file: the app keeps a copy of it as it is.
BOOL MemoryWasLost(VOID) {
    DWORD size = 0x10000, end = 0;      // a module of 32 KB in nibbles
    if (Chipset.type != 'P' || !pbyRamExt || !Chipset.RamCfigS || Chipset.RamBaseS != 0x13C
            || !Chipset.Ext1Cfig || Chipset.Ext1Base != 0x140 || Chipset.Ext1Size != size
            || !Chipset.Ext2Cfig || Chipset.Ext2Base != 0x180 || Chipset.Ext2Size != size) return FALSE;
    for (int i = 5; i-- > 0;) end = end << 4 | (Chipset.RamS[0x5F + i] & 0xF);     // the end of the used memory, at #4F05F
    if (end <= 0x50000 || end > 0x60000) return FALSE;
    for (DWORD i = 0; i < size; ++i) if (pbyRamExt[size + i]) return FALSE;
    end -= 0x50000;
    for (DWORD i = end < 4 ? 0 : end - 4; i < end; ++i) if (pbyRamExt[i]) return TRUE;
    return FALSE;
}
