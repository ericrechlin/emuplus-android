# Changelog

All notable changes to Emu42+ for Android. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versions are MAJOR.MINOR.BUILD.FACE, followed by `-previewN` for a preview (see RELEASING.md). Releases before 1.33.0.0-preview4 were MAJOR.MINOR.BUILD.REVISION: the Emu42+ core version and build, then the Android release revision. The original Android port's history is in `ReadMe.txt`.

## [Unreleased]

- **Settings** changed after Android had to restore the app with the settings open take effect at once. They were stored, but used only after the next start.
- **Connecting or removing a keyboard** no longer restarts the calculator, which stopped it for a moment and closed an open window.
- **F1 to F12 on a connected keyboard** press the calculator's keys, as in the Windows program: F1 to F6 are the menu keys where the model has them. The KML script decides. A held key is pressed once, and the calculator repeats it itself.
- **The calculator is no longer darker** when the app is started with a connected keyboard: Android drew its gray mark for the focus over all of it.
- **Keys of a connected keyboard** go straight to the calculator, before the on-screen keyboard: while that one was starting, two keys could change places, and Esc did not reach the calculator.
- **"Open..." with a file of another calculator** (28, 42, 48 or 71) opens it in that calculator. A file that is no saved calculator, cannot be read or is damaged leaves the open calculator as it is; before, it was closed.
- The calculator core and the Adaptive faceplates are those of Emu42+ 1.33.0.0 for Windows.
- The photo faceplates for all four calculators come in one package, Emu+ Photo Faceplates.
### Added
- The printer screen has an animated HP 82240B as its first page: it prints as the real one does, with its power switch and paper advance, and the paper can be dragged to read it. The text and graphic pages are still there.
- **Two fingers zoom the animated printer** as they zoom the calculator, on the printer screen and in the side panel, with the same setting (Allow to pinch to zoom) and up to the same eight times. A finger moves the zoomed picture; at its top edge the drag goes on back through the paper. Pinching in brings the normal size back. The power switch and the paper advance now work when the finger lifts.
- Settings > Side panel (off at first): the printer or Stack and Registers beside the calculator, on the calculators that have them, for tablets and other large screens.
- Settings > Side panel on the left: the panel is on the left of the calculator and the calculator on the right (the panel is on the right at first). The splitter works on either side.
- Stack and Registers, in the side menu: the stack and the storage registers of the open calculator, refreshed while it runs, as in the Windows version. It shows what that version shows for every model it knows.

- The ROM notices say that the ROM images are copyright by HP and that HP has allowed their distribution for decades.
### Changed
- **Settings has two parts**: what holds for all calculators, and what is saved in this calculator's state file. Hide the status bar, Hide the navigation bar and Hide the button menu are now in the first part: one choice for all calculators. What an older state file says about these three is ignored, so choose them once more.
- The list of calculators shows the HP-28S under Graphing.
- The legends of the Adaptive HP 10B are lighter, like those of the other business models, and the number keys of the HP 14B, 17B and 17BII are a little larger.
- The ON legend has one style on every Adaptive faceplate: bold, and the same size relative to its key.

