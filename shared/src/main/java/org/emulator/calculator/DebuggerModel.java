// Pure text and data helpers for the Saturn debugger panel. No Android widget
// imports, so the JVM unit tests cover them directly.
//
// This program is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by the
// Free Software Foundation; either version 2 of the License, or (at your
// option) any later version.

package org.emulator.calculator;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;

public final class DebuggerModel {

    public static final int SATURN_ADDR_MASK = 0xFFFFF;

    // HST bits (core/types.h).
    public static final int HST_XM = 1;
    public static final int HST_SB = 2;
    public static final int HST_SR = 4;
    public static final int HST_MP = 8;

    /** One register field of the formatted block, to be highlighted when it changed. */
    public static final class Span {
        public final int start;
        public final int end;

        Span(int start, int end) {
            this.start = start;
            this.end = end;
        }
    }

    public static final class RegisterText {
        public final String text;
        public final List<Span> changed;

        RegisterText(String text, List<Span> changed) {
            this.text = text;
            this.changed = changed;
        }
    }

    public static final class CodeLine {
        public final int addr;
        public final String mnemonic;

        CodeLine(int addr, String mnemonic) {
            this.addr = addr;
            this.mnemonic = mnemonic;
        }
    }

    public static final class Breakpoint {
        public final int index;
        public final boolean enabled;
        public final int type;
        public final int addr;

        Breakpoint(int index, boolean enabled, int type, int addr) {
            this.index = index;
            this.enabled = enabled;
            this.type = type;
            this.addr = addr;
        }

        public String label() {
            return String.format(Locale.US, "%-5s %05X", typeName(type), addr);
        }
    }

    public static final class MemoryMap {
        public final int id;
        public final String name;
        public final int sizeNibbles;

        MemoryMap(int id, String name, int sizeNibbles) {
            this.id = id;
            this.name = name;
            this.sizeNibbles = sizeNibbles;
        }

        /** Address mask of the mapping: 20 bits for the CPU view, size - 1 for a module. */
        public int mask() {
            return sizeNibbles - 1;
        }

        public String sizeLabel() {
            if (sizeNibbles <= 0) return "";
            if (sizeNibbles >= 2048 && (sizeNibbles & 2047) == 0)
                return String.format(Locale.US, "%d KB", sizeNibbles / 2048);
            return String.format(Locale.US, "%d bytes", sizeNibbles / 2);
        }

        @Override
        public String toString() {
            return name;
        }
    }

    private static final char[] HEX = "0123456789ABCDEF".toCharArray();

    private DebuggerModel() {
    }

    /** 1 to 5 hex digits within the 20-bit address space, or -1. */
    public static int parseAddress(String value) {
        return parseHex(value, 5, SATURN_ADDR_MASK);
    }

    /** 1 to maxDigits hex digits not above maxValue, or -1. */
    public static int parseHex(String value, int maxDigits, int maxValue) {
        if (value == null) return -1;
        int length = value.length();
        if (length < 1 || length > maxDigits) return -1;
        long acc = 0;
        for (int i = 0; i < length; i++) {
            int digit = Character.digit(value.charAt(i), 16);
            if (digit < 0 || value.charAt(i) > 0x7F) return -1;
            acc = (acc << 4) | digit;
        }
        return acc > maxValue ? -1 : (int) acc;
    }

    /** True for 1 to 1024 ASCII hex digits. */
    public static boolean isHexNibbles(String value) {
        if (value == null || value.isEmpty() || value.length() > 1024) return false;
        for (int i = 0; i < value.length(); i++) {
            char c = value.charAt(i);
            if (c > 0x7F || Character.digit(c, 16) < 0) return false;
        }
        return true;
    }

    public static String hex(int value, int width) {
        return String.format(Locale.US, "%0" + width + "X", value);
    }

    /** Nibble array MSB first, as the Windows debugger's RegToStr. */
    public static String nibbles(int[] regs, int base, int count) {
        char[] out = new char[count];
        for (int i = 0; i < count; i++) out[i] = HEX[regs[base + count - 1 - i] & 0xF];
        return new String(out);
    }

    public static String typeName(int type) {
        switch (type) {
            case DebuggerNative.BP_EXEC: return "Code";
            case DebuggerNative.BP_READ: return "Read";
            case DebuggerNative.BP_WRITE: return "Write";
            case DebuggerNative.BP_ACCESS: return "Access";
            case DebuggerNative.BP_RPL: return "RPL";
            default: return "Mixed";
        }
    }

    /** Parses one "AAAAA\tmnemonic" line from DebuggerNative.dbgDisassemble. */
    public static CodeLine codeLine(String raw) {
        if (raw == null || raw.length() < 7 || raw.charAt(5) != '\t') return null;
        int addr = parseAddress(raw.substring(0, 5));
        if (addr < 0) return null;
        return new CodeLine(addr, raw.substring(6));
    }

