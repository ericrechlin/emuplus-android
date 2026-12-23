# Changelog

All notable changes to Emu28+ for Android. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versions are MAJOR.MINOR.BUILD.FACE, followed by `-previewN` for a preview (see README.md); releases before 1.40.0.0-preview4 were MAJOR.MINOR.BUILD.FACE-android*N*.

## [Unreleased]

- **Settings** changed after Android had to restore the app with the settings open take effect at once. They were stored, but used only after the next start.
- **Connecting or removing a keyboard** no longer restarts the calculator, which stopped it for a moment and closed an open window.
- **A new HP-28C no longer asks whether to save it** before anything was done with it. While the question was open, keys typed on a keyboard went to it and not to the calculator.
- **F1 to F12 on a connected keyboard** press the calculator's keys, as in the Windows program: F1 to F6 are the menu keys where the model has them. The KML script decides. A held key is pressed once, and the calculator repeats it itself.
- **The calculator is no longer darker** when the app is started with a connected keyboard: Android drew its gray mark for the focus over all of it.
- **Keys of a connected keyboard** go straight to the calculator, before the on-screen keyboard: while that one was starting, two keys could change places, and Esc did not reach the calculator.
- **A new HP-28C could stay blank** on a busy phone: at its first start it waits for one value of its timer, and regular pauses of the phone hid it.
- **"Open..." with a file of another calculator** (28, 42, 48 or 71) opens it in that calculator. A file that is no saved calculator, cannot be read or is damaged leaves the open calculator as it is; before, it was closed.
- **A connected keyboard types into the calculator** after a new or reopened Emu28+ appears: the menu button could keep the keys.
- The calculator core and the Adaptive faceplates are those of Emu28+ 1.40.0.0 for Windows.
- The photo faceplates for all four calculators come in one package, Emu+ Photo Faceplates.
- The ROM notices say that the ROM images are copyright by HP and that HP has allowed their distribution for decades.
### Added
- The printer screen has an animated HP 82240B as its first page: it prints as the real one does, with its power switch and paper advance, and the paper can be dragged to read it. The text and graphic pages are still there.
- **Two fingers zoom the animated printer** as they zoom the calculator, on the printer screen and in the side panel, with the same setting (Allow to pinch to zoom) and up to the same eight times. A finger moves the zoomed picture; at its top edge the drag goes on back through the paper. Pinching in brings the normal size back. The power switch and the paper advance now work when the finger lifts.
- Settings > Side panel (off at first): the printer beside the calculator, on the calculators that have it, for tablets and other large screens.
- Settings > Side panel on the left: the panel is on the left of the calculator and the calculator on the right (the panel is on the right at first). The splitter works on either side.
### Changed
- **Settings has two parts**: what holds for all calculators, and what is saved in this calculator's state file. Hide the status bar, Hide the navigation bar and Hide the button menu are now in the first part: one choice for all calculators. What an older state file says about these three is ignored, so choose them once more.
- The list of calculators shows the HP-28C and HP-28S under Graphing.
- The ON legend has one style on every Adaptive faceplate: bold, and the same size relative to its key.

