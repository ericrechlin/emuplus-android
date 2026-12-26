# Changelog: Emu42+ for Android

## 1.1

- Paste Stack recognizes calculator symbols and the minus sign. Each unsupported character becomes one question mark. On the HP 32SII, pasting 12″ leaves the registers alone. In 1.0 it entered 123.
- The HP-28S finishes interrupted operations when reopening older files. Paste Stack checks the grouping of digits and the exponent before treating text as a number.
- On the HP-28S, you can type a double quote to start a string on the phone keyboard or a connected keyboard, even with calculator Shift on. The photographic faceplate needs Photo Faceplates 1.1 for this key.
- The HP-20S accepts A through F from a connected keyboard in hexadecimal mode.
- The HP-27S faceplate fits its picture in Photo Faceplates 1.1.
- Stack and Registers distinguishes unused statistics registers from sums of zero on the HP 32SII.
- Leaving the app as the HP-10B switched off could freeze a save.
- When an HP-42S RAW file contains instructions the calculator does not recognize, you can choose whether to try loading it.
- Restoring a backup from another file leaves both files intact. Use Save As to name the restored calculator.
- Save As checks that the calculator can keep the full file address before writing.
- Load Object now warns you by default. Answering No turns off future warnings and opens the file picker.
- After a file that could not be opened, the calculator saves to its own file again. In 1.0 every later save was lost without a message.
- Saving is safe when the app or the phone stops in the middle of it: a complete copy is kept until the file is written, and is opened if the file is not whole. A save that does not reach the file is reported.
- A calculator that cannot be saved while the app is left, as when the phone's storage is full, keeps its file as it was. A message says so when you return to it.
- Adaptive faceplates (.face files) open from a folder of your own.
- HP 10B: the display no longer goes blank for a moment while keys are typed.
- Add to Home screen: the picture of the calculator on the icon keeps its fine lines and is made in the full size of the home screen. Icons added before stay as they are until you add them again.
- A file that may only be read, as from a mail or a chat, now opens, as a calculator that has no file yet. When a file cannot be opened, the message says so and no longer asks for a folder.

## 1.0

The first public version: the HP-10B, 14B, 17B, 20S, 21S, 22S, 27S, 28S, 32S and 42S and the HP 17BII, 19BII and 32SII in Emu+ for Android.

- The ROMs are included. Adaptive faceplates for every model; Emu+ Photo Faceplates adds photographs.
- Save As and Open use the same files as Emu42+ for Windows.
- Stack and Registers shows and edits the numbers of the HP-42S and HP 32SII.
- An animated HP 82240B printer, key macros, copy of the screen and the stack, and a debugger with a disassembler.
- A connected keyboard and the keyboard of the phone type on the calculator.

Based on Emu42 for Android by Régis Cosnier and Emu42 for Windows by Christoph Gießelink and Sébastien Carlier. Faceplates by Eric Rechlin. The debugger and the Adaptive faceplates are new compared with the original Android app.
