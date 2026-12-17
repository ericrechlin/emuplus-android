package org.emulator.calculator;

import static org.junit.Assert.assertEquals;

import android.view.KeyEvent;

import org.junit.Test;

public class DosKeyMapperTest {
    @Test
    public void keysAndCharactersFollowTheDosKeyboardCodes() {
        assertEquals(128, DosKeyMapper.map(KeyEvent.KEYCODE_F1, 0));
        assertEquals(139, DosKeyMapper.map(KeyEvent.KEYCODE_F12, 0));
        assertEquals(144, DosKeyMapper.map(KeyEvent.KEYCODE_DPAD_LEFT, 0));
        assertEquals(147, DosKeyMapper.map(KeyEvent.KEYCODE_DPAD_DOWN, 0));
        assertEquals(153, DosKeyMapper.map(KeyEvent.KEYCODE_FORWARD_DEL, 0));
        assertEquals('\b', DosKeyMapper.map(KeyEvent.KEYCODE_DEL, 0));
        assertEquals('\r', DosKeyMapper.map(KeyEvent.KEYCODE_ENTER, '\n'));
        assertEquals(27, DosKeyMapper.map(KeyEvent.KEYCODE_ESCAPE, 0));
        assertEquals('A', DosKeyMapper.map(KeyEvent.KEYCODE_A, 'A'));
        assertEquals(0, DosKeyMapper.map(KeyEvent.KEYCODE_A, 0x00E9));      // ASCII only
        assertEquals(0, DosKeyMapper.map(KeyEvent.KEYCODE_SHIFT_LEFT, 0));
        assertEquals('\r', DosKeyMapper.mapChar('\n'));                    // the soft keyboard
        assertEquals('x', DosKeyMapper.mapChar('x'));
        assertEquals(0, DosKeyMapper.mapChar('é'));
    }
}