### Fixed
- The display of the HP 10B no longer goes blank for a moment while you type fast.
- New makes a new calculator also when you choose the model that is open.
- The calculator in use, or the one you opened last, stays when Android builds the screen anew (dark theme, a keyboard, a new font size). Before, the file or the new calculator the app was started with could take its place.
- The app no longer crashes when that happens with the printer screen open.
- Reset to default settings holds: the old values came back with the next start.
- Hardware keyboard: a key no longer stays down when Shift is let go before it.
- Hardware keyboard: the first key typed after the start no longer stays down and repeats when the soft keyboard is just starting.
- Hardware keyboard: far fewer keys are lost when the device is busy. A key now stays down until the calculator has taken it, and keys typed meanwhile wait their turn without holding up the screen.
- Saving over a longer file (a program, an object, a macro) no longer leaves the end of the old file.
- A home-screen shortcut goes on with the calculator that was open last when it has that faceplate, instead of starting an empty one.
- HP-32S and HP-32SII: Save Object lists each program by its own label.
- **A calculator you never saved is no longer lost** when Android closes the app in the background: it is there again, unsaved as before, the next time you start the app.
- **HP-42S complex numbers:** Stack and Registers shows a complex number on the stack or in LAST X as `x iy` instead of a dash.
- **HP 32SII fractions:** while a fraction is typed (2.3.5, shown as 2 3/5), the X row of Stack and Registers shows it as the calculator does instead of stopping before the second period.
- Everything outside the calculator's case is transparent on every faceplate: the rounded corners no longer show a black rectangle, and the app's light or dark theme shows through behind the case.
- The side menu opens with a swipe from the left edge also when the drawer's own edge cannot be reached: in landscape (with a camera on the left), or with the side panel on the left. The strip is 32 dp wide plus the cutout.
- Dragging the splitter no longer makes the printer flicker (a resized printer was drawn empty for a frame). The printer is centered vertically like the calculator, lining up with it, ignoring the tabs above it where there is room.
- The calculator is drawn on the light or dark theme's background, with or without the side panel, not on black, and what the face leaves transparent shows that background (the picture the emulator paints is transparent there; it was black). Settings > Other possible colors has Theme (the default) and Black.
- With the side panel open, the calculator's background follows the light or dark theme, as the panel does, not always black. The color of the face, if chosen in the settings, still wins.
- Closing the calculator and opening it again at once no longer crashes the app.
- A blank display no longer flashes on a busy phone after a key or a face change. The display is held back for 90 ms of the calculator's own time, not of the clock, and the timer of a stopped display task waits the same way (for at most about two seconds).
- **The side menu opens from the left edge in gesture navigation.** Android's Back gesture took an edge swipe that started within about 20 dp of the left edge and sent the app to the home screen. The middle of the left edge now belongs to the app.
- **Sloppy touches no longer pan or zoom the faceplate.** Pinching needs a clear change in the distance between the fingers (more if both fingers are on keys). The double-tap-slide needs a still first tap, a second touch close to it and a clear slide. Panning needs a clear movement, a little more right after a key is released. A zoom starts from the current zoom with no jump. Typing with two thumbs and key presses that drift a little now leave the view alone. The movable LCD follows the same rules. Opening the side menu is unchanged.
- Closing a calculator could hang, waiting forever for the emulation to stop, when it was not in the debugger.
- **A key held with one finger** stays down while other keys are tapped with another finger, until its own finger lifts: hold the shift key and tap keys. Lifting the other finger released the held key too, and a finger that lifted could release another finger's key. Each finger now holds its own key (`TouchKeys` in the shared layer); its core gains `KmlButtonAt` and `KmlReleaseButton`, and keys typed quickly on a hardware keyboard still reach the calculator one at a time, as Emu42+ `300f715` does.
- **Copy Screen** captures the displayed LCD at the current faceplate size. A scaled Adaptive face could produce a damaged image or crash the app.
- **Save and Save As** keep the calculator open if the emulator reports a save failure or Android cannot finish writing its settings.
- **Open** tries each matching faceplate once if the saved script fails. It remembers the folder of the working faceplate, including Photo.
- **Change KML Script** restores the previous faceplate from its original folder if a replacement fails to load.
- **Paste Stack** is available on the HP-10B, HP-20S, HP-21S and HP-22S.
- **Save Object** stops safely when the calculator is busy and cannot list its programs.
- **Custom faceplates** use the filename for an untitled script and recognize models declared in same-folder Global includes.
- **File access** reports a failed open when the Android storage provider returns no file descriptor.
- **Open** no longer reports a permission error left over from an earlier file operation.
- **Open and Save As** reject file paths that are too long for the emulator.
- **Shared Android layer** `d2fc7fd` (was `682a4ca`), with its fixes: opening a state file can no longer override the app's own settings; the 82240A printer stays in Roman 8 and its self-test names the model; printing past the end of the paper no longer crashes; a truncated RLE faceplate is rejected; a full breakpoint list is kept; 4-bit bitmap faceplates get their right colors; closing a calculator could crash when a worker thread released its message queue.

## [1.33.0.0-preview4] - 2026-12-11

### Changed
- **License:** the app is now distributed under GPL version 2 or (at your option) any later version. The face renderer is now licensed under these terms too (core `b15a902`: only its license notices change).
- **Faceplate titles** spell the model as the model list does: HP-10B, HP-14B, HP-17B, HP-20S, HP-21S, HP-22S, HP-27S, HP-28S, HP-32S and HP-42S; the HP 17BII, 19BII and 32SII keep their spelling. For example "Eric's Real HP-10B, Adaptive".
- **Version:** the version names the public release it leads to, followed by the preview number: this is 1.33.0.0-preview4 (versionCode 1330000004), and the first public release will be 1.33.0.0. The previous preview was 1.33.3.3. Release tags are `plus-<version>`, such as `plus-1.33.0.0-preview4`; earlier previews keep their tags. The Photo Faceplates application is 1.33.0.0-preview4 too (versionCode 1330000004), because its faceplate titles change.

