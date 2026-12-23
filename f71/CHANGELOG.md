# Changelog

All notable changes to Emu71+ for Android. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versions follow RELEASING.md.

## [Unreleased]

- **Port Configuration > Save** changes the modules of a running HP-71B again. It switches the HP-71B off for this, with the key Shift of a PC keyboard as [f], and with the newer key maps Shift is no longer [f]: the HP-71B stayed on, and after about 20 seconds Save gave up. Save now presses the keys of the HP-71B itself, and waits longer for a busy one. If the HP-71B still does not switch off, a message says so and Port Configuration stays open with your changes; before, they were dropped.
- **Faceplates:** when the photo package was removed while the HP-71B showed a photo faceplate, the list offered the faceplates of all the other calculators as well.
- **HP-IL over TCP/IP** connects to a device or program on another machine again. The app gave each connection up before it could come about; only one on the same phone sometimes worked.
- **Sound:** a crash was possible when one tone ended while the next one was added.
- **Large Screen font:** choosing a file that is not a font no longer replaces the custom font in use.
- **HP-IL drives:** a disk image that was ejected, or replaced by another one, can be attached again: choose the drive, then Images used before. Until now it stayed inside the app out of reach.
- **Settings** changed after Android had to restore the app with the settings open take effect at once. They were stored, but used only after the next start.
- **Connecting or removing a keyboard** no longer restarts the calculator, which stopped it for a moment and closed an open window.
- **F1 to F5 on a connected keyboard** press the keys the KML script names, as in the Windows program: f, g, RUN, f RUN (SST) and f ON (OFF). In the Large Screen with the PC keyboard they stay PC keys.
- **The calculator is no longer darker** when the app is started with a connected keyboard: Android drew its gray mark for the focus over all of it.
- **Keys of a connected keyboard** go straight to the calculator, before the on-screen keyboard: while that one was starting, two keys could change places, and Esc did not reach the calculator.
- **The clock** of the calculator no longer goes late when the phone is busy. The timer makes up such delays, but every 128 seconds it forgot what was still missing. A delay of more than a minute is made up as well, all at once as soon as the HP-71B waits for a key.
- The two HP-IL time limits in the settings no longer show a value below their minimum (100 ms and 1000 µs).
- **"Open..." with a file of another calculator** (28, 42, 48 or 71) opens it in that calculator. A file that is no saved calculator, cannot be read or is damaged leaves the open calculator as it is; before, it was closed.
- **Included modules:** this app includes three HP-71B plug-in modules, the HP 82401A HP-IL Interface, the HP 82441A FORTH/Assembler ROM and the HP 82480A Math Pac. The other modules named under 1.20.20.1 below are not in it; you can load your own module image files in Port Configuration.
- The calculator core and the Adaptive faceplates are those of Emu71+ 1.20.0.0 for Windows.
- The photo faceplates for all four calculators come in one package, Emu+ Photo Faceplates.
- The ROM notices say that the ROM images are copyright by HP and that HP has allowed their distribution for decades.
### Changed
- **Settings has two parts**: what holds for all calculators, and what is saved in this calculator's state file. Hide the status bar, Hide the navigation bar and Hide the button menu are now in the first part: one choice for all calculators. What an older state file says about these three is ignored, so choose them once more.
- The ON legend has one style on every Adaptive faceplate: bold, and the same size relative to its key.

