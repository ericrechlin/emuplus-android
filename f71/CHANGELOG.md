# Changelog: Emu71+ for Android

## 1.1

### Pasting and loading programs

- If a pasted command leaves a result on the display instead of the prompt, Emu+ shows that result and stops before the next line.
- **Paste Stack** uses the text you selected, even if another app changes the clipboard. It checks for unsupported characters before typing. A single line goes at the blinking cursor. For multiple lines, start at an empty prompt. Emu+ enters each line separately with END LINE and tells you where it stopped if a line fails.
- **Paste Stack** and **Load Program…** wait for the calculator to be ready. This avoids interrupting commands such as `COPY` and `WAIT`. On a busy device, Emu+ gives the calculator time to register END LINE and ATTN before releasing each key.
- Before loading a program or pasting multiple lines, Emu+ tries to keep a copy of the calculator. If it can’t, it asks whether to continue. If Android closes the app during entry, Emu+ can reopen the copy and explain what happened. With **Automatically Save Files** off, Emu+ uses private storage and leaves your state file alone.
- When you cancel a paste or a program load, the dialog stays open until the calculator finishes the current line.

### Calculator and disks

- A program in `WAIT` can finish its delay after you save the calculator or reopen it. A new calculator starts with the device’s date and accepts keys typed before it displays Memory Lost.
- If Android closes Emu+ just after the HP-71B finishes saving, the next start opens the completed save instead of the previous one.
- Writing to an HP-IL disk image no longer crashes the app. Exporting a mounted disk includes changes still waiting to be written. The program or RAM block selected for export stays selected while you choose a file.
- Choosing **Receive only** in Doslink clears the input file selection.
- You can leave the app while the HP-71B Large Screen changes size. Emu+ finishes the change before saving and closing the calculator.
- The Adaptive faceplates have sharper corners.
- In landscape, the keyboard shading of the Adaptive faceplates no longer shows two thin dark lines.

See also [changes shared by the Android emulators](../shared/CHANGELOG.md).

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