### Fixed
- **New in the list of calculators gives a new calculator** also when the Emu28+ was not running: it could open the last one instead.
- New makes a new calculator also when you choose the model that is open.
- The calculator in use, or the one you opened last, stays when Android builds the screen anew (dark theme, a keyboard, a new font size). Before, the file or the new calculator the app was started with could take its place.
- The app no longer crashes when that happens with the printer screen open.
- Reset to default settings holds: the old values came back with the next start.
- Hardware keyboard: a key no longer stays down when Shift is let go before it.
- Hardware keyboard: the first key typed after the start no longer stays down and repeats when the soft keyboard is just starting.
- Hardware keyboard: far fewer keys are lost when the device is busy. A key now stays down until the calculator has taken it, and keys typed meanwhile wait their turn without holding up the screen.
- Saving over a longer file (a program, an object, a macro) no longer leaves the end of the old file.
- **A calculator you never saved is no longer lost** when Android closes the app in the background: it is there again, unsaved as before, the next time you start the app.
- Everything outside the calculator's case is transparent on every faceplate: the rounded corners no longer show a black rectangle, and the app's light or dark theme shows through behind the case.
- The side menu opens with a swipe from the left edge also when the drawer's own edge cannot be reached: in landscape (with a camera on the left), or with the side panel on the left. The strip is 32 dp wide plus the cutout.
- Dragging the splitter no longer makes the printer flicker (a resized printer was drawn empty for a frame). The printer is centered vertically like the calculator, lining up with it, ignoring the tabs above it where there is room.
- The calculator is drawn on the light or dark theme's background, with or without the side panel, not on black, and what the face leaves transparent shows that background (the picture the emulator paints is transparent there; it was black). Settings > Other possible colors has Theme (the default) and Black.
- With the side panel open, the calculator's background follows the light or dark theme, as the panel does, not always black. The color of the face, if chosen in the settings, still wins.
- Closing the calculator and opening it again at once no longer crashes the app.
- **The corners and the display no longer flash while you type fast.** The emulator paints the calculator in steps and the screen could show it half painted: the corners of a rounded face flashed in the face's transparent color and the display went blank for a moment. The screen now shows only finished pictures, taken between two repaints.
- **The side menu opens from the left edge in gesture navigation.** Android's Back gesture took an edge swipe that started within about 20 dp of the left edge and sent the app to the home screen. The middle of the left edge now belongs to the app.
- **Sloppy touches no longer pan or zoom the faceplate.** Pinching needs a clear change in the distance between the fingers (more if both fingers are on keys). The double-tap-slide needs a still first tap, a second touch close to it and a clear slide. Panning needs a clear movement, a little more right after a key is released. A zoom starts from the current zoom with no jump. Typing with two thumbs and key presses that drift a little now leave the view alone. The movable LCD follows the same rules. Opening the side menu is unchanged.
- Closing a calculator could hang, waiting forever for the emulation to stop, when it was not in the debugger.
- **A key held with one finger** stays down while other keys are tapped with another finger, until its own finger lifts: hold the shift key and tap keys. Lifting the other finger released the held key too, and a finger that lifted could release another finger's key. Each finger now holds its own key (`TouchKeys` in the shared layer); its core gains `KmlButtonAt` and `KmlReleaseButton`, and keys typed quickly on a hardware keyboard still reach the calculator one at a time, as Emu28+ `31e25e8` does.
- If saving fails, the calculator stays open so you can try Save As before closing it or opening another file.
- Opening a calculator stops retrying broken faceplates. The custom picker reads included model information and skips incomplete scripts.
- If a faceplate fails to load from a different folder, the calculator reloads the previous faceplate from its original folder.
- Home screen face shortcuts keep the stack of a compatible calculator. Starting a new calculator no longer overwrites an existing private state file.
- A document provider that returns no file handle now produces an open error instead of an unusable file.
- **Shared Android layer** `d2fc7fd` (was `682a4ca`), with its fixes: opening a state file can no longer override the app's own settings; the 82240A printer stays in Roman 8 and its self-test names the model; printing past the end of the paper no longer crashes; a truncated RLE faceplate is rejected; a full breakpoint list is kept; 4-bit bitmap faceplates get their right colors; closing a calculator could crash when a worker thread released its message queue.

## [1.40.0.0-preview4] - 2026-12-11

### Changed
- **License:** the app is now distributed under GPL version 2 or (at your option) any later version. The face renderer is now licensed under these terms too (core `6d1650d`: only its license notices change).
- **Faceplate titles** spell the model as the model list does: HP-28C. For example "Eric's Real HP-28C, Adaptive".
- **Version:** the version names the public release it leads to, followed by the preview number: this is 1.40.0.0-preview4 (versionCode 1400000004), and the first public release will be 1.40.0.0. The previous preview was 1.40.3.0-android5. Release tags are `plus-<version>`, such as `plus-1.40.0.0-preview4`; earlier previews keep their tags.

### Fixed
- **Keys typed quickly** on a hardware keyboard are no longer lost (core `32910e5`). Typed fast, keys are held down together (for "123", 1, 2 and 3 all down at once), and the HP-28C kept only "13". Each key now reaches the calculator on its own; the ON key's combinations still work.

