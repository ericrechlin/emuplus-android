# Large Screen in Emu Web

Emu Web already routes keyboard input to the calculator in `web/app.js`.
The handler guards dialogs, editable targets, Alt and Meta, matches
legacy numeric DOM key codes against the KML map, and tracks keys through
keyup and blur. The HP-71 web target currently substitutes an open TCP/IP
loop in `targets/emu71/emu-web-tcpip.c`.

## Keyboard capture

A headed Chromium session on Linux received trusted, cancelable keydown
events for all F1–F12 keys, both unmodified and with Shift, with focus on a
canvas that canceled the default action. Ctrl+F4 closed the tab before the
DOM received it. Ctrl+T opened a tab. These are browser-level shortcuts.
The original DOS function-key table uses Shift. Ctrl is used for editing
commands and recovery. Other browsers, operating systems, focus states,
and function-key firmware can reserve additional combinations. Keep
the full keyboard available and provide interactive DOS legends and
alternate assignable inputs in the collapsed views.

## Implementation plan

1. Compile the portable ILVideo80 device and display files, the shared
   HP-IL base, and `TERMINAL.C` for keyboard translation. See the
   [video boundary](hp-il-devices.md#video-boundary). Initialize the
   device when the active KML enables it. Replace the open-loop stub with
   a local controller loop and route its frames through the internal
   device chain.
2. Add terminal options to the HP-71 KML/face bridge. Pass terminal
   snapshots or a serial number plus grid data to the shared face renderer.
   Use the same artwork, crop heights, indicator strip and font atlas.
   Persist screen size, layout and font alongside the other web preferences.
   Read selected local TTF/OTF files through the existing file input and
   virtual filesystem.
3. Keep the KML keyboard path and add the DOS adapter before its numeric
   lookup. Translate `KeyboardEvent.code` for F-keys and navigation, and
   use `KeyboardEvent.key` for the layout-aware printable character.
   Feed modifiers and that normalized key to `TerminalDosKey`. Turn its
   result into calculator key-down and key-up events using the same key
   IDs and shift sequence as the desktop. Remember the resolved action
   by physical code until release. Consume only mapped events while the
   calculator owns focus, and release on blur, modal open and model change.
4. Offer a focusable legend button for every DOS action and a remappable
   alternate binding for reserved shortcuts. Treat keyboard lock, where
   available in fullscreen, as a convenience. Verify both paths using
   native input in Chromium, Firefox and Safari. Include shortcut behavior
   when the calculator is focused, when a dialog is open, after focus loss,
   and with several tabs. Replay DISPLAY IS, LIST and cursor addressing
   against the same ROM and screen sizes as on Windows.

[Emu71/DOS source and manual](https://www.jeffcalc.hp41.eu/emu71/index.html)
[Chrome keyboard shortcuts](https://support.google.com/chrome/answer/157179)
[Keyboard Lock](https://developer.mozilla.org/en-US/docs/Web/API/Keyboard/lock)
