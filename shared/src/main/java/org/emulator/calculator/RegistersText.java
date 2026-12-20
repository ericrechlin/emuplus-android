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

/** The Stack and Registers text of the core as the Android screen shows it. */
final class RegistersText {

    private RegistersText() {
    }

    /** The core separates lines with CR LF; the screen wants plain line feeds, no blank end and no calculator name on top. */
    static String lines(String text) {
        if (text == null) return null;
        String plain = text.replace("\r\n", "\n").replace('\r', '\n');
        int end = plain.length();
        while (end > 0 && plain.charAt(end - 1) == '\n') end--;
        plain = plain.substring(0, end);
        // the core starts with the name of the calculator and a blank line; the screen already is that calculator's
        int blank = plain.indexOf("\n\n");
        if (blank > 0 && plain.indexOf('\n') == blank) plain = plain.substring(blank + 2);
        return plain;
    }
}
