package org.emulator.calculator;

import java.util.HashMap;
import java.util.Map;

/**
 * Maps characters coming from the Android soft keyboard (or any text source)
 * to Windows virtual-key codes understood by the emulator core through the
 * KML KeyMap, the way a US Windows keyboard would produce them.
 *
 * Pure Java (no Android types) so it is unit-testable on the JVM.
 * Returned VK constants are Win32 values (0x08..0xDD), NOT KeyEvent codes.
 */
public final class VirtualKeyMapper {

    public static final int VK_SHIFT = 0x10;

    /** Resolution result: virtual-key code and whether Shift must be held. */
    public static final class MappedKey {
        public final int vk;
        public final boolean shift;
        MappedKey(int vk, boolean shift) {
            this.vk = vk;
            this.shift = shift;
        }
    }

    private static final Map<Character, Integer> DIRECT_CHARS = new HashMap<>();
    private static final Map<Character, MappedKey> SHIFTED_CHARS = new HashMap<>();

    static {
        // Numpad/operator VKs used by the KML scripts
        DIRECT_CHARS.put('+', 0x6B);    // VK_ADD
        DIRECT_CHARS.put('-', 0x6D);    // VK_SUBTRACT
        DIRECT_CHARS.put('*', 0x6A);    // VK_MULTIPLY
        DIRECT_CHARS.put('/', 0x6F);    // VK_DIVIDE
        DIRECT_CHARS.put('=', 0xBB);    // VK_OEM_PLUS
        DIRECT_CHARS.put('.', 0xBE);    // VK_OEM_PERIOD
        DIRECT_CHARS.put(',', 0xBC);    // VK_OEM_COMMA
        DIRECT_CHARS.put(';', 0xBA);    // VK_OEM_1
        DIRECT_CHARS.put('\'', 0xDE);   // VK_OEM_7
        DIRECT_CHARS.put('\\', 0xDC);   // VK_OEM_5
        DIRECT_CHARS.put('[', 0xDB);    // VK_OEM_4
        DIRECT_CHARS.put(']', 0xDD);    // VK_OEM_6
        DIRECT_CHARS.put('`', 0xC0);    // VK_OEM_3

        // Shifted symbols exactly as a US layout produces them
        SHIFTED_CHARS.put('!', new MappedKey(0x31, true));   // shift 1
        SHIFTED_CHARS.put('@', new MappedKey(0x32, true));   // shift 2
        SHIFTED_CHARS.put('#', new MappedKey(0x33, true));   // shift 3
        SHIFTED_CHARS.put('$', new MappedKey(0x34, true));   // shift 4
        SHIFTED_CHARS.put('%', new MappedKey(0x35, true));   // shift 5
        SHIFTED_CHARS.put('^', new MappedKey(0x36, true));   // shift 6
        SHIFTED_CHARS.put('&', new MappedKey(0x37, true));   // shift 7
        SHIFTED_CHARS.put('(', new MappedKey(0x39, true));   // shift 9
        SHIFTED_CHARS.put(')', new MappedKey(0x30, true));   // shift 0
        SHIFTED_CHARS.put('_', new MappedKey(0x6D, true));   // shift VK_SUBTRACT
        SHIFTED_CHARS.put(':', new MappedKey(0xBA, true));   // shift VK_OEM_1
        SHIFTED_CHARS.put('"', new MappedKey(0xDE, true));   // shift VK_OEM_7
        SHIFTED_CHARS.put('?', new MappedKey(0xBF, true));   // shift VK_OEM_2 (KML question mark)
        SHIFTED_CHARS.put('<', new MappedKey(0xBC, true));   // shift VK_OEM_COMMA
        SHIFTED_CHARS.put('>', new MappedKey(0xBE, true));   // shift VK_OEM_PERIOD
        SHIFTED_CHARS.put('|', new MappedKey(0xDC, true));   // shift VK_OEM_5
        SHIFTED_CHARS.put('{', new MappedKey(0xDB, true));   // shift VK_OEM_4
        SHIFTED_CHARS.put('}', new MappedKey(0xDD, true));   // shift VK_OEM_6
        SHIFTED_CHARS.put('~', new MappedKey(0xC0, true));   // shift VK_OEM_3
    }

    private VirtualKeyMapper() {
    }

    /**
     * Resolve a character to a Windows VK (optionally with Shift), or null when
     * the character has no usable mapping.
     */
    public static MappedKey resolve(char c) {
        Integer vk = DIRECT_CHARS.get(c);
        if (vk != null)
            return new MappedKey(vk, false);

        MappedKey shifted = SHIFTED_CHARS.get(c);
        if (shifted != null)
            return shifted;

        char upper = Character.toUpperCase(c);
        if (upper >= 'A' && upper <= 'Z')
            // an already uppercase letter needs Shift, lowercase does not
            return new MappedKey(0x41 + (upper - 'A'), upper == c);
        if (c >= '0' && c <= '9')
            return new MappedKey(0x30 + (c - '0'), false);
        if (c == ' ')
            return new MappedKey(0x20, false);
        if (c == '\n' || c == '\r')
            return new MappedKey(0x0D, false);

        return null;
    }

    /**
     * Backwards-compatible single VK lookup (0 when unknown); used where the
     * caller cannot send Shift state.
     */
    public static int windowsKeycodeForChar(char c) {
        MappedKey key = resolve(c);
        return key != null ? key.vk : 0;
    }
}
