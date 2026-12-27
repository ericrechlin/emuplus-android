# Changelog: Emu42+ for Android

## 1.1

- Paste Stack recognizes calculator symbols and the minus sign. Each unsupported character becomes one question mark. On the HP 32SII, pasting 12″ leaves the registers alone. In 1.0 it entered 123.
- Paste Stack checks the grouping of digits and the exponent before treating text as a number. In 1.0 pasting 1,2,3 entered 123.
- HP-28S: Paste Stack reads a complex number such as (1.5, -2) or (−1,5;2,5) correctly. In 1.0 some spellings gave wrong parts.
- On the HP-28S, you can type a double quote to start a string on the phone keyboard or a connected keyboard, even with calculator Shift on. The photographic faceplate needs Photo Faceplates 1.1 for this key.
- The HP-20S accepts A through F from a connected keyboard in hexadecimal mode.
- The HP-27S faceplate fits its picture in Photo Faceplates 1.1.
- Adaptive faceplates of the HP 22S, 32S and 32SII: the 1 of the flags 0 to 3 has the weight and the spacing of its neighbors.
- When an HP-42S RAW file contains instructions the calculator does not recognize, you can choose whether to try loading it.
- Restoring a backup from another file leaves both files intact. Use Save As to name the restored calculator.
- Save As checks that the calculator can keep the full file address before writing.
- Load Object now warns you by default. Answering No turns off future warnings and opens the file picker.
- After a file that could not be opened, the calculator saves to its own file again. In 1.0 every later save was lost without a message.
- Saving is safe when the app or the phone stops in the middle of it: a complete copy is kept until the file is written, and is opened if the file is not whole. A save that does not reach the file is reported.
- A calculator that cannot be saved while the app is left, as when the phone's storage is full, keeps its file as it was. A message says so when you return to it.
- When Android ends the app behind a window such as Open or Save As, the calculator comes back as it was left. In 1.0 what was entered since the last save was lost.
- With Automatically Save Files off, what was entered since the last save stays when Android ends the app, or when dark mode or the font size is changed. Your file is only written when you save. In 1.0 the calculator came back as it was last saved.
- When the calculator cannot be saved to its file on leaving the app, Emu+ keeps a private copy and opens that at the next start.
- When the file does not show a save yet, or shows older contents again, as a slow online folder can, Close, New and Open wait: the calculator stays open, and you can try again, save it under a new name or close it.
- A file opened from a file manager or a mail comes into the open Emu+ window. The calculator that was open is saved first.
- The answer to a question or a file window only counts for the calculator it was asked for.
- A state file that another app has changed since it was opened, a sync app for example, is no longer overwritten when you leave Emu+. The open calculator goes on without a file, and a message offers to save it under a new name or to open the changed file.
- A calculator without a file that cannot be opened at the start, because the folder of its faceplate is missing for example, is set aside instead of being replaced by the next one. A message offers to try again or to save it as a file.
- Adaptive faceplates (.face files) open from a folder of your own.
- Leaving the app as the HP-10B switched off could freeze a save.
- HP-28S: leaving the app or saving no longer cuts into an operation that is about to end, such as Paste. The next Paste could otherwise clear the stack.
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