### Fixed
- New makes a new calculator also when you choose the model that is open.
- The calculator in use, or the one you opened last, stays when Android builds the screen anew (dark theme, a keyboard, a new font size). Before, the file or the new calculator the app was started with could take its place.
- The app no longer crashes when that happens with the printer screen open.
- Reset to default settings holds: the old values came back with the next start.
- Hardware keyboard: a key no longer stays down when Shift is let go before it.
- Hardware keyboard: the first key typed after the start no longer stays down and repeats when the soft keyboard is just starting.
- Hardware keyboard: far fewer keys are lost when the device is busy. A key now stays down until the HP-71B has read it, for up to 2 seconds. Keys of a hardware and of a soft keyboard stay in the order they were typed.
- Saving over a longer file (a program, an object, a macro) no longer leaves the end of the old file.
- A home-screen shortcut goes on with the calculator that was open last when it has that faceplate, instead of starting an empty one.
- **A calculator you never saved is no longer lost** when Android closes the app in the background: it is there again, unsaved as before, the next time you start the app.
- Everything outside the calculator's case is transparent on every faceplate: the rounded corners no longer show a black rectangle, and the app's light or dark theme shows through behind the case.
- Closing the calculator and opening it again at once no longer crashes the app.
- **The corners and the display no longer flash while you type fast.** The emulator paints the calculator in steps and the screen could show it half painted: the corners of a rounded face flashed in the face's transparent color and the display went blank for a moment. The screen now shows only finished pictures, taken between two repaints.
- **The side menu opens from the left edge in gesture navigation.** Android's Back gesture took an edge swipe that started within about 20 dp of the left edge and sent the app to the home screen. The middle of the left edge now belongs to the app.
- **Sloppy touches no longer pan or zoom the faceplate.** Pinching needs a clear change in the distance between the fingers (more if both fingers are on keys). The double-tap-slide needs a still first tap, a second touch close to it and a clear slide. Panning needs a clear movement, a little more right after a key is released. A zoom starts from the current zoom with no jump. Typing with two thumbs and key presses that drift a little now leave the view alone. The movable LCD follows the same rules. Opening the side menu is unchanged.
- Closing a calculator could hang, waiting forever for the emulation to stop, when it was not in the debugger.
- Opening or closing a calculator no longer crashes when Android runs the HP-71B timer late (seen on a busy Android 15 emulator), and a quick restart no longer leaves the timers running at double speed.
- **A key held with one finger** stays down while other keys are tapped with another finger, until its own finger lifts: hold a shift key and tap keys. Lifting the other finger released the held key too, and a finger that lifted could release another finger's key. Each finger now holds its own key (`TouchKeys` in the shared layer); its core gains `KmlButtonAt` and `KmlReleaseButton`, as Emu71+ `a066d8f` has them.
- HP-IL mount and export keep the selected drive and read-only choice when Android recreates the activity during file selection.
- The face chooser skips incomplete custom KML scripts and uses the filename when a title is missing.
- Port Configuration installs the image checked by Apply even if the file becomes unavailable before Save.
- Port Configuration reports failed independent RAM transfers and keeps existing RAM intact on incomplete reads.
- Export LIF preserves SECURE and PRIVATE flags and allocates disk space for empty files.
- Load Program and HP-IL mounting keep same-named files separate. Loading another program leaves mounted images available for export.
- If part of a bundled module fails to load, Port Configuration removes the other parts of that selection.
- Port Configuration waits for the HP-71B to finish switching off before changing modules. A timeout leaves the ports unchanged.
- Background autosave keeps the calculator paused while Port Configuration is open.
- **Shared Android layer** `d2fc7fd` (was `682a4ca`), with its fixes: opening a state file can no longer override the app's own settings; the 82240A printer stays in Roman 8 and its self-test names the model; printing past the end of the paper no longer crashes; a truncated RLE faceplate is rejected; a full breakpoint list is kept; 4-bit bitmap faceplates get their right colors; closing a calculator could crash when a worker thread released its message queue.

## [1.20.0.0-preview21] - 2026-12-11

The core is Emu71+ 1.20.20 (`4409dfb`), as in 1.20.20.1, with the face renderer's new license notice and the hyphenated titles in its documentation (`619d829`).

### Changed
- **License:** the app is now distributed under GPL version 2 or (at your option) any later version. The face renderer is now licensed under these terms too (core `619d829`: only its license notices change).
- **Faceplate titles** spell the model as the model list does: HP-71B. For example "Eric's Real HP-71B, Adaptive".
- **Version:** the version names the public release it leads to, followed by the preview number: this is 1.20.0.0-preview21 (versionCode 1200000021), and the first public release will be 1.20.0.0. The previous preview was 1.20.20.1. The release tag is `plus-1.20.0.0-preview21`; earlier previews keep their tags. See RELEASING.md.
- **About** no longer has the sentence about the ROM statement and its link. `ROMS-NOTICE.txt` keeps the statement.

