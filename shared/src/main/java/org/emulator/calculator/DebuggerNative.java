// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License along
// with this program; if not, write to the Free Software Foundation, Inc.,
// 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.

package org.emulator.calculator;

/** Native side of the Saturn debugger and disassembler (android-debugger.c). Call on the main thread. */
public final class DebuggerNative {

    static {
        System.loadLibrary(Family.libraryName());
    }

    // Register array indices. Keep in sync with android-debugger.c.
    public static final int REG_PC = 0;
    public static final int REG_D0 = 1;
    public static final int REG_D1 = 2;
    public static final int REG_RSTKP = 3;
    public static final int REG_RSTK = 4;           // 8 entries, physical slots
    public static final int REG_A = 12;              // 16 nibbles each, index 0 = least significant
    public static final int REG_B = 28;
    public static final int REG_C = 44;
    public static final int REG_D = 60;
    public static final int REG_R0 = 76;
    public static final int REG_R1 = 92;
    public static final int REG_R2 = 108;
    public static final int REG_R3 = 124;
    public static final int REG_R4 = 140;
    public static final int REG_ST = 156;            // 4 nibbles
    public static final int REG_HST = 160;
    public static final int REG_P = 161;
    public static final int REG_OUT = 162;
    public static final int REG_IN = 163;
    public static final int REG_CARRY = 164;
    public static final int REG_SOFTINT = 165;
    public static final int REG_SHUTDN = 166;
    public static final int REG_INTE = 167;
    public static final int REG_INTK = 168;
    public static final int REG_INTD = 169;
    public static final int REG_MODE_DEC = 170;
    public static final int REG_CYCLES_LO = 171;
    public static final int REG_CYCLES_HI = 172;
    public static final int REG_STATE = 173;
    public static final int REG_STOPPED = 174;
    public static final int REG_STOP_REASON = 175;
    public static final int REG_CHANGED = 176;
    public static final int REG_STOP_SEQ = 177;
    public static final int REG_BANK_FF = 178;       // -1 when the model has no bank switcher
    public static final int REGS_COUNT = 179;

    public static final int STOP_REASON_CODE = 1;    // enabled code breakpoint at PC
    public static final int STOP_REASON_RPL = 2;     // RPL breakpoint

    // REG_CHANGED bits.
    public static final int CHG_A = 1 << 0;
    public static final int CHG_B = 1 << 1;
    public static final int CHG_C = 1 << 2;
    public static final int CHG_D = 1 << 3;
    public static final int CHG_R0 = 1 << 4;
    public static final int CHG_R1 = 1 << 5;
    public static final int CHG_R2 = 1 << 6;
    public static final int CHG_R3 = 1 << 7;
    public static final int CHG_R4 = 1 << 8;
    public static final int CHG_PC = 1 << 9;
    public static final int CHG_D0 = 1 << 10;
    public static final int CHG_D1 = 1 << 11;
    public static final int CHG_P = 1 << 12;
    public static final int CHG_ST = 1 << 13;
    public static final int CHG_HST = 1 << 14;
    public static final int CHG_OUT = 1 << 15;
    public static final int CHG_IN = 1 << 16;
    public static final int CHG_CY = 1 << 17;
    public static final int CHG_MODE = 1 << 18;
    public static final int CHG_INTE = 1 << 19;
    public static final int CHG_INTK = 1 << 20;
    public static final int CHG_RSTK = 1 << 21;
    public static final int CHG_BANK = 1 << 22;

    // Editable registers.
    public static final int SET_PC = 0;
    public static final int SET_D0 = 1;
    public static final int SET_D1 = 2;
    public static final int SET_P = 3;

    // Breakpoint types (core/debugger.h).
    public static final int BP_EXEC = 0x01;
    public static final int BP_READ = 0x02;
    public static final int BP_WRITE = 0x04;
    public static final int BP_ACCESS = BP_READ | BP_WRITE;
    public static final int BP_RPL = 0x08;

    /** Opens a session; with startPaused the CPU stops before its next instruction. Re-attaches to an open session. */
    public static native boolean dbgOpen(boolean startPaused);

    /** Ends the session; the CPU no longer checks breakpoints and a stopped CPU continues. */
    public static native void dbgClose();

    public static native boolean dbgIsActive();

    /** True while the CPU is parked inside the core's Debugger() and can be inspected. */
    public static native boolean dbgIsStopped();

    /** Waits up to timeoutMs for the next stop. */
    public static native boolean dbgWaitForStop(int timeoutMs);

    /** F11: stop before the next instruction. */
    public static native boolean dbgBreak();

    /** F5: run. Requires a stopped CPU. */
    public static native boolean dbgRun();

    /** F7: step into. Requires a stopped CPU. */
    public static native boolean dbgStepInto();

    /** F8: step over a GOSUB, GOSUBL or GOSBVL. Requires a stopped CPU. */
    public static native boolean dbgStepOver();

    /** F9: step out of the current subroutine. Requires a stopped CPU. */
    public static native boolean dbgStepOut();

    /** F6: run until PC reaches addr. Requires a stopped CPU. */
    public static native boolean dbgRunTo(int addr);

    /** The register block (REGS_COUNT ints), or null when there is no CPU to inspect. */
    public static native int[] dbgGetRegs();

    /** Sets PC, D0, D1 or P (SET_*). Requires a stopped CPU. */
    public static native boolean dbgSetReg(int regId, int value);

    /** count lines of disassembly from startAddr, each "AAAAA\\t mnemonic". */
    public static native String[] dbgDisassemble(int startAddr, int count, boolean classSyntax);

    /** Breakpoints as {enabled, type, address} triples. */
    public static native int[] dbgGetBreakpoints();

    /** Adds or re-enables a breakpoint; returns its index or -1. */
    public static native int dbgAddBreakpoint(int type, int addr);

    /** Toggles a code breakpoint at addr; returns True when one is present afterwards. */
    public static native boolean dbgToggleCodeBreakpoint(int addr);

    public static native boolean dbgSetBreakpointEnabled(int index, boolean enabled);

    public static native boolean dbgRemoveBreakpoint(int index);

    public static native void dbgClearBreakpoints();

    public static native boolean dbgSupportsRpl();

    public static native boolean dbgGetRplBreak();

    /** Stop when the calculator enters an RPL object. */
    public static native void dbgSetRplBreak(boolean enabled);

    /** Memory mappings as "id:name:size-in-nibbles:available". */
    public static native String[] dbgGetMemMaps();

    public static native int dbgGetMemMap();

    public static native boolean dbgSetMemMap(int mapId);

    /** nibbles (1..1024) at addr through the current mapping, as hex text. */
    public static native String dbgReadMem(int addr, int nibbles);

    /** Writes hex nibbles through the MMU; returns the count, or -1 when refused. */
    public static native int dbgWriteMem(int addr, String hexNibbles);

    private DebuggerNative() {
    }
}
