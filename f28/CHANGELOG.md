# Changelog: Emu28+ for Android

## 1.1

- HP-28C: a new or reset calculator with 64 KB no longer loses its stack and memory the first time the app is left or a file is saved.
- When 1.0 saved the HP-28C just before this loss, Emu+ can recover its stack and memory unless it had been reset after earlier use. Emu+ keeps the original first and offers to save it. If it cannot keep the original, it leaves the file alone and asks you to free space before trying again.
- The HP-28C can finish an interrupted operation when opening an older file. Pasting again could otherwise clear the stack.
- Paste Stack recognizes calculator symbols such as →, π, ≤ and the minus sign. Each unsupported character becomes one question mark. In 1.0 pasting 12″ could enter the number 123.
- You can type a double quote to start a string on the phone keyboard or a connected keyboard, even with calculator Shift on.
- Restoring a backup from another file leaves both files intact. Use Save As to name the restored calculator.
- Save As checks that the calculator can keep the full file address before writing.
- Load Object now warns you by default. Answering No turns off future warnings and opens the file picker.
- After a file that could not be opened, the calculator saves to its own file again. In 1.0 every later save was lost without a message.
- Saving is safe when the app or the phone stops in the middle of it: a complete copy is kept until the file is written, and is opened if the file is not whole. A save that does not reach the file is reported.
- A calculator that cannot be saved while the app is left, as when the phone's storage is full, keeps its file as it was. A message says so when you return to it.
- Adaptive faceplates (.face files) open from a folder of your own.
- Add to Home screen: the picture of the calculator on the icon keeps its fine lines and is made in the full size of the home screen. Icons added before stay as they are until you add them again.
- A file that may only be read, as from a mail or a chat, now opens, as a calculator that has no file yet. When a file cannot be opened, the message says so and no longer asks for a folder.

## 1.0

The first public version: the HP-28C in Emu+ for Android.

- The ROMs are included. Adaptive faceplates in a full and a compact layout; Emu+ Photo Faceplates adds a photograph.
- The HP-28C starts with 64 KB of RAM and ROM revision 1CC.
- Save As and Open use the same files as Emu28+ for Windows.
- An animated HP 82240B printer, key macros, copy of the screen and the stack, and a debugger with a disassembler.
- A connected keyboard and the keyboard of the phone type on the calculator.

Based on Emu28 for Android by Régis Cosnier and Emu28 for Windows by Christoph Gießelink and Sébastien Carlier. Faceplates by Eric Rechlin. The debugger and the Adaptive faceplates are new compared with the original Android app.