### Fixed
- **Keys typed quickly** on a hardware keyboard are no longer lost (core `11fc0cc`). Typed fast, keys are held down together (for "123", 1, 2 and 3 all down at once), and the HP-10B, HP-20S and HP-21S kept only "12", the HP-28S and HP 19BII "13". Each key now reaches the calculator on its own; the ON key's combinations still work. The same core also applies a Zoom that follows a Zoomxy in a face's script to both directions, and maps only the public RealCalcs names of saved scripts.

### Removed
- Compatibility with earlier test builds (shared layer `common/` at `d69d5e6`): a home-screen face shortcut pinned before 2026-12-04 is no longer rewritten to carry its full title, and the first-launch preference of early Emu71+ builds is no longer kept out of the settings saved with a calculator.

## 1.33.3.3 (1.33 build 3, beta 5), 2026-12-08

Installs over 1.33.3.2 (beta 4) and keeps your calculators and settings. The Photo Faceplates application is unchanged; keep the installed copy.

### Added

- **View > Rotate Calculator** shows the other layout of a faceplate that has both a portrait and a landscape one. Only the calculator turns: the phone, its status and navigation bars and the menu stay as they are. The choice is saved with the calculator. Rotating back to the layout that matches the phone's orientation lets the calculator follow the phone again.

### Fixed

- **Fill Screen** (without Stretch LCD Pixels) showed gray bars above and below the display of a shaded LCD. The space around the display now has the LCD's own background.
- On a tablet held in landscape, the on-screen keyboard opened over the calculator when the app started. It now stays closed until **View > Virtual Keyboard** opens it.
- **Open with:** Emu42+ is offered for its own state files (.e10 to .e42) instead of Emu48's.
- **Robustness:** a damaged or foreign state file no longer crashes the app on Open; settings saved with non-ASCII folder names are read correctly.
- **Devices with 16 KB memory pages:** the emulator's native code is now built for them (newer Android 15+ devices).
- **Shared Android layer:** the Win32 layer, debugger, settings and shortcuts are now shared with Emu28+, Emu48+ and Emu71+ (`common/`), and pick up their fixes:
  - **Files:** `SetCurrentDirectory` reports failures; `CREATE_ALWAYS` truncates; mapped files are released.
  - **Bounds:** `.ico`, RLE bitmap and color-table reads are bounded; `lstrcpyn` no longer reads past unterminated KML text.
  - **Behavior:** `MulDiv` works (KML `Scale`); timers are monotonic.
  - **Settings tail:** escaped as JSON and written in one bounded write.
- **Home-screen shortcuts** open a faceplate only if Emu42+ pinned the shortcut itself.

### Changed

- On a tablet (any screen at least 600 dp wide in both directions), a faceplate with both layouts starts in the calculator's standard view, portrait, instead of the layout that matches the screen's orientation.
- **About:** rewritten for Emu42+, with the version at the top, the models, faceplates, settings, the debugger and disassembler, and complete license and ROM notices. The menu item reads "About Emu42+...".
- **Help:** notes where the Windows help differs on Android, and that the ROMs are included.
- **Version names** now include the build: 1.33.3.3 instead of "1.33.2".

### Build

- Native code is linked with `-z max-page-size=16384`; `tools/package.py` refuses 4 KB-aligned libraries.
- CMake 3.22.1 is pinned in `app/build.gradle`, as Emu48+ for Android does. Gradle 8.11.1, Android Gradle Plugin 8.10.1, compileSdk/targetSdk 35, minSdk 23, NDK 27.2.12479018 and the AndroidX versions already match the family and are unchanged.
- `tools/check.sh` is the local pre-release check; `tools/check_version.py`, `tools/verify_release.py` and `tools/check_core_pin.sh` are new.

## 1.33.3.2 (1.33 build 3, beta 4), 2026-12-04

Settings use toggle switches; home-screen shortcuts are named by model.

## 1.33.3.1 (1.33 build 3, betas 2 and 3), 2026-12-04

Beta 2: Fill Screen and Stretch LCD Pixels settings, Expand Key Hit Areas, Add to Home Screen, faceplate transparency, edge-to-edge bars, launcher icon from the Adaptive HP 42S. Beta 3 added the debugger and disassembler (it shipped with the same version code as beta 2).

## 1.33 build 2 (beta 1), 2026-12-03

First Emu42+ for Android: all 13 Pioneer models with their ROMs, 82 Adaptive faceplates, and the optional Photo Faceplates companion.
