# Changelog: The layer the four calculators share

## 1.1

### Keeping your work

- With **Automatically Save Files** off, Emu+ keeps your latest changes in the app when you leave it. They survive Android closing the app in the background or rebuilding the screen after a change to dark mode or the font size. Your state file changes only when you save.
- Before **Open...** replaces a calculator, Emu+ tries to keep a copy in case the new file won’t open. If there’s no room, choose **Cancel** to keep working. **Open without a copy** risks losing unsaved changes even if the other file fails to open.
- Opening a state from email or a file manager uses the existing Emu+ window. A delayed answer to a question or file picker applies only to the calculator that opened it. Your work survives Android closing the app while you choose a file.
- If a save fails, Emu+ tells you and tries to keep a private copy. If the file still shows an older version, for example in a slow cloud folder, Emu+ keeps the calculator open. Retry the save or use **Save As...** to choose a different file.
- **Restore Backup** asks before replacing the current calculator. Choose **Cancel** to keep your unsaved changes.
- If another app changes your state file, Emu+ leaves that file alone. Choose **Save As…** to keep your work under a new name or **Open That File** to see the other version.
- **Help** no longer closes the app when Android’s web view or a web browser isn’t available; it shows the text or the link’s address instead.
- If a calculator without a filename can’t reopen, for example because its faceplate folder is missing, Emu+ sets it aside. You can try again or save it to a file.

### Faceplates and printing

- On dot-matrix displays, strokes stay even as you zoom, with or without LCD pixel borders. The optional borders follow the dots more closely. Emu+ keeps your setting.
- Android leaves the built-in HP-28C faceplates out of automatic backups and device transfers. Emu+ installs them from the app.
- Emu+ remembers a faceplate change even before you first save the calculator to a file. **Add to Home Screen** creates a sharper shortcut icon. Add the shortcut again to update an older icon.
- **Emu+ Photo Faceplates 1.0** still works. Version 1.1 updates the HP-28, HP-20S and HP-21S keyboard mappings and corrects the HP-27S picture.
- Printouts shared with **Share Graphic** have a white background so the dots stay visible.

### Emu28+, Emu42+ and Emu48+

- You can open a read-only file, such as an email attachment, and save your changes under a new name. An interrupted save can also reopen as an unnamed recovery copy. Use **Save As...** to keep it.
- A failed open no longer prevents subsequent saves to the original file. **Save As...** checks that Emu+ can store the full file path before writing. Restoring a backup from a different file leaves both files intact.
- You can use Adaptive faceplates from your own KML folder. Include the referenced `.face` files.
- **Load Object...** explains that loading an object while the calculator is busy can cause data loss. **No** opens the file picker and turns off future warnings.
- **Paste Stack** recognizes calculator symbols and the minus sign. It checks digit grouping and exponents before treating text as a number. In 1.0, `12″` and `1,2,3` could both enter 123. Each unsupported character becomes one question mark on calculators that accept text. On the HP 32SII, pasting `12″` leaves the registers unchanged.
- The HP-28C, HP-28S and HP 48, 49 and 50 series recognize complex numbers such as `(1.5, -2)` and `(−1,5;2,5)`. Saving or leaving the app during a paste could cause the next paste to clear the stack. Emu+ now gives the calculator time to finish.
- On a slow phone, **Paste Stack** waits up to 10 seconds for a busy calculator. If nothing could be pasted, Emu+ always tells you, for example while a new HP 48 asks **Try To Recover Memory?**.

See the notes for [Emu28+](../f28/CHANGELOG.md), [Emu42+](../f42/CHANGELOG.md), [Emu48+](../f48/CHANGELOG.md) and [Emu71+](../f71/CHANGELOG.md) for individual models.

## 1.0

The first public version.

- The screen, touch, keyboard, sound, settings and saved files of the four calculators, on Régis Cosnier's Win32 layer for Android.
- Two fingers zoom the calculator and the printer. Each finger on the faceplate holds its own key.
- The calculator in use is kept when the app is closed, saved to a file or not.
- The animated HP 82240B printer, the debugger, and the home-screen shortcuts.