    /** Parses the {enabled, type, address} triples of DebuggerNative.dbgGetBreakpoints. */
    public static List<Breakpoint> breakpoints(int[] raw) {
        List<Breakpoint> list = new ArrayList<>();
        if (raw != null) {
            for (int i = 0; i + 2 < raw.length; i += 3) {
                list.add(new Breakpoint(i / 3, raw[i] != 0, raw[i + 1], raw[i + 2] & SATURN_ADDR_MASK));
            }
        }
        return list;
    }

    /** Parses the "id:name:size:available" entries of DebuggerNative.dbgGetMemMaps; unavailable ones are dropped. */
    public static List<MemoryMap> memoryMaps(String[] raw) {
        List<MemoryMap> list = new ArrayList<>();
        if (raw == null) return list;
        for (String entry : raw) {
            if (entry == null) continue;
            String[] parts = entry.split(":", -1);
            if (parts.length != 4 || !"1".equals(parts[3])) continue;
            try {
                list.add(new MemoryMap(Integer.parseInt(parts[0]), parts[1], (int) Long.parseLong(parts[2])));
            } catch (NumberFormatException ignored) {
                // malformed entry: skip it
            }
        }
        return list;
    }

    private static String flag(int value) {
        return value != 0 ? "1" : "0";
    }

    private static String hstBits(int hst) {
        return "MP=" + ((hst & HST_MP) != 0 ? 1 : 0) + " SR=" + ((hst & HST_SR) != 0 ? 1 : 0)
                + " SB=" + ((hst & HST_SB) != 0 ? 1 : 0) + " XM=" + ((hst & HST_XM) != 0 ? 1 : 0);
    }

    private static final class Line {
        final int base;
        final StringBuilder text = new StringBuilder(48);
        final List<Span> spans;
        final int changed;

        Line(int base, List<Span> spans, int changed) {
            this.base = base;
            this.spans = spans;
            this.changed = changed;
        }

        Line field(String label, String value, int bit) {
            int start = base + text.length();
            text.append(label).append(value);
            if ((changed & bit) != 0) spans.add(new Span(start, base + text.length()));
            return this;
        }

        Line text(String label, String value) {
            text.append(label).append(value);
            return this;
        }

        Line gap() {
            text.append("  ");
            return this;
        }
    }

    private static long cycles(int[] r) {
        return ((long) r[DebuggerNative.REG_CYCLES_HI] << 32) | (r[DebuggerNative.REG_CYCLES_LO] & 0xFFFFFFFFL);
    }

    private static int stackSlot(int[] r, int position) {
        // position 0 is the top of the hardware return stack
        return r[DebuggerNative.REG_RSTK + ((r[DebuggerNative.REG_RSTKP] - 1 - position) & 7)] & SATURN_ADDR_MASK;
    }

