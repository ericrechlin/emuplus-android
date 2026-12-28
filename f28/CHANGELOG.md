# Changelog: Emu28+ for Android

## 1.1

- A new or reset HP-28C with 64 KB of RAM keeps its stack and variables the first time you save it or leave the app.
- If 1.0 saved part of memory in the wrong place, Emu+ keeps the original before opening the file. Choose **Save original** to keep your own copy. Version 1.1 can’t recover missing stack entries or variables.
- In 1.0, **Paste Stack** and **Load Object...** could damage the stack when the HP-28C was short of free memory. Emu+ now leaves the stack as it is and tells you. Run `MEM`, which makes the calculator free unused memory, then try again.
- Type a double quote on the phone’s keyboard or a connected keyboard to start a string, even with calculator Shift on.

See also [changes shared by the Android emulators](../shared/CHANGELOG.md).

## 1.0

The first public version: the HP-28C in Emu+ for Android.

- The ROMs are included. Adaptive faceplates in a full and a compact layout; Emu+ Photo Faceplates adds a photograph.
- The HP-28C starts with 64 KB of RAM and ROM revision 1CC.
- Save As and Open use the same files as Emu28+ for Windows.
- An animated HP 82240B printer, key macros, copy of the screen and the stack, and a debugger with a disassembler.
- A connected keyboard and the keyboard of the phone type on the calculator.

Based on Emu28 for Android by Régis Cosnier and Emu28 for Windows by Christoph Gießelink and Sébastien Carlier. Faceplates by Eric Rechlin. The debugger and the Adaptive faceplates are new compared with the original Android app.
