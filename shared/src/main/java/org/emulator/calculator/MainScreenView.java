// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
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

import android.annotation.SuppressLint;
import android.app.Activity;
import android.content.Context;
import android.content.pm.ActivityInfo;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Rect;
import android.os.Build;
import android.text.InputType;
import android.util.DisplayMetrics;
import android.util.Log;
import android.util.SparseIntArray;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputMethodManager;

import androidx.core.view.ViewCompat;
import androidx.core.view.WindowCompat;
import androidx.core.view.WindowInsetsCompat;
import androidx.core.view.WindowInsetsControllerCompat;
// (duplicate InputConnection/InputMethodManager imports removed)

import java.util.concurrent.atomic.AtomicBoolean;
import java.util.Arrays;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Set;


public class MainScreenView extends PanAndScaleView {

    protected static final String TAG = "MainScreenView";
    protected final boolean debug = false;

    private Paint paintFullCalc = new Paint();
	private Paint paintLCD = new Paint();
    private Bitmap bitmapMainScreen;
    // The emulator paints a bitmap in several steps; the view draws the latest finished one (see FramePublisher).
    // bitmapMainScreen is the first of them (Emu42+ has only this one and paints it on the UI thread).
    private final FramePublisher frames = new FramePublisher();
    private volatile Bitmap finished;
	private Rect srcBitmapCopy = new Rect();
    private SparseIntArray vkmap;
    private HashMap<Character, Integer> charmap;
    private List<Integer> numpadKey;
    private int kmlBackgroundColor = Color.BLACK;
    private boolean useKmlBackgroundColor = false;
    private int fallbackBackgroundColorType = 0;
    private Runnable onBackgroundChanged;
    private int statusBarColor = 0;
    private boolean viewSized = false;
    private int rotationMode = 0;
	private boolean usePixelBorders = false;
    private boolean stretchLcdPixels;
    private final android.graphics.RectF lcdBounds = new android.graphics.RectF();
    private final LcdLetterbox lcdLetterbox = new LcdLetterbox();

    static boolean lcdFits(int bitmapWidth, int bitmapHeight, int x, int y, int width, int height) {
        return x >= 0 && y >= 0 && width > 0 && height > 0
                && width <= bitmapWidth - x && height <= bitmapHeight - y;
    }

    private boolean updateLcdBounds() {
        int x = NativeLib.getScreenPositionX();
        int y = NativeLib.getScreenPositionY();
        int width = NativeLib.getScreenWidth();
        int height = NativeLib.getScreenHeight();
        srcBitmapCopy.set(x, y, x + width, y + height);
        lcdBounds.set(srcBitmapCopy);
        if (Family.is42() && !lcdFits(bitmapMainScreen.getWidth(), bitmapMainScreen.getHeight(), x, y, width, height))
            return false;
        if (fillBounds && !stretchLcdPixels && viewScaleFactorX > 0 && viewScaleFactorY > 0) {
            float scale = Math.min(viewScaleFactorX, viewScaleFactorY);
            lcdBounds.inset(width * (1 - scale / viewScaleFactorX) / 2,
                    height * (1 - scale / viewScaleFactorY) / 2);
        }
        return true;
    }

    /** Emu42+: the LCD of the face as drawn now, for the screen copy and the stack copy. */
    public Bitmap copyLcd() {
        // Adaptive LCD metrics describe the rendered frame, not the fixed-size native LCD.
        NativeLib.renderFace(bitmapMainScreen);
        if (!updateLcdBounds()) return null;
        return Bitmap.createBitmap(bitmapMainScreen, srcBitmapCopy.left, srcBitmapCopy.top,
                srcBitmapCopy.width(), srcBitmapCopy.height());
    }

    // Emu28+: the core can flush for each LCD memory write. Queue one repaint per display frame so input and
    // dialogs stay responsive.
    private final AtomicBoolean redrawPending = new AtomicBoolean();
    private final Runnable redrawFrame = () -> {
        redrawPending.set(false);
        invalidate();
        if (this.onUpdateDisplayListener != null) this.onUpdateDisplayListener.run();
    };

    /** Emu71+ only: the Large Screen and its keyboard. */
    private static boolean largeScreen() { return Family.is71() && LargeScreen.isActive(); }
    private static boolean dosKeyboard() { return Family.is71() && LargeScreen.dosKeyboard(); }

    // Input and document/lifecycle JNI calls share the Android UI thread.
    // A separate input queue can release a later key or execute an old paste
    // after the activity has replaced (or destroyed) the native document.
    private final Set<Integer> heldWindowsKeys = new HashSet<>();
    private final KeyboardKeys keyboardKeys = new KeyboardKeys();
    private boolean nativeInputEnabled = true;
    private final android.os.Handler inputHandler = new android.os.Handler(android.os.Looper.getMainLooper());
    private final KeyInputQueue keyInput = new KeyInputQueue(inputHandler::postDelayed,
            android.os.SystemClock::uptimeMillis, NativeLib::keyboardTaken, NativeLib::keyboardScanning,
            NativeLib::calculatorStarting);
    private final DosKeys dosKeys = new DosKeys(new DosKeys.Core() {
        @Override public int[] keySteps(int key, boolean shift, boolean ctrl) { return LargeScreen.keySteps(key, shift, ctrl); }
        @Override public void button(int slot, int button, boolean down) { LargeScreen.button(slot, button, down); }
    }, keyInput);

    // Emu28+, Emu42+, Emu48+: the engine keeps the keys in a queue until the calculator has taken them.
    private static final long KEY_STEP = 5;    // ms
    private boolean stepping;
    private void stepKeys() {
        if (Family.is71() || stepping || !NativeLib.keyboardStep()) return;
        stepping = true;
        inputHandler.postDelayed(() -> {
            stepping = false;
            stepKeys();
        }, KEY_STEP);
    }

    public void releaseHeldInput() {
        keyInput.cancel();
        if (takesInput() && NativeLib.isDocumentAvailable()) {
            dosKeys.finish();
            for (int key : heldWindowsKeys) NativeLib.keyUp(key);
            NativeLib.buttonUp(0, 0); // core releases all held calculator buttons
            if (Family.is71()) LargeScreen.releaseKeys();
            stepKeys();
        }
        heldWindowsKeys.clear();
        keyboardKeys.clear();
        dosKeys.clear();
        touchKeys.clear();
        preventToScroll = false;
    }