### Removed
- Compatibility with earlier test builds (shared layer `common/` at `d69d5e6`): a home-screen face shortcut pinned before 2026-12-04 is no longer rewritten to carry its full title, and the first-launch preference of early Emu71+ builds is no longer kept out of the settings saved with a calculator.

## [1.40.3.0-android5] - 2026-12-08

### Added
- **View > Rotate Calculator** shows the other layout of a faceplate that has both a portrait and a landscape one. Only the calculator turns: the phone, its status and navigation bars and the menu stay as they are. The choice is saved with the calculator. Rotating back to the layout that matches the phone's orientation lets the calculator follow the phone again. The bundled faceplates have one layout each, so the item appears with a KML script that has an `AlternateFace`.

### Changed
- On a tablet (any screen at least 600 dp wide in both directions), a faceplate with both layouts starts in the calculator's standard view, portrait, instead of the layout that matches the screen's orientation.
- Version numbering follows MAJOR.MINOR.BUILD.FACE-android*N*. The versionName shows the core build, and every APK gets a larger versionCode than the one before. The next APK is `1.40.3.0-android5` (versionCode 140030005), which installs over the earlier betas.
- Bundled skins are copied to app storage only after the app or the Photo Faceplates app is installed, updated or removed, instead of on every cold start.
- Home-screen face shortcuts open only from this app's own pinned shortcuts. Another app can no longer send the same request.

### Fixed
- **Fill Screen** (without Stretch LCD Pixels) showed gray bars above and below the display of a shaded LCD. The space around the display now has the LCD's own background.
- On a tablet held in landscape, the on-screen keyboard opened over the calculator when the app started. It now stays closed until **View > Virtual Keyboard** opens it.
- A malformed RLE-compressed BMP faceplate with zero height divided by zero, and a very large one could overflow the size computation. Such headers are now rejected, and the image buffer is zeroed when decoding stops early.
- Paths passed from Java to the emulator are copied with a bound, so an overlong path is truncated instead of overrunning a buffer.
- Undefined behavior in the 4-bit RLE bitmap decoder, and an unbounded loop in `SetDIBColorTable`.
- The native debugger test encoded `DAT0=A` and `A=DAT0` with the wrong Saturn opcodes and started its RPL case on the wrong instruction. It now passes, and `make -C tests/native` builds it.
- Lint errors in the shortcut, file-name and settings code.
- The Android layer (the Win32 layer, debugger, settings and shortcuts) is now shared with Emu42+, Emu48+ and Emu71+ (`common/`), and picks up their fixes:
  - **Files:** `SetCurrentDirectory` reports failures; 64-bit file positions; `SetDlgItemText` and `GetFullPathName` are bounded; `lstrcpyn` no longer reads past unterminated KML text.
  - **Icons and bitmaps:** `.ico` files are bounds-checked; `GetObject` reports bitmap heights.
  - **Behavior:** `MulDiv` works (KML `Scale`); `RECT` has Win32's field order; timers are monotonic.
  - **Settings tail:** escaped as JSON and written in one bounded write.

### Added
- `tools/check.sh`, the local check to run before a release, with `tools/check-version`, `tools/check-core` and `tools/package-release`. Release steps are in RELEASING.md.
- License, font and ROM notices in the README, the in-app About text and the Photo Faceplates app.

## [1.40.3.0-android4] - 2026-12-04
### Changed
- Fill Screen, Stretch LCD Pixels and Expand Key Hit Areas use switches. Home-screen shortcuts are named by model.

## [1.40.3.0-android3] - 2026-12-04
### Added
- Saturn debugger and disassembler (Tools → Debugger).

## [1.40.3.0-android2] - 2026-12-04
### Added
- Launcher icons from the Adaptive face, Fill Screen and Stretch LCD Pixels, Adaptive annunciators, face transparency, expanded key hit areas and Add to Home Screen.
### Changed
- The core is Emu28+ 1.40 build 3.

## [1.40.2.0-android1] - 2026-12-03
### Added
- First Emu28+ for Android beta: the HP-28C with ROM 1CC and the Adaptive faceplates, plus the separate Photo Faceplates app.

Earlier history of Emu28 for Android by Régis Cosnier is in about-f28.txt.
