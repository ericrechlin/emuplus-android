# Changelog: Emu28+ for Android

## 1.1

- Adaptive faceplates (.face files) open from a folder of your own.
- HP-28C: before a file that 1.0 left with part of its memory in the wrong place is put right, the original is kept in the app; the message offers to save it as a file.
- Add to Home screen: the picture of the calculator on the icon keeps its fine lines and is made in the full size of the home screen. Icons added before stay as they are until you add them again.
- A file that may only be read, as from a mail or a chat, now opens, as a calculator that has no file yet. When a file cannot be opened, the message says so and no longer asks for a folder.

## 1.0.1

- HP-28C: a new or reset calculator with 64 KB no longer loses its stack and memory the first time the app is left or a file is saved.
- HP-28C: a calculator that 1.0 saved just before this loss opens with its stack and memory, unless it had been reset after earlier use.
- After a file that could not be opened, the calculator saves to its own file again. In 1.0 every later save was lost without a message.
- Saving is safe when the app or the phone stops in the middle of it: a complete copy is kept until the file is written, and is opened if the file is not whole. A save that does not reach the file is reported.
- A calculator that cannot be saved while the app is left, as when the phone's storage is full, keeps its file as it was. A message says so when you return to it.

## 1.0

The first public version: the HP-28C in Emu+ for Android.

- The ROMs are included. Adaptive faceplates in a full and a compact layout; Emu+ Photo Faceplates adds a photograph.
- The HP-28C starts with 64 KB of RAM and ROM revision 1CC.
- Save As and Open use the same files as Emu28+ for Windows.
- An animated HP 82240B printer, key macros, copy of the screen and the stack, and a debugger with a disassembler.
- A connected keyboard and the keyboard of the phone type on the calculator.

Based on Emu28 for Android by Régis Cosnier and Emu28 for Windows by Christoph Gießelink and Sébastien Carlier. Faceplates by Eric Rechlin. The debugger and the Adaptive faceplates are new compared with the original Android app.
