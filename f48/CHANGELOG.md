# Changelog: Emu48+ for Android

## 1.1

### Memory and display

- Saving or opening a calculator during a clock read could clear the stack or history. Emu+ now waits briefly for the calculator to finish. If a program is still running, Emu+ leaves its clock alone until the next pause at rest.
- Turning the device leaves the clock alone while the debugger has stopped the calculator. On an HP 38G with 64 KB, Emu+ sets the clock in the correct part of memory.
- After an update, Emu+ removes old copies of built-in faceplates when the same files are available in the new package.
- An unusually long file path no longer crashes the app.
- The HP 38G display no longer flashes blank when you start an entry. The Shift and Alpha indicators no longer flicker when you press their keys. The HP 48GX Adaptive faceplates have a centered DEL label.
- On the HP 38G in landscape, the Compact view of the Adaptive faceplate no longer shows the triangle above the name.

### HP 48SX and 48GX RAM cards

- Emu+ asks before a card change restarts the calculator. The restart clears the stack and can erase variables on a merged card. Cancel and save your work first.
- Emu+ writes changes to a Port 2 card before making it read-only. If the write fails, the card stays in place so you can try again. Emu+ reports when it can’t keep the card with the calculator.
- Emu+ keeps a private copy until the card file reflects your changes. If another app changed the file first, you can save your card under a different name.
- If you choose **No** when asked to save, another calculator using the same card opens it without the discarded changes.

### HP 49G, 49g+ and 50g with a custom Flash ROM

- Saving the calculator or changing the faceplate keeps the stack. After you first store an object in Port 2, reopening the calculator can still cause one restart. This clears the stack but keeps your variables.
- Emu+ keeps Port 2 when Android closes the app. If the Flash ROM file can’t be written, Emu+ warns you and offers to save Port 2 in a new Flash ROM file. Save it before continuing. Without room for a private copy, changes can be lost.
- **Restore Backup** explains that backups exclude the Flash ROM. Restoring a backup leaves Port 2 as it is.
- If another app changes your Flash ROM file, Emu+ leaves that file alone and offers to save your changes in a new file.

See also [changes shared by the Android emulators](../shared/CHANGELOG.md).

## 1.0

The first public version: the HP 38G, 39G, 39g+, 39gs, 40G, 40gs, 48SX, 48GX, 48gII, 49G, 49g+ and 50g in Emu+ for Android.

- The firmware is included. Adaptive faceplates for every model; Emu+ Photo Faceplates adds photographs. A calculator whose faceplate is not installed opens with another one of the same calculator.
- Save As and Open use the same files as Emu48+ for Windows.
- RAM cards for port 2 of the HP 48, the flash memory of the HP 49, and SD cards of the HP 49g+ and 50g.
- Serial port over a USB adapter; not tried with real hardware yet.
- An animated HP 82240B printer, key macros, copy of the screen and the stack, and a debugger with a disassembler.
- A connected keyboard and the keyboard of the phone type on the calculator.

Based on Emu48 for Android by Régis Cosnier and Emu48 for Windows by Sébastien Carlier and Christoph Gießelink. Faceplates by Eric Rechlin. The debugger and the Adaptive faceplates are new compared with the original Android app.