    /** Never the calculator of another window. */
    private boolean takesInput() {
        return nativeInputEnabled && (EngineOwner.owner() == null || EngineOwner.owner() == getContext());
    }

    public void closeInput() {
        releaseHeldInput();
        nativeInputEnabled = false;
    }

    @Override
    public void onWindowFocusChanged(boolean hasWindowFocus) {
        if (!hasWindowFocus && Family.is71()) releaseHeldInput();
        super.onWindowFocusChanged(hasWindowFocus);
    }

    public float defaultViewScaleFactorX = 1.0f;
    public float defaultViewScaleFactorY = 1.0f;
    public float defaultViewPanOffsetX = 0.0f;
    public float defaultViewPanOffsetY = 0.0f;

//	private Rect invalidateRectangle = new Rect();

    public MainScreenView(Context context) {
        super(context);
        setTouchKeys(touchKeys);   // pans and zooms that start on a key need a clear movement

        setShowScaleThumbnail(true);
        setAllowDoubleTapZoom(false);

	    paintFullCalc.setFilterBitmap(true);
	    paintFullCalc.setAntiAlias(true);

	    paintLCD.setStyle(Paint.Style.STROKE);
	    paintLCD.setStrokeWidth(1.0f);
	    paintLCD.setAntiAlias(false);

        DisplayMetrics displayMetrics = new DisplayMetrics();
        ((Activity)context).getWindowManager().getDefaultDisplay().getMetrics(displayMetrics);
        bitmapMainScreen = Bitmap.createBitmap(1, 1, Bitmap.Config.ARGB_8888);
        bitmapMainScreen.eraseColor(Color.TRANSPARENT);
        enableZoomKeyboard = false;

        charmap = new HashMap<>();
        charmap.put('+', 0x6B); // VK_ADD
        charmap.put('-', 0x6D); // VK_SUBTRACT
        charmap.put('*', 0x6A); // VK_MULTIPLY
        charmap.put('/', 0x6F); // VK_DIVIDE
        charmap.put('[', 0xDB); // VK_OEM_4
        charmap.put(']', 0xDD); // VK_OEM_6

        vkmap = new SparseIntArray();
        //vkmap.put(KeyEvent.KEYCODE_BACK, 0x08); // VK_BACK
        vkmap.put(KeyEvent.KEYCODE_TAB, 0x09); // VK_TAB
        vkmap.put(KeyEvent.KEYCODE_ENTER, 0x0D); // VK_RETURN
        vkmap.put(KeyEvent.KEYCODE_NUMPAD_ENTER, 0x0D); // VK_RETURN
        vkmap.put(KeyEvent.KEYCODE_DEL, 0x08); // VK_BACK
        vkmap.put(KeyEvent.KEYCODE_FORWARD_DEL, 0x2E); // VK_DELETE
        vkmap.put(KeyEvent.KEYCODE_INSERT, 0x2D); // VK_INSERT
        vkmap.put(KeyEvent.KEYCODE_SHIFT_LEFT, 0x10); // VK_SHIFT
//        vkmap.put(KeyEvent.KEYCODE_SHIFT_RIGHT, 0x10); // VK_SHIFT
        vkmap.put(KeyEvent.KEYCODE_CTRL_LEFT, 0x11); // VK_CONTROL
//        vkmap.put(KeyEvent.KEYCODE_CTRL_RIGHT, 0x11); // VK_CONTROL
        vkmap.put(KeyEvent.KEYCODE_ESCAPE, 0x1B); // VK_ESCAPE
        vkmap.put(KeyEvent.KEYCODE_SPACE, 0x20); // VK_SPACE
	    vkmap.put(KeyEvent.KEYCODE_PAGE_UP, 0x21);  // VK_PRIOR
	    vkmap.put(KeyEvent.KEYCODE_PAGE_DOWN, 0x22);  // VK_NEXT
	    vkmap.put(KeyEvent.KEYCODE_MOVE_END, 0x23);  // VK_END
	    vkmap.put(KeyEvent.KEYCODE_MOVE_HOME, 0x24);  // VK_HOME
	    vkmap.put(KeyEvent.KEYCODE_DPAD_LEFT, 0x25); // VK_LEFT
        vkmap.put(KeyEvent.KEYCODE_DPAD_UP, 0x26); // VK_UP
        vkmap.put(KeyEvent.KEYCODE_DPAD_RIGHT, 0x27); // VK_RIGHT
        vkmap.put(KeyEvent.KEYCODE_DPAD_DOWN, 0x28); // VK_DOWN
        vkmap.put(KeyEvent.KEYCODE_A, 0x41); // A
        vkmap.put(KeyEvent.KEYCODE_B, 0x42); // B
        vkmap.put(KeyEvent.KEYCODE_C, 0x43); // C
        vkmap.put(KeyEvent.KEYCODE_D, 0x44); // D
        vkmap.put(KeyEvent.KEYCODE_E, 0x45); // E
        vkmap.put(KeyEvent.KEYCODE_F, 0x46); // F
        vkmap.put(KeyEvent.KEYCODE_G, 0x47); // G
        vkmap.put(KeyEvent.KEYCODE_H, 0x48); // H
        vkmap.put(KeyEvent.KEYCODE_I, 0x49); // I
        vkmap.put(KeyEvent.KEYCODE_J, 0x4A); // J
        vkmap.put(KeyEvent.KEYCODE_K, 0x4B); // K
        vkmap.put(KeyEvent.KEYCODE_L, 0x4C); // L
        vkmap.put(KeyEvent.KEYCODE_M, 0x4D); // M
        vkmap.put(KeyEvent.KEYCODE_N, 0x4E); // N
        vkmap.put(KeyEvent.KEYCODE_O, 0x4F); // O
        vkmap.put(KeyEvent.KEYCODE_P, 0x50); // P
        vkmap.put(KeyEvent.KEYCODE_Q, 0x51); // Q
        vkmap.put(KeyEvent.KEYCODE_R, 0x52); // R
        vkmap.put(KeyEvent.KEYCODE_S, 0x53); // S
        vkmap.put(KeyEvent.KEYCODE_T, 0x54); // T
        vkmap.put(KeyEvent.KEYCODE_U, 0x55); // U
        vkmap.put(KeyEvent.KEYCODE_V, 0x56); // V
        vkmap.put(KeyEvent.KEYCODE_W, 0x57); // W
        vkmap.put(KeyEvent.KEYCODE_X, 0x58); // X
        vkmap.put(KeyEvent.KEYCODE_Y, 0x59); // Y
        vkmap.put(KeyEvent.KEYCODE_Z, 0x5A); // Z
        vkmap.put(KeyEvent.KEYCODE_0, 0x30); //VK_0   0x60); // VK_NUMPAD0
        vkmap.put(KeyEvent.KEYCODE_1, 0x31); //VK_1   0x61); // VK_NUMPAD1
        vkmap.put(KeyEvent.KEYCODE_2, 0x32); //VK_2   0x62); // VK_NUMPAD2
        vkmap.put(KeyEvent.KEYCODE_3, 0x33); //VK_3   0x63); // VK_NUMPAD3
        vkmap.put(KeyEvent.KEYCODE_4, 0x34); //VK_4   0x64); // VK_NUMPAD4
        vkmap.put(KeyEvent.KEYCODE_5, 0x35); //VK_5   0x65); // VK_NUMPAD5
        vkmap.put(KeyEvent.KEYCODE_6, 0x36); //VK_6   0x66); // VK_NUMPAD6
        vkmap.put(KeyEvent.KEYCODE_7, 0x37); //VK_7   0x67); // VK_NUMPAD7
        vkmap.put(KeyEvent.KEYCODE_8, 0x38); //VK_8   0x68); // VK_NUMPAD8
        vkmap.put(KeyEvent.KEYCODE_9, 0x39); //VK_9   0x69); // VK_NUMPAD9
        vkmap.put(KeyEvent.KEYCODE_NUMPAD_0, 0x60); // VK_NUMPAD0
        vkmap.put(KeyEvent.KEYCODE_NUMPAD_1, 0x61); // VK_NUMPAD1
        vkmap.put(KeyEvent.KEYCODE_NUMPAD_2, 0x62); // VK_NUMPAD2
        vkmap.put(KeyEvent.KEYCODE_NUMPAD_3, 0x63); // VK_NUMPAD3
        vkmap.put(KeyEvent.KEYCODE_NUMPAD_4, 0x64); // VK_NUMPAD4
        vkmap.put(KeyEvent.KEYCODE_NUMPAD_5, 0x65); // VK_NUMPAD5
        vkmap.put(KeyEvent.KEYCODE_NUMPAD_6, 0x66); // VK_NUMPAD6
        vkmap.put(KeyEvent.KEYCODE_NUMPAD_7, 0x67); // VK_NUMPAD7
        vkmap.put(KeyEvent.KEYCODE_NUMPAD_8, 0x68); // VK_NUMPAD8
        vkmap.put(KeyEvent.KEYCODE_NUMPAD_9, 0x69); // VK_NUMPAD9
        vkmap.put(KeyEvent.KEYCODE_NUMPAD_MULTIPLY, 0x6A); // VK_MULTIPLY
        vkmap.put(KeyEvent.KEYCODE_NUMPAD_ADD, 0x6B); // VK_ADD
        vkmap.put(KeyEvent.KEYCODE_EQUALS, 0x6B); // VK_ADD
        vkmap.put(KeyEvent.KEYCODE_NUMPAD_SUBTRACT, 0x6D); // VK_SUBTRACT
        vkmap.put(KeyEvent.KEYCODE_MINUS, 0x6D); // VK_SUBTRACT
        vkmap.put(KeyEvent.KEYCODE_NUMPAD_DOT, 0x6E); // VK_DECIMAL
        vkmap.put(KeyEvent.KEYCODE_SLASH, 0x6F); // VK_DIVIDE
        vkmap.put(KeyEvent.KEYCODE_NUMPAD_DIVIDE, 0x6F); // VK_DIVIDE
        vkmap.put(KeyEvent.KEYCODE_COMMA, 0xBC); // VK_OEM_COMMA
        vkmap.put(KeyEvent.KEYCODE_PERIOD, 0xBE); // VK_OEM_PERIOD
        vkmap.put(KeyEvent.KEYCODE_SEMICOLON, 0xBA); // VK_OEM_1 (:);)
        vkmap.put(KeyEvent.KEYCODE_APOSTROPHE, 0xDE);  // VK_OEM_7 (‘ »)
        vkmap.put(KeyEvent.KEYCODE_BACKSLASH, 0xDC);  // VK_OEM_5 (\|)
        // F1 to F12: the KML script says what they press, the menu keys first, as in the Windows programs
        for (int i = 0; i < 12; i++) vkmap.put(KeyEvent.KEYCODE_F1 + i, 0x70 + i); // VK_F1 to VK_F12

	    numpadKey = Arrays.asList(
	    		KeyEvent.KEYCODE_NUMPAD_0,
			    KeyEvent.KEYCODE_NUMPAD_1,
			    KeyEvent.KEYCODE_NUMPAD_2,
			    KeyEvent.KEYCODE_NUMPAD_3,
			    KeyEvent.KEYCODE_NUMPAD_4,
			    KeyEvent.KEYCODE_NUMPAD_5,
			    KeyEvent.KEYCODE_NUMPAD_6,
			    KeyEvent.KEYCODE_NUMPAD_7,
			    KeyEvent.KEYCODE_NUMPAD_8,
			    KeyEvent.KEYCODE_NUMPAD_9,
			    KeyEvent.KEYCODE_NUMPAD_DOT,
			    KeyEvent.KEYCODE_NUMPAD_COMMA
			    );

        this.setFocusable(true);
        this.setFocusableInTouchMode(true);
    }

