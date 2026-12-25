# Changelog: Emu48+ for Android

## 1.1

- The annunciators of the shift keys and of alpha no longer flicker once when the key is pressed.
- Adaptive faceplates (.face files) open from a folder of your own.
- HP 48SX and 48GX: the app says so when the file of the port 2 card cannot be written.
- HP 49G, 49g+ and 50g with a Flash ROM file of your own: the calculator no longer restarts when it is saved. A calculator saved with 1.0 or 1.0.1 may restart once more the first time it is opened; the stack is then empty, variables are kept.
- HP 49G, 49g+ and 50g: Emu+ says so when your Flash ROM file cannot be written. The calculator is saved all the same.
- HP 38G: the display no longer goes blank for a moment when an entry begins.
- HP 48GX: DEL stands in the middle of its key on the Adaptive faceplates.
- Add to Home screen: the picture of the calculator on the icon keeps its fine lines and is made in the full size of the home screen. Icons added before stay as they are until you add them again.
- A file that may only be read, as from a mail or a chat, now opens, as a calculator that has no file yet. When a file cannot be opened, the message says so and no longer asks for a folder.

## 1.0.1

- After a file that could not be opened, the calculator saves to its own file again. In 1.0 every later save was lost without a message.
- Saving is safe when the app or the phone stops in the middle of it: a complete copy is kept until the file is written, and is opened if the file is not whole. A save that does not reach the file is reported.
- HP 49G, 49g+ and 50g with a Flash ROM file of your own: what you store in port 2 is kept when Android ends the app. In 1.0 it could be lost. The calculator can still restart when it is saved or opened; its screen is then empty, variables and port 2 are kept.
- A file address that is too long no longer ends the app.
- A calculator that cannot be saved while the app is left, as when the phone's storage is full, keeps its file as it was. A message says so when you return to it.

## 1.0

The first public version: the HP 38G, 39G, 39g+, 39gs, 40G, 40gs, 48SX, 48GX, 48gII, 49G, 49g+ and 50g in Emu+ for Android.

- The firmware is included. Adaptive faceplates for every model; Emu+ Photo Faceplates adds photographs. A calculator whose faceplate is not installed opens with another one of the same calculator.
- Save As and Open use the same files as Emu48+ for Windows.
- RAM cards for port 2 of the HP 48, the flash memory of the HP 49, and SD cards of the HP 49g+ and 50g.
- Serial port over a USB adapter; not tried with real hardware yet.
- An animated HP 82240B printer, key macros, copy of the screen and the stack, and a debugger with a disassembler.
- A connected keyboard and the keyboard of the phone type on the calculator.

Based on Emu48 for Android by Régis Cosnier and Emu48 for Windows by Sébastien Carlier and Christoph Gießelink. Faceplates by Eric Rechlin. The debugger and the Adaptive faceplates are new compared with the original Android app.
