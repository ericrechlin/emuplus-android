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

/** Native side of the Stack and Registers text (android-registers.c, Emu42+ only). Call on the main thread. */
public final class RegistersNative {

    static {
        System.loadLibrary(Family.libraryName());
    }

    private RegistersNative() {
    }

    /** The stack and registers of the open calculator, lines separated by CR LF; null while it cannot be read. */
    public static native String text();

    /** Edit Mode: whether the stack level or register called label holds a number that can be changed now. */
    public static native boolean canWrite(boolean stack, String label);

    /** Edit Mode: writes a value; null when it is written, else why not (the calculator may be busy). */
    public static native String write(boolean stack, String label, String value);
}