### Fixed
- **KML:** a `Zoom` after a `Zoomxy` in the same Lcd block sets both axes again, as in Emu71. The screen was as wide as the `Zoom` asked but kept the height the `Zoomxy` gave it.
- **Port Configuration:** the title bar (back, Port Configuration, MODULES and Save) lay under the status bar and the camera cutout on Android 15 and later, which draw apps edge to edge. It now starts below them, in portrait and landscape, as the other screens do. MODULES fits as a toolbar action on a phone in portrait.

### Removed
- **Import LIF…** is gone from the drawer: Edit › Load Program loads LIF files. Export LIF stays.
- Compatibility with earlier test builds (shared layer `common/` at `d69d5e6`): a home-screen face shortcut pinned before 2026-12-04 is no longer rewritten to carry its full title, and the first-launch preference of early Emu71+ builds is no longer kept out of the settings saved with a calculator.

## [1.20.20.1]

The core is Emu71+ 1.20.20 (`4409dfb`), as in 1.20.20.0.

### Added
- **Port Configuration > Modules** lists the 19 included HP-71B plug-in modules by name and adds the one you choose to the port; Save plugs it in. A module with a hard-wired part (the FORTH/Assembler ROM, the HP-41 Translator Pac) gets both parts at once, set up as the Emu71 manual says, and the HP-IL Interface is added as an HP-IL module. The list of the port names each module, and so does the ROM file list of Browse. The modules, as in emu-web:
  - from hpcalc.org: HP 82401A HP-IL Interface, HP 82441A FORTH/Assembler ROM, HP 82480A Math Pac (included before, now by name);
  - from Sylvain Côté's HP-71 Compendium: HP 5061-7246 Diagnostic ROM (Port 1 only: it replaces the system ROM and shows HP's SELECT TEST menu; with Port 1 emptied, ON brings the HP-71B back), HP 5953-5622 Demonstration ROM, HP 82479A Data Acquisition Pac, HP 82481A Circuit Analysis Pac, HP 82482A Finance Pac, HP 82483A Surveying Pac, HP 82484A Curve Fitting Pac, HP 82485A Text Editor, HP 82488A Data Communications Pac, HP 82489A AMPI Statistics Library, HP 82490A HP-41 Translator Pac, CMT Tools and Zengrange Zenwand;
  - from J-F Garnier's site: JPC ROM Version F, Joe Horn's Symbolix ROM and Scott Adams's Pirate Adventure ROM.

  `ROMS-NOTICE.txt` and `doc/bundled-roms.md` give each image's source and SHA-256.

### Changed
- **Port Configuration > Save** changes modules the way the Emu71 manual asks: a running HP-71B is switched off first ([f]OFF, with ATTN if it is busy), the modules change while it is off, and it is switched on again to configure them. Before, Save changed the modules under a running calculator, which then reported "Module Pulled"; after the Zengrange Zenwand, the JPC ROM then failed with `ERR:Insufficient Memory`. If the calculator does not switch off (a program that ignores OFF), Save says so and leaves the ports unchanged.

### Fixed
- **Large Screen:** when only the screen of the HP-IL video device or its cursor changes, the app repaints the glass alone instead of the whole calculator, which it did several times a second while the calculator wrote to the screen. On a software-rendered emulator a repaint went from about 130 ms to about 50 ms, so the app's main thread is less busy. Any other change still repaints everything.

## [1.20.20.0]

The core is Emu71+ 1.20.20 (`4409dfb`).

### Added
- **View > Rotate Calculator** shows the other layout of a faceplate that has both a portrait and a landscape one. Only the calculator turns: the phone, its status and navigation bars and the menu stay as they are. The choice is saved with the calculator. Rotating back to the layout that matches the phone's orientation lets the calculator follow the phone again.
- **Doslink > Clear pointer** does what the C button of ILPer's DOSLINK does: the next COPY :DOSLINK reads the input file again from its start, and the next COPY ... TO :DOSLINK starts the output file over. Without it, a file that was read once could not be read again.

