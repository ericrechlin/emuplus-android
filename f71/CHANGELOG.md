# Changelog: Emu71+ for Android

## 1.1

- Paste uses the text you chose even if another app changes the clipboard. If it contains a zero character, Emu+ stops before typing the first line.
- Paste while a command was running could break the command off, a COPY to a drive for example, and leave the file incomplete, or the app stopped responding. Paste now writes only while the cursor blinks in a line, and otherwise says that nothing was pasted.
- Paste of several lines, a program for example: each line is entered with END LINE. In 1.0 they were joined into one line, and what was too much was lost without a message. A line that cannot go in is told, and so is a character that the HP-71B does not have, a curly quote for example.
- Paste and Load Program hold END LINE until the calculator has had time to see it, also on a busy phone.
- A program in WAIT now finishes its delay after you leave the app and come back, also when Android has closed the app meanwhile.
- A new HP-71B has the date of the phone at once. In 1.0 it showed 00/01/01 at first.
- Exporting a mounted disk includes changes that have yet to reach the disk image.
- The program or block of RAM chosen for export stays the same while you choose a file.
- Selecting Receive only in Doslink clears the input file selection.
- The app no longer ends when the calculator writes to an HP-IL drive image.
- The Adaptive faceplates have small, sharp corners.
- Keys typed on a new HP-71B before it shows Memory Lost are no longer lost.
- Load Program: when Android ends the app while the lines go in, the calculator is as it was before loading, and a message says so. In 1.0 half of the program was left, and a program that it replaced was gone.
- Load Program no longer breaks off a command that waits, as in WAIT, when it cannot load at the moment.
- A calculator that cannot be saved while the app is left or after Load Program, as when the phone's storage is full, keeps its file as it was, and a message says so. In 1.0 nothing was said.
- When Android ends the app behind a window such as Open or Save As, the calculator comes back as it was left. In 1.0 what was entered since the last save was lost.
- With Automatically Save Files off, what was entered since the last save stays when Android ends the app, or when dark mode or the font size is changed. Your file is only written when you save. In 1.0 the calculator came back as it was last saved.
- When the calculator cannot be saved to its file on leaving the app, Emu+ keeps a private copy and opens that at the next start.
- When the file does not show a save yet, or shows older contents again, as a slow online folder can, Close, New and Open wait: the calculator stays open, and you can try again, save it under a new name or close it.
- A file opened from a file manager or a mail comes into the open Emu+ window. The calculator that was open is saved first.
- The answer to a question or a file window only counts for the calculator it was asked for.
- A state file that another app has changed since it was opened, a sync app for example, is no longer overwritten when you leave Emu+. The open calculator goes on without a file, and a message offers to save it under a new name or to open the changed file.
- A calculator without a file that cannot be opened at the start, because the folder of its faceplate is missing for example, is set aside instead of being replaced by the next one. A message offers to try again or to save it as a file.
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
