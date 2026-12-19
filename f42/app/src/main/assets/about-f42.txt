EMU42+ FOR ANDROID

Emu42+ emulates the HP Pioneer calculators: the HP 10B, 14B, 17B, 17BII,
19BII, 20S, 21S, 22S, 27S, 28S, 32S, 32SII and 42S. It opens an HP 42S on
first launch. Every built-in model includes its ROM, so each calculator works
without downloading anything.


GETTING STARTED

- Open the navigation menu with the button at the top left, or by swiping in
  from the left edge.
- New... chooses another model and faceplate. Change KML Script... changes the
  faceplate of the current calculator without clearing its memory.
- Save As... keeps a named calculator state, Open... restores it, and Recent
  lists the last ones. Saved states are compatible with Emu42+ for Windows.
- Add to Home Screen creates a shortcut that opens the current faceplate.


FACEPLATES

- The application includes 82 Adaptive faceplates. Paired faceplates switch
  their artwork, LCD and keys when the device rotates.
- Install the Emu42+ Photo Faceplates application to add 15 photographic
  faceplates to New... and Change KML Script... It must come from the same
  source as Emu42+ (the same signing certificate).
- New... also accepts a folder of your own KML scripts and ROM files. File
  names in KML scripts are case-sensitive on Android.


SETTINGS AND TOOLS

- Settings: Fill Screen (otherwise the faceplate keeps its proportions),
  Stretch LCD Pixels (only with Fill Screen), Expand Key Hit Areas (on by
  default), sound volume, haptic feedback, background color, the printer model
  and macro speed.
- Edit: load and save objects, copy the screen or the stack, paste to the
  stack, reset the calculator, and save, restore or delete a backup.
- View: Show the Printer Simulator... and the virtual keyboard. To speed up
  printing, set the delay to 0 in the calculator's print options.
- Tool: record and play key macros, and the Debugger / Disassembler: run,
  stop and step through the calculator's code, inspect and edit registers and
  memory, and set code, memory and RPL breakpoints.
- Help shows the help of Emu42 for Windows. Its menus and dialogs differ from
  this application's.


LINKS

- Emu42 for Windows by Christoph Gießelink and Sébastien Carlier:
  https://hp.giesselink.com/emu42.htm
- The original Android port by Régis Cosnier: https://github.com/dgis/emu42android
- The Museum of HP Calculators forum: https://www.hpmuseum.org/forum/thread-12540.html
- HP calculator ROMs and documentation: https://www.hpcalc.org/


HISTORY OF THE ORIGINAL ANDROID PORT

Emu42+ builds on the Android port of Emu42 by Régis Cosnier. These are its
releases.

Version 2.8 (2026-09-26)

- Fix status bar and navigation bar colors (white on white) issue in light mode.
- Update from the original source code Emu42 version 1.33 from Christoph Gießelink.
- Add the possibility to use the Android virtual keyboard.


Version 2.7.1 (2026-07-02)

- Improve sound engine that fix CPU slowdown issue.


Version 2.6 (2025-11-21)

- Fix the settings "Hide the status/navigations bar".


Version 2.5 (2025-11-15)

- Updated source code with Emu42 version 1.32.
- Fix new UI constraints with Android 15.
- Increase Haptic feedback max duration.


Version 2.4 (2024-10-29)

- Update from the original source code Emu42 version 1.31 from Christoph Gießelink.


Version 2.3 (2024-06-16)

- Update from the original source code Emu42 version 1.30 from Christoph Gießelink.
- Fix a background issue for annunciators in the Win32 layer.
- Fix haptic feedback with Android 12 (API deprecation).


Version 2.2 (2022-11-05)

- Update from the original source code Emu42 version 1.29 from Christoph Gießelink (Copy/paste improvement).


Version 2.1 (2022-03-03)

- Allow to load RLE4, RLE8 and monochrome BMP images.
- Add "Real HP32S" and update "Christoph's Real HP32S" skins.
- Duplicate all the HP42S skins with 32KB of RAM (instead of the default 8KB).
- Optimize the number of draw calls when displaying the LCD pixel borders.


Version 2.0 (2022-02-02)

- Update the 32SII image.
- Add a first UI test.


Version 1.9 (2021-10-19)

- Display the graphic tab of the printer without antialiasing.
- Fix a crash about the Most Recently Used state files.
- Fix an issue with "Copy Screen".


Version 1.8 (2021-10-17)

- Add the KML scripts and the calculator images in the application.
- Remove unneeded code.


Version 1.7 (2021-10-12)

- Fix the upside down background of the LCD screen on high contrast (actually, fix a general top-down issue in the bitmap).
- Update from the original source code Emu42 version 1.27 from Christoph Gießelink.


Version 1.6 (2021-09-27)

- Show KML log on request.
- Update from the original source code Emu42 version 1.26 from Christoph Gießelink.
- Update the embedded help file "Emu42.html" to the latest version.


Version 1.5 (2021-04-07)

