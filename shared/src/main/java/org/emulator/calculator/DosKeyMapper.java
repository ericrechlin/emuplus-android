package org.emulator.calculator;

import android.view.KeyEvent;

/**
 * The keys of a PC keyboard in the codes of the Emu71/DOS keyboard of the Large Screen
 * (TERMINAL.H): the function keys, the cursor keys and the characters of the keyboard.
 * The native side turns a code into the key of the HP-71B, as the Windows program does.
 */
public final class DosKeyMapper {
    public static final int KEY_F1 = 128;
    public static final int KEY_LEFT = 144, KEY_RIGHT = 145, KEY_UP = 146, KEY_DOWN = 147,
            KEY_HOME = 148, KEY_END = 149, KEY_PAGE_UP = 150, KEY_PAGE_DOWN = 151,
            KEY_INSERT = 152, KEY_DELETE = 153;

    private DosKeyMapper() {}

    /**
     * @param keyCode the Android key code
     * @param unicode the character of the key as the keyboard types it (with Shift, without Ctrl and Alt), 0 for none
     * @return the code of the DOS keyboard, 0 when the key has none
     */
    public static int map(int keyCode, int unicode) {
        if (keyCode >= KeyEvent.KEYCODE_F1 && keyCode <= KeyEvent.KEYCODE_F12)
            return KEY_F1 + keyCode - KeyEvent.KEYCODE_F1;
        switch (keyCode) {
            case KeyEvent.KEYCODE_DEL: return '\b';
            case KeyEvent.KEYCODE_ENTER:
            case KeyEvent.KEYCODE_NUMPAD_ENTER: return '\r';
            case KeyEvent.KEYCODE_ESCAPE: return 27;
            case KeyEvent.KEYCODE_DPAD_LEFT: return KEY_LEFT;
            case KeyEvent.KEYCODE_DPAD_RIGHT: return KEY_RIGHT;
            case KeyEvent.KEYCODE_DPAD_UP: return KEY_UP;
            case KeyEvent.KEYCODE_DPAD_DOWN: return KEY_DOWN;
            case KeyEvent.KEYCODE_MOVE_HOME: return KEY_HOME;
            case KeyEvent.KEYCODE_MOVE_END: return KEY_END;
            case KeyEvent.KEYCODE_PAGE_UP: return KEY_PAGE_UP;
            case KeyEvent.KEYCODE_PAGE_DOWN: return KEY_PAGE_DOWN;
            case KeyEvent.KEYCODE_INSERT: return KEY_INSERT;
            case KeyEvent.KEYCODE_FORWARD_DEL: return KEY_DELETE;
            default: break;
        }
        return unicode > 0 && unicode < 128 ? unicode : 0;
    }

    /** The code a character typed on a soft keyboard has (a line feed is the Enter key). */
    public static int mapChar(char c) {
        if (c == '\n') return '\r';
        return c > 0 && c < 128 ? c : 0;
    }
}
