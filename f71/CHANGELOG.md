# Changelog: Emu71+ for Android

## 1.1

- Paste uses the text you chose even if another app changes the clipboard. If it contains a zero character, Emu+ stops before typing the first line.
- Paste while a command was running could break the command off, a COPY to a drive for example, and leave the file incomplete, or the app stopped responding. Paste now writes only while the cursor blinks in a line, and otherwise says that nothing was pasted.
- Exporting a mounted disk includes changes that have yet to reach the disk image.
- The program or block of RAM chosen for export stays the same while you choose a file.
- Selecting Receive only in Doslink clears the input file selection.
- The app no longer ends when the calculator writes to an HP-IL drive image.
- The Adaptive faceplates have small, sharp corners.
- Keys typed on a new HP-71B before it shows Memory Lost are no longer lost.
- Load Program: when Android ends the app while the lines go in, the calculator is as it was before loading, and a message says so. In 1.0 half of the program was left, and a program that it replaced was gone.
- Add to Home screen: the picture of the calculator on the icon keeps its fine lines and is made in the full size of the home screen. Icons added before stay as they are until you add them again.

## 1.0

The first public version: the HP-71B in Emu+ for Android.

- The system ROM and the FORTH/Assembler, HP-IL and Math modules are included. Adaptive faceplates; Emu+ Photo Faceplates adds a photograph.
- Port Configuration plugs in modules and memory. HP-IL has disk images, a video display, and connections over TCP/IP.
- A Large Screen with a choice of size, keyboard layout and font.
- Load Program, HP-IL Drives and Doslink move programs and LIF disk images in and out of the calculator.
- Save As and Open use the same files as Emu71+ for Windows.
- An animated HP 82240B printer, key macros, copy of the screen, and a debugger with a disassembler.
- A connected keyboard and the keyboard of the phone type on the calculator.

Based on Emu71 for Android by Régis Cosnier and Emu71 for Windows by Christoph Gießelink. Faceplates by Eric Rechlin. HP-IL disc drive and video code adapted from ILPer and ILVideo80 by J-F Garnier and Christoph Gießelink. The debugger and the Adaptive faceplates are new compared with the original Android app.