- Replaces the haptic feedback switch with a slider to adjust the vibration duration.
- Fix transparency issue (RGB -> BGR).
- Fix a printer issue from Christoph Gießelink's HP82240B Printer Simulator version 1.12.
- Fix the KML button Type 3 with a Background offset which was not display at the right location. But Type 3 does not work very well with Emu42.
- Fix a timer issue.
- Fix an issue which prevents to save all the settings (Save in onPause instead of onStop).
- The KML folder is now well saved when changing the KML script for a custom one via the menu "Change KML Script...".
- Fix an issue when the permission to read the KML folder has been lost.
- Allows pressing a calculator button with the right button of the mouse but prevents its release to allow the On+A+F key combination (with Android version >= 5.0).
- Update the embedded help file "Emu42.html" to the latest version.
- Open an external web browser when you click an external links in the Help.


Version 1.4 (2020-09-07)

- Update from the original source code Emu42 version 1.25 from Christoph Gießelink (which can read state file with KML url longer than 256 byte).
- If the KML folder does not exist (like the first time), prompt the user to choose a new KML folder.
- Move the KML folder in the JSON settings embedded in the state file because Windows cannot open the state file with KML url longer than 256 byte.
- Prevent to auto save before launching the "Open...", "Save As...", "Load Object...", "Save Object...", etc...
- Prevent app not responding (ANR) in NativeLib.buttonUp().
- In the menu header, switch the pixel format RGB to BGR when an icon of type BMP is defined in the KML script.


Version 1.3 (2020-05-24)

- Intercept the ESC keyboard key to allow the use of the BACK soft key.
- Add LCD pixel borders (not for Sacajawea and Bert).
- Add support for the dark theme.
- Remove the non loadable file from the MRU file list.
- Fix: Overlapping window source position when Background/Offset is not (0,0).
- Wrap the table of content in the former help documentation.
- Save the settings at the end of the state file.
- Fix: Copy screen not working with Sacajawea.
- Transform all child activities with dialog fragments (to prevent unwanted state save).
- Fix an issue with the numpad keys which send the arrow keys and the numbers at the same time.
- Fix a major issue which prevented to open a state file (with a custom KML script) with Android 10.
- Optimize the speed with -Ofast option.


Version 1.2 (2019-12-12)

- Update from the original source code Emu42 version 1.24 from Christoph Gießelink which supports HP10B, HP20S, HP21S too.
- Add option to prevent the pinch zoom.
- Prevent the white bottom bar when both options "Hide the status/navigation bar" and "Hide the menu button" are set (Github Fix: #9).
- Prevent the BACK/ESCAPE key to end the application only from a hardware keyboard (Github Fix: #10).
- Add the KML Icon if present in the navigation menu header (only support PNG or 32bits BMP in the ICO file).
- Add an optional overlapping LCD part stuck to the screen when swiping the 2 calc parts.
- Improve loading speed by caching the KML folder.
- Make the setting Layout/Auto Zoom by default.
- Support the transparency in the KML Global Color.
- Improve the New and Save menus.
- Sound volume can be adjusted by number by touching the number.


Version 1.1 (2019-07-11)

- Add the Ir printer simulator based on the Christoph Giesselink's HP82240B Printer Simulator for Windows.
- Add the macro support.
- Add a volume slider in the settings.
- Add a rotation option.
- Refactor the code for easier code sharing between Emu48, Emu42 and Emu71.
- Fix: Bad text characters when copy/paste the stack.
- Fix a crash with waveOutClose().
- Fix an issue with the Pan and zoom which was possible after closing the calc.
- Prevent the ESC key from leaving the application (Github Fix: #6).
- Map the keyboard DELETE key like it should (Github Fix: #6).
- Map the +, -, * and / keys catching the typed character instead of the virtual key (Github Fix: #6).
- Improve the swipe gesture.


Version 1.0 (2019-06-05)

- First public version available on the store. It is based on Emu42 version 1.22 from Christoph Gießelink.


LICENSES AND CREDITS

Emu42+ for Android is free software. You can redistribute it and/or modify it
under the terms of the GNU General Public License, version 2, as published by
the Free Software Foundation. It is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. The license text is in
COPYING.txt in the application package and in the source code.

The application may also be used under any later version of the GNU General
Public License. The complete source code is published with every release of this application.

- Emu42 for Windows: copyright Christoph Gießelink and Sébastien Carlier.
  GPL version 2 or later.
- The Android port and its Win32 compatibility layer: copyright Régis Cosnier.
  GPL version 2 or later.
- Emu42+ changes, the Android faceplate integration and the debugger: copyright
  the Emu42+ authors. GPL version 2 or later.
- The face parser and rasterizer, from Nonpareil+: copyright the Nonpareil+ authors.
  GPL version 2 or later.
- stb_truetype by Sean Barrett: public domain (Unlicense) or MIT.
- LodePNG: copyright Lode Vandevenne, zlib license.
- TeX Gyre Heros by B. Jackowski and J. M. Nowacki: the faceplate fonts are
  derived from it under the GUST Font License (calculators/GUST-FONT-LICENSE.txt
  and calculators/README-TeX-Gyre-Heros.txt).
- AndroidX and Material Components for Android: copyright The Android Open
  Source Project, Apache License 2.0 (LICENSE-Apache-2.0.txt).
- The faceplate artwork and photographs: Eric Rechlin's Real Calcs faceplates.

CALCULATOR ROMS

The ROM images of the HP calculators are copyrighted by Hewlett-Packard (HP).