	private boolean previousRightMouseButtonStateDown = false;

	// Prevent accidental scroll when taping a calc button
    // Each finger on the faceplate holds its own key until it lifts (hold ALPHA with one finger,
    // tap keys with another), told apart by pointer id.
    protected final TouchKeys touchKeys = new TouchKeys(new QueuedTouch(new QueuedTouch.Core() {
        @Override public boolean queued() { return Family.is71(); }      // the other engines have a queue of their own
        @Override public int target(int x, int y) { return NativeLib.touchTarget(x, y); }
        @Override public void beforeHint(int x, int y) { dosKeys.beforeHint(LargeScreen.hintSteps(x, y)); }
        @Override public int touchDown(int x, int y) {
            int button = NativeLib.touchDown(x, y);
            if (button == TouchKeys.OTHER) dosKeys.hintDown();
            stepKeys();
            return button;
        }
        @Override public void releaseButton(int button) { NativeLib.releaseButton(button); stepKeys(); }
        @Override public void buttonUp(int x, int y) { NativeLib.buttonUp(x, y); stepKeys(); }
    }, keyInput));
    @SuppressLint("ClickableViewAccessibility")
    public boolean onTouchEvent(MotionEvent event) {
        if (!takesInput()) return false;
	    if(event.getSource() == InputDevice.SOURCE_MOUSE) {
	    	// Support the right mouse button click effect with Android version >= 5.0
		    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.LOLLIPOP) {
			    boolean rightMouseButtonStateDown = event.isButtonPressed(MotionEvent.BUTTON_SECONDARY);
			    if(rightMouseButtonStateDown != previousRightMouseButtonStateDown) {
				    // Right button pressed or released.
				    previousRightMouseButtonStateDown = rightMouseButtonStateDown;
				    if(!previousRightMouseButtonStateDown) {
				    	// Allows pressing a calculator button but prevents its release to allow the On+A+F key combination.
				        return true;
				    }
			    }
		    }
	    }