    /**
     * The debugger's register block in the Windows order (A B C D R0-R4 D0 D1 P PC OUT IN ST
     * CY Mode MP SR SB XM, then interrupt state, bank and return stack). Nibbles print MSB
     * first. Every changed field is reported as a span over the returned text.
     */
    public static RegisterText registers(int[] r) {
        List<Span> spans = new ArrayList<>();
        if (r == null || r.length < DebuggerNative.REGS_COUNT) return new RegisterText("", spans);
        int changed = r[DebuggerNative.REG_CHANGED];
        StringBuilder out = new StringBuilder(640);

        String[] names = {"A", "B", "C", "D", "R0", "R1", "R2", "R3", "R4"};
        int[] bases = {DebuggerNative.REG_A, DebuggerNative.REG_B, DebuggerNative.REG_C, DebuggerNative.REG_D,
                DebuggerNative.REG_R0, DebuggerNative.REG_R1, DebuggerNative.REG_R2, DebuggerNative.REG_R3,
                DebuggerNative.REG_R4};
        int[] bits = {DebuggerNative.CHG_A, DebuggerNative.CHG_B, DebuggerNative.CHG_C, DebuggerNative.CHG_D,
                DebuggerNative.CHG_R0, DebuggerNative.CHG_R1, DebuggerNative.CHG_R2, DebuggerNative.CHG_R3,
                DebuggerNative.CHG_R4};
        for (int i = 0; i < names.length; i++) {
            out.append(new Line(out.length(), spans, changed)
                    .field(names[i] + "=", nibbles(r, bases[i], 16), bits[i]).text.append('\n'));
        }
        out.append(new Line(out.length(), spans, changed)
                .field("D0=", hex(r[DebuggerNative.REG_D0], 5), DebuggerNative.CHG_D0).gap()
                .field("D1=", hex(r[DebuggerNative.REG_D1], 5), DebuggerNative.CHG_D1).gap()
                .field("P=", hex(r[DebuggerNative.REG_P] & 0xF, 1), DebuggerNative.CHG_P).text.append('\n'));
        out.append(new Line(out.length(), spans, changed)
                .field("PC=", hex(r[DebuggerNative.REG_PC], 5), DebuggerNative.CHG_PC).gap()
                .field("OUT=", hex(r[DebuggerNative.REG_OUT] & 0xFFF, 3), DebuggerNative.CHG_OUT).gap()
                .field("IN=", hex(r[DebuggerNative.REG_IN] & 0xFFFF, 4), DebuggerNative.CHG_IN).text.append('\n'));
        out.append(new Line(out.length(), spans, changed)
                .field("ST=", nibbles(r, DebuggerNative.REG_ST, 4), DebuggerNative.CHG_ST).gap()
                .field("CY=", flag(r[DebuggerNative.REG_CARRY]), DebuggerNative.CHG_CY).gap()
                .field("Mode=", r[DebuggerNative.REG_MODE_DEC] != 0 ? "Dec" : "Hex", DebuggerNative.CHG_MODE).text.append('\n'));
        out.append(new Line(out.length(), spans, changed).field("", hstBits(r[DebuggerNative.REG_HST]), DebuggerNative.CHG_HST).text.append('\n'));

        out.append(new Line(out.length(), spans, changed)
                .field("Int=", flag(r[DebuggerNative.REG_INTE]), DebuggerNative.CHG_INTE).gap()
                .field("Key=", flag(r[DebuggerNative.REG_INTK]), DebuggerNative.CHG_INTK).gap()
                .text("Pend=", flag(r[DebuggerNative.REG_INTD])).gap()
                .text("SoftInt=", flag(r[DebuggerNative.REG_SOFTINT])).gap()
                .text("Shutdn=", flag(r[DebuggerNative.REG_SHUTDN])).text.append('\n'));
        if (r[DebuggerNative.REG_BANK_FF] >= 0) {
            out.append(new Line(out.length(), spans, changed)
                    .field("Bank=", hex(r[DebuggerNative.REG_BANK_FF] & 0x7F, 2), DebuggerNative.CHG_BANK).text.append('\n'));
        }

        int rstkStart = out.length();
        out.append("RSTK:");
        for (int i = 0; i < 4; i++) out.append(' ').append(i + 1).append(':').append(hex(stackSlot(r, i), 5));
        out.append("\n     ");
        for (int i = 4; i < 8; i++) out.append(' ').append(i + 1).append(':').append(hex(stackSlot(r, i), 5));
        if ((changed & DebuggerNative.CHG_RSTK) != 0) spans.add(new Span(rstkStart, out.length()));
        out.append('\n');

        out.append("Cycles=").append(cycles(r)).append('\n');
        return new RegisterText(out.toString(), spans);
    }

    /** Two lines with the fields a stepping user watches most, for the header of the code pane. */
    public static String summary(int[] r) {
        if (r == null || r.length < DebuggerNative.REGS_COUNT) return "";
        return "PC=" + hex(r[DebuggerNative.REG_PC], 5) + "  D0=" + hex(r[DebuggerNative.REG_D0], 5)
                + "  D1=" + hex(r[DebuggerNative.REG_D1], 5) + "  P=" + hex(r[DebuggerNative.REG_P] & 0xF, 1)
                + "\nA=" + nibbles(r, DebuggerNative.REG_A, 16) + "  CY=" + flag(r[DebuggerNative.REG_CARRY])
                + "  " + (r[DebuggerNative.REG_MODE_DEC] != 0 ? "Dec" : "Hex");
    }

    /**
     * 16 nibbles per row: address, two groups of 8, then the characters of the
     * byte pairs (low nibble first, as Saturn text is stored).
     */
    public static String memory(int startAddr, int mask, String hexNibbles) {
        if (hexNibbles == null || hexNibbles.isEmpty()) return "";
        int rowMask = mask > 0 ? mask : SATURN_ADDR_MASK;
        StringBuilder out = new StringBuilder(hexNibbles.length() * 4);
        for (int offset = 0; offset < hexNibbles.length(); offset += 16) {
            if (offset > 0) out.append('\n');
            out.append(hex((startAddr + offset) & rowMask, 5)).append("  ");
            int end = Math.min(offset + 16, hexNibbles.length());
            for (int i = offset; i < end; i++) {
                if (i == offset + 8) out.append(' ');
                out.append(hexNibbles.charAt(i));
            }
            for (int i = end; i < offset + 16; i++) {
                if (i == offset + 8) out.append(' ');
                out.append(' ');
            }
            out.append("  ");
            for (int i = offset; i + 1 < end; i += 2) {
                int low = Character.digit(hexNibbles.charAt(i), 16);
                int high = Character.digit(hexNibbles.charAt(i + 1), 16);
                int ch = (high << 4) | low;
                out.append(ch >= 0x20 && ch <= 0x7E ? (char) ch : '.');
            }
        }
        return out.toString();
    }
}
