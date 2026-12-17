EMU48+ FOR ANDROID

Emu48+ emulates the HP 38G, 39G, 39g+, 39gs, 40G, 40gs, 48gII, 48GX, 48SX,
49G, 49g+, and 50g. It runs the Emu48+ 1.68 core, the same Saturn emulator
as Emu48+ for Windows, and it opens and saves the same state files
(.e38, .e39, .e48, .e49).

The firmware for every model is included, so each calculator works as soon
as it is created. The built-in faceplates are the Adaptive vector faces.
Install Emu48+ Photo Faceplates, signed with the same certificate, to add
the photographic faceplates to the chooser.


QUICK START

1. Open the navigation menu (slide from the left edge, or touch the menu
   button).
2. Touch New... and choose a calculator.
3. Use Save As... to keep the calculator in a state file and Open... to
   reopen it. Both use Android's document picker.

Emu48+ opens an HP 48GX the first time it starts.


FEATURES

- View > Change KML Script... switches faceplates, including the Photo
  faceplates when the companion is installed, and a KML script folder you
  choose yourself.
- View > Add to Home Screen creates a shortcut to the current faceplate.
- Tool > Debugger / Disassembler shows the Saturn registers, memory, and
  disassembly, with breakpoints and stepping.
- Tool > Manage SD Card (HP 49g+/50g)... creates, imports, selects, or
  ejects an SD card image. Images live in the app's private storage; save
  the calculator state to reopen it with the same image mounted.
- Tool > Create RAM Card (HP48)... and Manage Flash ROM (HP49)... manage
  port 2 and the 49-series flash memory.
- Settings control the display, sound, haptic feedback, and the serial
  port. Serial adapters work over USB OTG through usb-serial-for-android
  (https://github.com/mik3y/usb-serial-for-android).
- Help shows the Emu48 manual for Windows. Menus and dialogs differ on
  Android, but the calculator behavior is the same.


NOTES

- KML scripts in a folder you choose must use the exact upper and lower
  case of the file names they refer to.
- Android settings and app preferences are included in Android backups.
  Bundled faceplate copies and SD card images are not: the app recreates
  the faceplates, and SD card images are too large for Android backups.
  Keep your own copies of state files and SD card images.
- To speed up printing, set the delay to 0 in the calculator's print
  options.


FIRMWARE

The calculator ROM images are copyrighted by HP. The ROM images are not
covered by the GPL.


LICENSE

Emu48+ for Android is free software, distributed under the GNU General
Public License, version 2 or (at your option) any later version
(GPL-2.0-or-later). The USB serial
driver is under the MIT license. The source code is available from the
same place you obtained the app.

KML scripts, faceplate images, and fonts are copyrighted by their authors
and carry their own licenses: the SIL Open Font License for Bezel Sans and
the Real 49G Legends fonts (derived from Jost), and the GUST Font License
for the Heros fonts (derived from TeX Gyre Heros).


CREDITS

- Emu48 for Windows: Sébastien Carlier and Christoph Giesselink
  (https://hp.giesselink.com/emu48.htm)
- Emu48+ for Windows: Eric Rechlin and Cyrille de Brébisson
  (https://www.hpcalc.org/details/6523)
- Emu48 for Android 3.2, the Android window and input layer:
  Régis Cosnier (https://github.com/dgis/emu48android)
- Faceplates: Eric Rechlin's Real faceplates and the KML authors named in each script
- SHA-256: Brad Conte (public domain)