	    int actionIndex = event.getActionIndex();
        int pointerId = event.getPointerId(actionIndex);
        int action = event.getActionMasked();
        // The faceplate coordinates of this finger, with the pan and zoom in effect now.
        int x = (int) ((event.getX(actionIndex) - viewPanOffsetX) / viewScaleFactorX);
        int y = (int) ((event.getY(actionIndex) - viewPanOffsetY) / viewScaleFactorY);
        switch (action) {
            case MotionEvent.ACTION_DOWN:
            case MotionEvent.ACTION_POINTER_DOWN:
                requestFocus();
                if (action == MotionEvent.ACTION_DOWN)
                    touchKeys.clear();   // the first finger: none can still be down
                if (touchKeys.down(pointerId, x, y))
                    preventToScroll = true;
                if (debug) Log.d(TAG, "onTouchEvent() down, pointer " + pointerId + ", holding: " + touchKeys.isHolding()
                        + ", preventToScroll: " + preventToScroll + ", getPointerCount: " + event.getPointerCount());
                break;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_POINTER_UP:
                // Releases this finger's key only, while other fingers hold theirs.
                touchKeys.up(pointerId, x, y);
                preventToScroll = touchKeys.isHolding();
                if (debug) Log.d(TAG, "onTouchEvent() up, pointer " + pointerId + ", holding: " + touchKeys.isHolding() + ", preventToScroll: " + preventToScroll);
                break;
            case MotionEvent.ACTION_CANCEL:
                // The gesture was taken away (drawer swipe...): release every key held.
                if (Family.is71()) releaseHeldInput();   // also releases every calculator button held
                else {
                    touchKeys.cancel();
                    preventToScroll = false;
                }
                break;
            default:
                break;
        }
        return super.onTouchEvent(event);
    }

    /**
     * Android offers a key of a connected keyboard to the on-screen keyboard first. That one hands a press back
     * late when it is just starting, after the next key ("21" for "12"), and it takes Esc for itself. The
     * calculator needs none of its help for these keys, so they are taken before it sees them.
     */
    @Override
    public boolean onKeyPreIme(int keyCode, KeyEvent event) {
        int action = event.getAction();
        if (!isForCalculator(keyCode, event) || (action != KeyEvent.ACTION_DOWN && action != KeyEvent.ACTION_UP))
            return super.onKeyPreIme(keyCode, event);
        if (action == KeyEvent.ACTION_DOWN) onKeyDown(keyCode, event);
        else onKeyUp(keyCode, event);
        return true;
    }

    private Integer characterKey(char c) {
        // The 28C and 28S scripts have a key for the quote itself, independent of the keyboard layout.
        if (c == '"' && (Family.is28() || (Family.is42() && NativeLib.getCurrentModel() == 'O')))
            return 205;
        return charmap.get(c);
    }

    /** A key of a connected keyboard that is a calculator key, or a PC key of the Large Screen. */
    private boolean isForCalculator(int keyCode, KeyEvent event) {
        if (!takesInput() || event.isSystem()
                || (event.getFlags() & (KeyEvent.FLAG_VIRTUAL_HARD_KEY | KeyEvent.FLAG_SOFT_KEYBOARD)) != 0
                || (event.getSource() & InputDevice.SOURCE_KEYBOARD) != InputDevice.SOURCE_KEYBOARD
                || (!event.isNumLockOn() && numpadKey.indexOf(keyCode) != -1)) return false;
        return dosKeyboard() || keyboardKeys.isDown(keyCode)
                || characterKey((char) event.getUnicodeChar()) != null || vkmap.get(keyCode) != 0;
    }

	@Override
    public boolean onKeyDown(int keyCode, KeyEvent event) {
        KeyboardKeys.Press press = keyboardKeys.wentDown(keyCode, event.getDownTime());
        if (press == KeyboardKeys.Press.IGNORE) return true;
        boolean handled = keyWentDown(keyCode, event);
        if (press == KeyboardKeys.Press.RELEASE_AT_ONCE) {
            KeyEvent release = KeyEvent.changeAction(event, KeyEvent.ACTION_UP);
            if (keyboardKeys.isDown(keyCode)) keyCameUp(keyCode, release);
            else if (dosKeyboard()) dosKeys.up(keyCode);
        }
        return handled;
    }

    private boolean keyWentDown(int keyCode, KeyEvent event) {
        if (!takesInput()) return false;
        if((event.getFlags() & KeyEvent.FLAG_VIRTUAL_HARD_KEY) == 0
        && (((event.getSource() & InputDevice.SOURCE_KEYBOARD) == InputDevice.SOURCE_KEYBOARD) || event.getSource() == InputDevice.SOURCE_UNKNOWN || event.getSource() == 0)) {
        	if(!event.isNumLockOn() && numpadKey.indexOf(keyCode) != -1)
        		return false;
            // A held key goes down once, as in the Windows programs: the calculator repeats it itself, and a KML
            // script that presses several keys for it (Shift+F7 of the HP-42S) would press them again and again.
            if(event.getRepeatCount() > 0 && (Family.is71() || keyboardKeys.isDown(keyCode)))
                return true;
            if (dosKeyboard()) {
                // the Emu71/DOS keyboard of the Large Screen: the keys of a PC
                boolean ctrl = event.isCtrlPressed() && !event.isAltPressed();
                int meta = event.getMetaState();
                if (ctrl) meta &= ~(KeyEvent.META_CTRL_MASK | KeyEvent.META_ALT_MASK);
                int key = DosKeyMapper.map(keyCode, event.getUnicodeChar(meta));
                if (key != 0 && dosKeys.down(keyCode, key, event.isShiftPressed(), ctrl))
                    return true;
                if (KeyEvent.isModifierKey(keyCode))
                    return true;
            }
            char pressedKey = (char) event.getUnicodeChar();
            Integer windowsKeycode = characterKey(pressedKey);
            if(windowsKeycode == null)
                windowsKeycode = vkmap.get(keyCode);
            // a held key that repeats stays the key it was, also when Shift was let go since
            windowsKeycode = keyboardKeys.down(keyCode, windowsKeycode, event.getRepeatCount() > 0);
            if(debug) Log.d(TAG, String.format("onKeyDown keyCode: 0x%x (%d), unicodeChar: '%c' 0x%x (%d) -> windowsKeycode: 0x%x (%d)",
                    keyCode, keyCode, pressedKey, (int)pressedKey, (int)pressedKey, windowsKeycode, windowsKeycode));
            if (windowsKeycode != null && windowsKeycode != 0) {
                final int key = windowsKeycode;
                if (Family.is71()) {
                    keyInput.press(windowsKeycode, () -> {
                        heldWindowsKeys.add(key);
                        NativeLib.keyDown(key);
                    });
                    return true; // consumed; do not also invoke the View/IME default action
                }
                heldWindowsKeys.add(key);
                NativeLib.keyDown(key);
                stepKeys();
            } else if(debug) Log.e(TAG, String.format("Unknown keyCode: %d", keyCode));
            if(keyCode == KeyEvent.KEYCODE_ESCAPE /*KEYCODE_BACK*/ || keyCode == KeyEvent.KEYCODE_TAB)
                return true;
        }
        return super.onKeyDown(keyCode, event);
    }

    @Override
    public boolean onKeyUp(int keyCode, KeyEvent event) {
        return keyCameUp(keyCode, event);
    }

    private boolean keyCameUp(int keyCode, KeyEvent event) {
        if (!takesInput()) return false;
        if((event.getFlags() & KeyEvent.FLAG_VIRTUAL_HARD_KEY) == 0
        && (((event.getSource() & InputDevice.SOURCE_KEYBOARD) == InputDevice.SOURCE_KEYBOARD) || event.getSource() == InputDevice.SOURCE_UNKNOWN || event.getSource() == 0)) {
	        if(!event.isNumLockOn() && numpadKey.indexOf(keyCode) != -1)
		        return false;
            if (Family.is71() && dosKeys.up(keyCode))
                return true;
            char pressedKey = (char) event.getUnicodeChar();
            Integer windowsKeycode = characterKey(pressedKey);
            if(windowsKeycode == null)
                windowsKeycode = vkmap.get(keyCode);
            if (!keyboardKeys.isDown(keyCode)) {
                keyboardKeys.cameUpFirst(keyCode, event.getDownTime());
                if (windowsKeycode != null && Family.is71()) return true;
                windowsKeycode = null;
            }
            // the key that went down, also when Shift was let go before it (Shift+8 is the multiply key)
            windowsKeycode = keyboardKeys.up(keyCode, windowsKeycode);
            if(debug) Log.d(TAG, String.format("onKeyUp keyCode: 0x%x (%d), unicodeChar: '%c' 0x%x (%d) -> windowsKeycode: 0x%x (%d)",
                    keyCode, keyCode, pressedKey, (int)pressedKey, (int)pressedKey, windowsKeycode, windowsKeycode));
            if (windowsKeycode != null && windowsKeycode != 0) {
                final int key = windowsKeycode;
                if (Family.is71()) {
                    keyInput.release(windowsKeycode, () -> {
                        heldWindowsKeys.remove(key);
                        NativeLib.keyUp(key);
                    });
                    return true;
                }
                heldWindowsKeys.remove(key);
                NativeLib.keyUp(key);
                stepKeys();
            } else if(debug) Log.e(TAG, String.format("Unknown keyCode: %d", keyCode));
            if(keyCode == KeyEvent.KEYCODE_ESCAPE /*KEYCODE_BACK*/ || keyCode == KeyEvent.KEYCODE_TAB)
                return true;
        }
        return super.onKeyUp(keyCode, event);
    }

    @Override
    public boolean onCheckIsTextEditor() {
        return true;
    }

    @Override
    public InputConnection onCreateInputConnection(EditorInfo outAttrs) {
        outAttrs.inputType = InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS;
        // on a turned phone the keyboard would take the whole screen and hide the calculator
        outAttrs.imeOptions = EditorInfo.IME_ACTION_NONE | EditorInfo.IME_FLAG_NO_FULLSCREEN | EditorInfo.IME_FLAG_NO_EXTRACT_UI;

        return new BaseInputConnection(this, false) {
            @Override
            public boolean sendKeyEvent(KeyEvent event) {
                if (event.getAction() == KeyEvent.ACTION_DOWN) {
                    onKeyDown(event.getKeyCode(), event);
                } else if (event.getAction() == KeyEvent.ACTION_UP) {
                    onKeyUp(event.getKeyCode(), event);
                }
                return true;
            }

            @Override
            public boolean commitText(CharSequence text, int newCursorPosition) {
                if (text != null) {
                    for (int i = 0; i < text.length(); i++) {
                        processCharInput(text.charAt(i));
                    }
                }
                return true;
            }

            @Override
            public boolean deleteSurroundingText(int beforeLength, int afterLength) {
                for (int i = 0; i < beforeLength; i++) {
                    processKeyCodeInput(KeyEvent.KEYCODE_DEL);
                }
                return super.deleteSurroundingText(beforeLength, afterLength);
            }
        };
    }

    public int getWindowsKeycodeForChar(char c) {
        return Family.is71() ? getWindowsKeycodeForChar71(c) : getWindowsKeycodeForCharOld(c);
    }

    public void processCharInput(char c) {
        if (Family.is71()) processCharInput71(c); else processCharInputOld(c);
    }

    public void processKeyCodeInput(int keyCode) {
        if (Family.is71()) processKeyCodeInput71(keyCode); else processKeyCodeInputOld(keyCode);
    }

    // ---- Emu71+
    private int getWindowsKeycodeForChar71(char c) {
        return VirtualKeyMapper.windowsKeycodeForChar(c);
    }

    private void queueKeyTap(int vk, boolean shift) {
        keyInput.text(() -> {
            if (!NativeLib.keyTap(vk, shift)) {
                keyInput.cancelText();
                android.widget.Toast.makeText(getContext(),
                        Utils.resId(getContext(), "string", "message_input_not_accepted"),
                        android.widget.Toast.LENGTH_SHORT).show();
            }
        });
    }

    private static final int SOFT_KEYS = 380;    // slots of the Emu71/DOS keyboard above the key codes

    private void processCharInput71(char c) {
        if (!takesInput()) return;
        if (dosKeyboard()) {
            int key = DosKeyMapper.mapChar(c);
            if (key != 0) dosKeys.tap(SOFT_KEYS + key, key);
            return;
        }
        VirtualKeyMapper.MappedKey key = VirtualKeyMapper.resolve(c);
        if (key != null) {
            // Schedule only one key tap per UI turn: long IME commits must
            // yield to lifecycle/document operations, which cancel this queue.
            queueKeyTap(key.vk, key.shift);
        } else if (debug) {
            Log.e(TAG, String.format("Unknown char input: '%c' (0x%x)", c, (int) c));
        }
    }

    private void processKeyCodeInput71(int keyCode) {
        if (!takesInput()) return;
        if (dosKeyboard()) {
            int key = DosKeyMapper.map(keyCode, 0);
            if (key != 0) dosKeys.tap(SOFT_KEYS + (key & 127), key);
            return;
        }
        Integer windowsKeycode = vkmap.get(keyCode);
        if (windowsKeycode != null && windowsKeycode != 0) {
            queueKeyTap(windowsKeycode, false);
        } else if (debug) {
            Log.e(TAG, String.format("Unknown keyCode input: %d", keyCode));
        }
    }

    // ---- Emu28+, Emu42+, Emu48+
    private int getWindowsKeycodeForCharOld(char c) {
        Integer windowsKeycode = characterKey(c);
        if (windowsKeycode != null) return windowsKeycode;
        windowsKeycode = charmap.get(Character.toUpperCase(c));
        if (windowsKeycode != null) return windowsKeycode;

        char upper = Character.toUpperCase(c);
        if (upper >= 'A' && upper <= 'Z') {
            return 0x41 + (upper - 'A');
        }
        if (c >= '0' && c <= '9') {
            return 0x30 + (c - '0');
        }
        if (c == ' ') return 0x20;
        if (c == '\n' || c == '\r') return 0x0D;
        if (c == '.') return 0xBE;
        if (c == ',') return 0xBC;
        if (c == ';') return 0xBA;
        if (c == '\'') return 0xDE;
        if (c == '\\') return 0xDC;
        return 0;
    }

    private void processCharInputOld(char c) {
        int windowsKeycode = getWindowsKeycodeForChar(c);
        if (windowsKeycode != 0) {
            NativeLib.keyDown(windowsKeycode);
            NativeLib.keyUp(windowsKeycode);
            stepKeys();
        } else if (debug) {
            Log.e(TAG, String.format("Unknown char input: '%c' (0x%x)", c, (int) c));
        }
    }

    private void processKeyCodeInputOld(int keyCode) {
        int windowsKeycode = vkmap.get(keyCode);
        if (windowsKeycode != 0) {
            NativeLib.keyDown(windowsKeycode);
            NativeLib.keyUp(windowsKeycode);
            stepKeys();
        } else if (debug) {
            Log.e(TAG, String.format("Unknown keyCode input: %d", keyCode));
        }
    }

    public void showSoftKeyboard() {
        requestFocus();
        if (getContext() instanceof Activity) {
            Activity activity = (Activity) getContext();
            WindowInsetsControllerCompat controller = WindowCompat.getInsetsController(activity.getWindow(), this);
            if (controller != null) {
                controller.show(WindowInsetsCompat.Type.ime());
            }
        }
    }

    private int keyboardHeight;

    /** How much of the window the keyboard of the phone takes, from below; 0 when it is closed. */
    public void setKeyboardHeight(int height) {
        if (keyboardHeight == height) return;
        keyboardHeight = height;
        clearTheKeyboard();
    }

    /**
     * Moves the calculator up by the part of its display that the keyboard of the phone covers, and back when it
     * covers none. Only the place changes: Android moves the touches along and nothing is drawn again. A display
     * higher than the space above the keyboard keeps its lower edge, where one types, in view. The Large Screen
     * of the HP-71B stays: one types there at the top of a new screen.
     */
    private void clearTheKeyboard() {
        float up = 0;
        if (keyboardHeight > 0 && !largeScreen() && getHeight() > 0) {
            int[] at = new int[2];
            getLocationInWindow(at);
            float top = at[1] - getTranslationY(), keyboard = getRootView().getHeight() - keyboardHeight;
            float display = top + viewPanOffsetY + (NativeLib.getScreenPositionY() + NativeLib.getScreenHeight()) * viewScaleFactorY;
            // no further than the keyboard reaches into the view, also when the display was moved off the screen
            up = Math.max(0, Math.min(display, top + getHeight()) - keyboard);
        }
        setTranslationY((float) -Math.ceil(up));
    }

    public void hideSoftKeyboard() {
        if (getContext() instanceof Activity) {
            Activity activity = (Activity) getContext();
            WindowInsetsControllerCompat controller = WindowCompat.getInsetsController(activity.getWindow(), this);
            if (controller != null) {
                controller.hide(WindowInsetsCompat.Type.ime());
            }
        }
    }

    public void toggleSoftKeyboard() {
        requestFocus();
        if (getContext() instanceof Activity) {
            Activity activity = (Activity) getContext();
            WindowInsetsControllerCompat controller = WindowCompat.getInsetsController(activity.getWindow(), this);
            if (controller != null) {
                View decorView = activity.getWindow().getDecorView();
                WindowInsetsCompat insets = ViewCompat.getRootWindowInsets(decorView);
                boolean isImeVisible = insets != null && insets.isVisible(WindowInsetsCompat.Type.ime());
                if (isImeVisible) {
                    controller.hide(WindowInsetsCompat.Type.ime());
                } else {
                    controller.show(WindowInsetsCompat.Type.ime());
                }
            }
        }
    }

    @Override
    protected void onSizeChanged(int viewWidth, int viewHeight, int oldViewWidth, int oldViewHeight) {
        viewSizeWidth = viewWidth;
        viewSizeHeight = viewHeight;
        if (Family.is42()) NativeLib.setViewport(viewWidth, viewHeight);

        viewSized = true;
        updateLayout();
    }

    @SuppressLint("SourceLockedOrientationActivity")
    protected void updateLayout() {
        if(bitmapMainScreen != null && virtualSizeHeight > 1) {
            Activity activity = (Activity) getContext();
            switch (rotationMode) {
                case 1:
                    activity.setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_PORTRAIT);
                    break;
                case 2:
                    activity.setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
                    break;
                default:
                    activity.setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED);
            }

            resetViewport();

            defaultViewScaleFactorX = viewScaleFactorX;
            defaultViewScaleFactorY = viewScaleFactorY;
            defaultViewPanOffsetX = viewPanOffsetX;
            defaultViewPanOffsetY = viewPanOffsetY;
            post(this::clearTheKeyboard);   // after the phone was turned or another calculator was opened

            if(this.onUpdateLayoutListener != null)
                this.onUpdateLayoutListener.run();
        }
    }

	private Runnable onUpdateLayoutListener = null;

	public void setOnUpdateLayoutListener(Runnable onUpdateLayoutListener) {
		this.onUpdateLayoutListener = onUpdateLayoutListener;
	}

	private Runnable onUpdateDisplayListener = null;

	public void setOnUpdateDisplayListener(Runnable onUpdateDisplayListener) {
		this.onUpdateDisplayListener = onUpdateDisplayListener;
	}

	/**
	 * The latest finished picture of the calculator: the emulator publishes one at the end of each repaint, and
	 * this only takes it. It never waits for the emulator, however long a repaint takes.
	 */
	private Bitmap finishedPicture() {
		Bitmap latest = frames.acquire();
		if (latest != null) finished = latest;
		return finished;
	}

	@Override
	protected void onCustomDraw(Canvas canvas) {
		if (debug) Log.d(TAG, "onCustomDraw()");

		canvas.drawColor(getBackgroundColor());

		Bitmap picture;
		if (Family.is42()) {
			// Emu42+ paints the face on demand into the view's own bitmap, on this thread.
			NativeLib.renderFace(bitmapMainScreen);
			picture = bitmapMainScreen;
		} else {
			picture = finishedPicture();
		}
		if (picture == null) return;

		// Copy the full calculator with antialiasing
		canvas.drawBitmap(picture, 0, 0, paintFullCalc);

//		synchronized (invalidateRectangle) {
//			if (invalidateRectangle.isEmpty()) {
//				canvas.drawColor(getBackgroundColor());
//				canvas.drawBitmap(bitmapMainScreen, 0, 0, paintFullCalc);
//			} else {
//				canvas.drawBitmap(bitmapMainScreen, invalidateRectangle, invalidateRectangle, paintFullCalc);
//				invalidateRectangle.setEmpty();
//			}
//		}

        if (usePixelBorders || (fillBounds && !stretchLcdPixels)) {
            if (!updateLcdBounds()) return;
            if (srcBitmapCopy.isEmpty() || srcBitmapCopy.left < 0 || srcBitmapCopy.top < 0
                    || srcBitmapCopy.right > picture.getWidth()
                    || srcBitmapCopy.bottom > picture.getHeight()) return;
            // Fill Screen keeps the LCD in proportion: its window gets the LCD's own background
            lcdLetterbox.draw(canvas, picture, srcBitmapCopy, lcdBounds, viewScaleFactorX, viewScaleFactorY);
            canvas.drawBitmap(picture, srcBitmapCopy, lcdBounds, usePixelBorders ? paintLCD : paintFullCalc);
        }
	}

    // How often the view draws and for how long (read by IncludedModulesTest's watchdog)
    static volatile long drawCount, drawNanos;

    @Override
    public void onDraw(Canvas canvas) {
	    if (debug)
	    	Log.d(TAG, "onDraw()");
        long drawStart = System.nanoTime();
        drawCount++;

        if (largeScreen()) LargeScreen.paintIfDirty();
        super.onDraw(canvas);

        if(usePixelBorders) {
	        int lcdWidthNative = NativeLib.getScreenWidthNative();
	        if(lcdWidthNative > 0) {
                int lcdHeightNative = NativeLib.getScreenHeightNative();
                if (!updateLcdBounds() && Family.is42()) return;
                drawPixelBorder(canvas, lcdWidthNative, lcdHeightNative,
                        lcdBounds.left * viewScaleFactorX + viewPanOffsetX,
                        lcdBounds.top * viewScaleFactorY + viewPanOffsetY,
                        lcdBounds.width() * viewScaleFactorX, lcdBounds.height() * viewScaleFactorY, paintLCD);
	        }
        }
        drawNanos += System.nanoTime() - drawStart;
    }


	static float[] pointsBuffer = new float[0];
	static void drawPixelBorder(Canvas canvas, int lcdWidthNative, int lcdHeightNative, float screenPositionX, float screenPositionY, float screenWidth, float screenHeight, Paint paintLCD) {
		// Draw the LCD grid lines without antialiasing to emulate the genuine pixels borders
		int lcdBackgroundColor = 0xFF000000 | NativeLib.getLCDBackgroundColor();
		paintLCD.setColor(lcdBackgroundColor);
		if (lcdWidthNative <= 0 || lcdHeightNative <= 0
                || screenWidth <= 0 || screenHeight <= 0) return;
        float stepX = screenWidth / lcdWidthNative;

		// Optimized drawcalls
		int pointBufferLength = (lcdWidthNative + lcdHeightNative) << 2;
		if(pointsBuffer.length != pointBufferLength)
			pointsBuffer = new float[pointBufferLength]; // Adjust the buffer of points

		int pointsIndex = 0;
		for (int x = 0; x < lcdWidthNative; x++) {
			float screenX = screenPositionX + x * stepX;
			pointsBuffer[pointsIndex++] = screenX;
			pointsBuffer[pointsIndex++] = screenPositionY;
			pointsBuffer[pointsIndex++] = screenX;
			pointsBuffer[pointsIndex++] = screenPositionY + screenHeight;
		}
		float stepY = screenHeight / lcdHeightNative;
		for (int y = 0; y < lcdHeightNative; y++) {
			float screenY = screenPositionY + y * stepY;
			pointsBuffer[pointsIndex++] = screenPositionX;
			pointsBuffer[pointsIndex++] = screenY;
			pointsBuffer[pointsIndex++] = screenPositionX + screenWidth;
			pointsBuffer[pointsIndex++] = screenY;
		}
		canvas.drawLines(pointsBuffer, paintLCD);
	}

	public void updateCallback(int type, int param1, int param2) {
		try {
			switch (type) {
				case NativeLib.CALLBACK_TYPE_INVALIDATE:
					//	            int left = param1 >> 16;
					//	            int top = param1 & 0xFFFF;
					//	            int right = param2 >> 16;
					//	            int bottom = param2 & 0xFFFF;
					//	            if (debug) Log.d(TAG, "updateCallback() CALLBACK_TYPE_INVALIDATE postInvalidate() left: " + left + ", top: " + top + ", right: " + right + ", bottom: " + bottom);
					//	            synchronized (invalidateRectangle) {
					//		            invalidateRectangle.union(left, top, right, bottom);
					//	            }
					if (debug)
						Log.d(TAG, "updateCallback() CALLBACK_TYPE_INVALIDATE postInvalidate()");
					if (Family.is28()) {
						if (redrawPending.compareAndSet(false, true)) postOnAnimation(redrawFrame);
					} else {
						postInvalidate();
						if (this.onUpdateDisplayListener != null)
							this.onUpdateDisplayListener.run();
					}
					break;
				case NativeLib.CALLBACK_TYPE_WINDOW_RESIZE:
					if (debug) Log.d(TAG, "updateCallback() CALLBACK_TYPE_WINDOW_RESIZE()");
					// New Bitmap size
					if (bitmapMainScreen == null || bitmapMainScreen.getWidth() != param1 || bitmapMainScreen.getHeight() != param2) {
						if (debug)
							Log.d(TAG, "updateCallback() Bitmap.createBitmap(x: " + Math.max(1, param1) + ", y: " + Math.max(1, param2) + ")");
						Bitmap oldBitmapMainScreen = bitmapMainScreen;
						bitmapMainScreen = Bitmap.createBitmap(Math.max(1, param1), Math.max(1, param2), Bitmap.Config.ARGB_8888);
						int globalColor = NativeLib.getGlobalColor();
						if (Family.is71())
							// Win32 COLORREF layout is 0x00BBGGRR, not 0x00RRGGBB
							kmlBackgroundColor = Color.argb(255, globalColor & 0x000000FF, (globalColor & 0x0000FF00) >> 8, (globalColor & 0x00FF0000) >> 16);
						else
							kmlBackgroundColor = Color.argb(255, (globalColor & 0x00FF0000) >> 16, (globalColor & 0x0000FF00) >> 8, globalColor & 0x000000FF);

						// transparent, not the background color: what the face leaves transparent shows the background
						// the view draws behind the picture, which can change (theme, settings)
						bitmapMainScreen.eraseColor(Color.TRANSPARENT);
						NativeLib.changeBitmap(bitmapMainScreen);
						if (!Family.is42()) {
							// the emulator paints one of four bitmaps and publishes it when a repaint is finished
							Bitmap[] buffers = new Bitmap[FramePublisher.BUFFERS];
							buffers[0] = bitmapMainScreen;
							for (int i = 1; i < buffers.length; i++) {
								buffers[i] = Bitmap.createBitmap(bitmapMainScreen.getWidth(), bitmapMainScreen.getHeight(), Bitmap.Config.ARGB_8888);
								buffers[i].eraseColor(Color.TRANSPARENT);
							}
							finished = null;
							frames.setBuffers(buffers);
						}

						// The old bitmaps are left to the garbage collector: the view may still draw one of them.
						// (Emu42+ draws its only bitmap on this thread, so that one is safe to free.)
						if (oldBitmapMainScreen != null && Family.is42()) {
							oldBitmapMainScreen.recycle();
						}
						firstTime = true;
						setVirtualSize(bitmapMainScreen.getWidth(), bitmapMainScreen.getHeight());
						if (viewSized)
							updateLayout();
					}
					break;
			}
		} catch (Exception ex) {
			if (debug)
				Log.d(TAG, "updateCallback() Exception: " + ex.toString());
		}
    }

    public void setRotationMode(int rotationMode, boolean isDynamic) {
        this.rotationMode = rotationMode;
        if(isDynamic) {
            updateLayout();
            invalidate();
        }
    }

    public void setFaceLayout(boolean fillScreen, boolean stretchPixels, boolean isDynamic) {
        fillBounds = fillScreen;
        stretchLcdPixels = stretchPixels;
        if (isDynamic) {
            updateLayout();
            invalidate();
        }
    }

    public void setBackgroundKmlColor(boolean useKmlBackgroundColor) {
        this.useKmlBackgroundColor = useKmlBackgroundColor;
        if (onBackgroundChanged != null) onBackgroundChanged.run();
        postInvalidate();
    }

    public void setBackgroundFallbackColor(int fallbackBackgroundColorType) {
        this.fallbackBackgroundColorType = fallbackBackgroundColorType;
        if (onBackgroundChanged != null) onBackgroundChanged.run();
        postInvalidate();
    }

    /** Called when getBackgroundColor() may have changed (the menu button's color follows it). */
    public void setOnBackgroundChanged(Runnable listener) {
        onBackgroundChanged = listener;
    }

    public void setStatusBarColor(int statusBarColor) {
        this.statusBarColor = statusBarColor;
    }

	public void setUsePixelBorders(boolean usePixelBorders) {
		this.usePixelBorders = usePixelBorders;
		if (Family.is42()) NativeLib.setLcdGaps(usePixelBorders);
		postInvalidate();
	}



    public int getBackgroundColor() {
        if(useKmlBackgroundColor) {
            return kmlBackgroundColor;
        } else switch(fallbackBackgroundColorType) {
            case 1:
                return statusBarColor;
            case 2:
                return 0xFF000000;
            default:
                return themeColor();
        }
    }

    /** The window's background in the light or the dark theme: what the panels beside the calculator are drawn on. */
    private int themeColor() {
        android.util.TypedValue background = new android.util.TypedValue();
        getContext().getTheme().resolveAttribute(android.R.attr.colorBackground, background, true);
        return background.data | 0xFF000000;
    }

    /** What the calculator shows: the latest finished picture (Emu42+: its bitmap, painted on demand). */
    public Bitmap getBitmap() {
        if (Family.is42()) return bitmapMainScreen;
        Bitmap latest = frames.acquire();
        if (latest != null) finished = latest;
        return finished != null ? finished : bitmapMainScreen;
    }

    /** The bitmap the emulator paints now (for the tests). */
    public Bitmap emulatorBitmap() {
        Bitmap b = Family.is42() ? null : frames.emulatorBitmap();
        return b != null ? b : bitmapMainScreen;
    }
}
