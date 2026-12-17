package org.emulator.calculator;

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertNull;

import org.junit.Test;

/**
 * The soft keyboard's characters map to the Windows VK code a US keyboard
 * sends (with Shift when it needs it), and an unmappable character to null,
 * not a wrong key. A sample of each kind of key, not every character.
 */
public class VirtualKeyMapperTest {
    private static final Object[][] KEYS = {
            // character, VK code, Shift
            {'a', 0x41, false}, {'Z', 0x5A, true}, {'0', 0x30, false}, {'9', 0x39, false},
            {'!', 0x31, true}, {')', 0x30, true},
            {'+', 0x6B, false}, {'-', 0x6D, false}, {'*', 0x6A, false}, {'/', 0x6F, false},   // the numpad
            {'_', 0x6D, true}, {'?', 0xBF, true}, {'=', 0xBB, false},
            {'.', 0xBE, false}, {'<', 0xBC, true}, {':', 0xBA, true}, {'"', 0xDE, true},
            {'\\', 0xDC, false}, {'}', 0xDD, true}, {'~', 0xC0, true},
            {' ', 0x20, false}, {'\n', 0x0D, false}, {'\r', 0x0D, false},
    };

    @Test
    public void charactersMapLikeAUsKeyboard() {
        for (Object[] k : KEYS) {
            String c = String.valueOf(k[0]);
            VirtualKeyMapper.MappedKey key = VirtualKeyMapper.resolve((Character) k[0]);
            assertNotNull(c, key);
            assertEquals(c, (int) (Integer) k[1], key.vk);
            assertEquals(c, k[2], key.shift);
        }
        // Unmappable characters give null, not a wrong key.
        assertNull(VirtualKeyMapper.resolve('é'));         // é
        assertNull(VirtualKeyMapper.resolve('中'));         // 中
        assertNull(VirtualKeyMapper.resolve('\0'));
        assertEquals(0, VirtualKeyMapper.windowsKeycodeForChar('é'));
    }
}
