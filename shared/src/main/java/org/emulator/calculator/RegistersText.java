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

    /** The stack levels, then the registers, and the notes, as the Windows window splits the core's text. */
    static final class Parsed {
        /** label and value of the stack rows, top level first (T, Z, Y, X, LAST X as the model has them). */
        final java.util.List<String[]> stack = new java.util.ArrayList<>();
        /** label and value of the register list. */
        final java.util.List<String[]> registers = new java.util.ArrayList<>();
        /** lines that are no "label:  value" pair, joined with a space. */
        String note = "";
    }

    private static final String[] LEVELS = {"T", "Z", "Y", "X", "LAST X"};

    /** Splits the text of the core (after lines()) as the Windows window does: the first block of label/value pairs
     *  that are stack levels is the stack, the rest of the pairs are the registers, other lines are notes. */
    static Parsed parse(String text) {
        Parsed parsed = new Parsed();
        if (text == null) return parsed;
        StringBuilder note = new StringBuilder();
        boolean first = true, stackBlock = true;
        for (String line : text.split("\n", -1)) {
            if (line.isEmpty()) {
                if (!first) stackBlock = false;
                continue;
            }
            int s = line.indexOf(":  ");
            if (s < 0) {
                if (note.length() > 0) note.append(' ');
                note.append(line);
                continue;
            }
            first = false;
            String label = line.substring(0, s);
            String value = line.substring(s + 3).replaceFirst("^ +", "");
            boolean level = false;
            if (stackBlock) for (String l : LEVELS) if (l.equals(label)) level = true;
            (level ? parsed.stack : parsed.registers).add(new String[]{label, value});
        }
        parsed.note = note.toString();
        return parsed;
    }

    /** What Copy to Clipboard puts on the clipboard: "label: value" per line, the notes as they are. */
    static String copyText(String text) {
        Parsed p = parse(text);
        StringBuilder out = new StringBuilder();
        for (String[] r : p.stack) out.append(r[0]).append(": ").append(r[1]).append('\n');
        for (String[] r : p.registers) out.append(r[0]).append(": ").append(r[1]).append('\n');
        if (!p.note.isEmpty()) out.append(p.note).append('\n');
        return out.toString();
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