### Changed
- When there is no calculator to open, on the first launch or after Close, Emu71+ starts the HP-71B with the **Adaptive 7:9** face, in portrait or landscape to match the phone (on a tablet, landscape). Before, only the first launch after installing started a calculator, with the Portrait face.
- On a tablet (any screen at least 600 dp wide in both directions), a faceplate with both layouts starts in the calculator's standard view, landscape for the HP-71B, instead of the layout that matches the screen's orientation.

### Fixed
- The **Large Screen** keeps what it shows when a calculator is saved and opened again, or when the app opens the last calculator at start: a Reversi board or a listing is on the screen as before, with the cursor where it was. It came back blank. A calculator saved by an earlier version opens as before (with a blank screen), and one saved by this version still opens in an earlier version. The screen is saved in the same way as by Emu71+ 1.20.20 for Windows and emu-web 0.34, so calculator files move between them with their screen.
- **Fill Screen** (without Stretch LCD Pixels) showed gray bars above and below the display of a shaded LCD. The space around the display now has the LCD's own background.
- On a tablet held in landscape, the on-screen keyboard opened over the calculator when the app started. It now stays closed until **View > Virtual Keyboard** opens it.

## [1.20.19.0] - 2026-12-08 (Android beta 6)

### Changed
- The version follows MAJOR.MINOR.BUILD.FACE: this tree reports 1.20.19.0 (versionCode
  12001900). Earlier betas reported 1.20.1 or 1.20.2. The new code stays above all of
  them, so it installs as an upgrade.
- The About screen describes this app: what it includes, its permissions, credits, the
  ROM copyright and the licenses of the included components. The GPL text ships in
  the app.
- `tools/package-release.py` also writes SOURCE-COMMIT, ROM-MANIFEST.txt and
  SHA256SUMS, checks the version against the release tag, and signs only commits on
  `main`.

### Added
- **Copy Screen Text** in the menu of a Large Screen calculator copies the text of the
  screen, a line per row, as Emu71+ for Windows and the web version do.

### Fixed
- A calculator with the Large Screen face always has the HP-IL interface its display needs:
  it is plugged in the first free port when Change KML Script gives an LCD calculator the
  Large Screen face, and when a Large Screen calculator saved without it is opened, as New
  already did. Without it, programs for the display such as J-F Garnier's Reversi stopped
  with "XFN Not Found".
- **Copy Screen** on the Large Screen shares a picture of the big screen; it was a small
  black bitmap.
- Clearer Load Program messages, from Emu71+ 1.20.19.0, for example "PIRATE.BIN is the
  image of a plug-in module, 32 KB. That file cannot be loaded into main memory."
- A heap overflow when a KML script contained an unknown keyword: the Win32 layer's
  `lstrcpyn` ignored its length limit.
- The native debugger test's memory map for the Emu71+ core. The test also uses the right
  Saturn opcodes now, so it passes and runs with the other host tests.
- The Android layer (the Win32 layer, debugger, settings and shortcuts) is now shared with
  Emu28+, Emu42+ and Emu48+ (`common/`), and picks up their fixes:
  - **Files:** `SetCurrentDirectory` reports failures; `CREATE_ALWAYS` truncates; 64-bit
    seeks; mapped files are released; paths opened inside assets can't overflow.
  - **Icons and bitmaps:** `.ico` files are bounds-checked; `GetObject` reports heights;
    bounded RLE, `PatBlt`, `GetDIBits`, `SetDIBColorTable` and color tables.
  - **Behavior:** `RECT` has Win32's field order; `closesocket` reports an invalid socket.
- Home-screen face shortcuts open only if Emu71+ pinned them itself.

### Removed
- Device-run screenshots and logs from `doc/evidence`, and the unused upstream
  packaging script.

## [1.20.18.0] - 2026-12-08 (Android beta 5)

### Added
- Large Screen faces with a Large Screen menu group, Load Program, HP-IL Drives and
  Doslink, from Emu71+ 1.20.18.0.

## [1.20.3.0] - 2026-12-04 (Android betas 2-4)

### Added
- The Emu71+ 1.20 core, Adaptive faceplates, the Photo Faceplates companion app,
  pinned faceplate shortcuts and the Saturn debugger panel.
