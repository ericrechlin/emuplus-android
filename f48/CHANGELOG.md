# Changelog: Emu48+ for Android

## 1.1

- On an HP 48GX or 48SX, Emu+ asks before changing a card, even a blank one. The restart clears the stack and can lose variables on a merged card.
- Paste Stack recognizes calculator symbols such as →, π, ≤ and the minus sign. Each unsupported character becomes one question mark. In 1.0 pasting 12″ could enter the number 123.
- Paste Stack checks the grouping of digits and the exponent before treating text as a number. In 1.0 pasting 1,2,3 entered 123.
- Saving or opening a calculator during a clock read could restart it and clear its stack or history, even during a keystroke. Emu+ now waits for a calculator that is about to rest, and leaves the clock of a running program alone: it is set the next time you leave the app while the calculator rests.
- Leaving the app or saving no longer cuts into an operation that is about to end, such as Paste. The next Paste could otherwise clear the stack.
- Restoring a backup from another file leaves both files intact. Use Save As to name the restored calculator.
- Save As checks that the calculator can keep the full file address before writing.
- Load Object now warns you by default. Answering No turns off future warnings and opens the file picker.
- HP 49G, 49g+ and 50g with a Flash ROM file of your own: what you store in port 2 is kept when Android ends the app, and the calculator no longer restarts when it is saved. It may restart once when it is opened after the first object was stored in port 2; the stack is then empty, variables are kept.
- After a file that could not be opened, the calculator saves to its own file again. In 1.0 every later save was lost without a message.
- Saving is safe when the app or the phone stops in the middle of it: a complete copy is kept until the file is written, and is opened if the file is not whole. A save that does not reach the file is reported.
- A file address that is too long no longer ends the app.
- A calculator that cannot be saved while the app is left, as when the phone's storage is full, keeps its file as it was. A message says so when you return to it.
- A state file that another app has changed since it was opened, a sync app for example, is no longer overwritten when you leave Emu+. The open calculator goes on without a file, and a message offers to save it under a new name or to open the changed file.
- A calculator without a file that cannot be opened at the start, because the folder of its faceplate is missing for example, is set aside instead of being replaced by the next one. A message offers to try again or to save it as a file.
- The annunciators of the shift keys and of alpha no longer flicker once when the key is pressed.
- Adaptive faceplates (.face files) open from a folder of your own.
- The HP 48SX and HP 48GX save changes to a Port 2 card before making it read-only. If writing fails, Emu+ reports it and keeps the calculator and card open so you can try again.
- HP 49G, 49g+ and 50g: Emu+ says so when your Flash ROM file cannot be written. The calculator is saved all the same.
- HP 49G, 49g+ and 50g: when your Flash ROM file cannot be written, port 2 is no longer lost when the calculator is closed, another one or another faceplate is opened, a backup is restored or Android ends the app. Emu+ keeps it and offers to save it as a new Flash ROM file.
- HP 49G, 49g+ and 50g: a backup does not include the Flash ROM. Restoring one now leaves port 2 as it is and says so.
- HP 38G: the display no longer goes blank for a moment when an entry begins.
- HP 48GX: DEL stands in the middle of its key on the Adaptive faceplates.
- Add to Home screen: the picture of the calculator on the icon keeps its fine lines and is made in the full size of the home screen. Icons added before stay as they are until you add them again.
- A file that may only be read, as from a mail or a chat, now opens, as a calculator that has no file yet. When a file cannot be opened, the message says so and no longer asks for a folder.

## 1.0

The first public version: the HP 38G, 39G, 39g+, 39gs, 40G, 40gs, 48SX, 48GX, 48gII, 49G, 49g+ and 50g in Emu+ for Android.

- The firmware is included. Adaptive faceplates for every model; Emu+ Photo Faceplates adds photographs. A calculator whose faceplate is not installed opens with another one of the same calculator.
- Save As and Open use the same files as Emu48+ for Windows.
- RAM cards for port 2 of the HP 48, the flash memory of the HP 49, and SD cards of the HP 49g+ and 50g.
- Serial port over a USB adapter; not tried with real hardware yet.
- An animated HP 82240B printer, key macros, copy of the screen and the stack, and a debugger with a disassembler.
- A connected keyboard and the keyboard of the phone type on the calculator.

Based on Emu48 for Android by Régis Cosnier and Emu48 for Windows by Sébastien Carlier and Christoph Gießelink. Faceplates by Eric Rechlin. The debugger and the Adaptive faceplates are new compared with the original Android app.
