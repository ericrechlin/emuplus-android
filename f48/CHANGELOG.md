# Changelog

All notable changes to Emu48+ for Android. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versions are `MAJOR.MINOR.BUILD.FACE`, followed by `-previewN` for a preview (see README); releases before 1.68.1.0-preview5 were `MAJOR.MINOR.BUILD.FACE-androidN`.

## [Unreleased]

- **Open** of an HP 49g+ or 50g saved with a photo faceplate works without the photo package: it opens with the Adaptive faceplate of the same calculator. It asked for a folder of KML scripts before. An HP 39gs, 40G, 40gs or 39g+ no longer opens with the faceplate of the 39G then.
- **Settings** changed after Android had to restore the app with the settings open take effect at once. They were stored, but used only after the next start.
- **Connecting or removing a keyboard** no longer restarts the calculator, which stopped it for a moment and closed an open window.
- **F1 to F12 on a connected keyboard** press the calculator's keys, as in the Windows program: F1 to F6 are the menu keys where the model has them. The KML script decides. A held key is pressed once, and the calculator repeats it itself.
- **The calculator is no longer darker** when the app is started with a connected keyboard: Android drew its gray mark for the focus over all of it.
- **The clock** of the calculator no longer goes late while keys are typed. It lost about 12 ms with each key.
- **Keys of a connected keyboard** go straight to the calculator, before the on-screen keyboard: while that one was starting, two keys could change places, and Esc did not reach the calculator.
- **"Open..." with a file of another calculator** (28, 42, 48 or 71) opens it in that calculator. A file that is no saved calculator, cannot be read or is damaged leaves the open calculator as it is; before, it was closed.
- The calculator core and the Adaptive faceplates are those of Emu48+ 1.68.1.0 for Windows.
- The photo faceplates for all four calculators come in one package, Emu+ Photo Faceplates.
- The ROM notices say that the ROM images are copyright by HP and that HP has allowed their distribution for decades.
### Added
- The printer screen has an animated HP 82240B as its first page: it prints as the real one does, with its power switch and paper advance, and the paper can be dragged to read it. The text and graphic pages are still there.
- **Two fingers zoom the animated printer** as they zoom the calculator, on the printer screen and in the side panel, with the same setting (Allow to pinch to zoom) and up to the same eight times. A finger moves the zoomed picture; at its top edge the drag goes on back through the paper. Pinching in brings the normal size back. The power switch and the paper advance now work when the finger lifts.
- Settings > Side panel (off at first): the printer beside the calculator, on the calculators that have it, for tablets and other large screens.
- Settings > Side panel on the left: the panel is on the left of the calculator and the calculator on the right (the panel is on the right at first). The splitter works on either side.
### Changed
- **Settings has two parts**: what holds for all calculators, and what is saved in this calculator's state file. Hide the status bar, Hide the navigation bar and Hide the button menu are now in the first part: one choice for all calculators. What an older state file says about these three is ignored, so choose them once more.
- HP 49G, 49g+, 48gII and 50g: typing # on a keyboard presses Left Shift and 3.
- The Adaptive HP 38G has a triangle on top of its case, like the HP 48 models.
- The ON legend has one style on every Adaptive faceplate: bold, and the same size relative to its key.

### Fixed
- New makes a new calculator also when you choose the model that is open.
- The calculator in use, or the one you opened last, stays when Android builds the screen anew (dark theme, a keyboard, a new font size). Before, the file or the new calculator the app was started with could take its place.
- The app no longer crashes when that happens with the printer screen open.
- Reset to default settings holds: the old values came back with the next start.
- Hardware keyboard: a key no longer stays down when Shift is let go before it.
- Hardware keyboard: the first key typed after the start no longer stays down and repeats when the soft keyboard is just starting.
- Hardware keyboard: far fewer keys are lost when the device is busy. A key now stays down until the calculator has taken it, and keys typed meanwhile wait their turn without holding up the screen.
- Saving over a longer file (a program, an object, a macro) no longer leaves the end of the old file.
- A home-screen shortcut goes on with the calculator that was open last when it has that faceplate, instead of starting an empty one.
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
- **A key held with one finger** stays down while other keys are tapped with another finger, until its own finger lifts: hold α (ALPHA) and type letters. Lifting the other finger released the held key too, and a finger that lifted could release another finger's key. Each finger now holds its own key (`TouchKeys` in the shared layer); its core gains `KmlButtonAt` and `KmlReleaseButton` from Emu48+ `0c2c80d`.
- USB serial now rejects unavailable ports and counts only the bytes sent before a write timed out.
- Clearing the USB serial transmit buffer now preserves queued input. Incoming bytes and receive notifications stay in sync during a purge.
- Removable card settings no longer change built-in Port 1 memory on other calculator models.
- Switching calculators during an SD import leaves the copied image available for manual selection without mounting it on the new calculator.
- Unavailable files now report an error, and the app offers to load a new flash ROM only after the copy finishes successfully.
- If a face change fails, the emulator now reloads the previous script from its original folder and shows the error.
- The custom face picker reads model and ROM details from Global includes and skips incomplete scripts.
- Reopening a state after a faceplate update now tries its original script first and stops retrying failed scripts.
- If the emulator cannot save a calculator, it stays open so you can try Save As.
- **Shared Android layer** `5db9b51` (was `682a4ca`), with its fixes: closing a calculator could hang, waiting forever for the emulation to stop, when it was not in the debugger; opening a state file can no longer override the app's own settings; the 82240A printer stays in Roman 8 and its self-test names the model; printing past the end of the paper no longer crashes; a truncated RLE faceplate is rejected; a full breakpoint list is kept; 4-bit bitmap faceplates get their right colors; closing a calculator could crash when a worker thread released its message queue.

## [1.68.1.0-preview5] - 2026-12-11

### Changed
- **License:** the app is now distributed under GPL version 2 or (at your option) any later version. The face renderer is now licensed under these terms too (core `74a4b1c`: only its license notices change).
- **Core:** Emu48+ `b87afb4` (was `74a4b1c`), with Christoph Giesselink's December 4 fixes: RPL garbage-collection and object-length fixes, an empty RPL return stack allowed (reading a file from the SD card needs it), and LodePNG 20261102. A state keeps its SD card's file name in the field his Emu48 and Emu48+ for Windows use. A 49g+ or 50g state saved on Windows opens with its calculator; its card, named by a Windows path, is attached again in Settings. The reader for an older Unicode state layout, which no public release wrote, is gone. The SD card has the safeguards of Emu48+ for Windows: a write never makes the image larger, a volume whose FAT is too short for its clusters is not mounted, and a damaged card name in a state is cut off at its field.
- **Version:** the version names the public release it leads to, followed by the preview number: this is 1.68.1.0-preview5 (versionCode 1680100005), and the next public release will be 1.68.1.0 (the public Emu48+ 1.68 counts as 1.68.0.0). The previous preview was 1.68.4.0-android5. Release tags are `plus-<version>`, such as `plus-1.68.1.0-preview5`; earlier previews keep their tags.
- Adaptive HP 39G, 40G and 49G: the six function-row keys are rounded on top like their bottom edge, and the four arrow keys are rounder, after Eric Rechlin's 49G photograph (emu48plus f64631f). Key hit boxes are unchanged. The landscape 39gs, 39g+, 40gs, 48gII, 49g+ and 50g faces no longer paint the faceplate color under the whole canvas; it lies only behind the Compact crop, as in portrait, and the faces look the same.

### Removed
- Compatibility with earlier test builds (shared layer `common/` at `d69d5e6`): a home-screen face shortcut pinned before 2026-12-04 is no longer rewritten to carry its full title, and the first-launch preference of early Emu71+ builds is no longer kept out of the settings saved with a calculator.

## [1.68.4.0-android5] - 2026-12-08

### Changed
- The version name now shows the full core version and Android release, for example `1.68.4.0-android5`. The version code is derived from it and always increases.
- The ReadMe shown in the app, About, and the store text describe Emu48+ for Android, its firmware, and its license (GPL-2.0-only).
- Bundled faceplate copies and SD card images are no longer included in Android backups, which they could push past Android's size limit.
- On a tablet (any screen at least 600 dp wide in both directions), a faceplate with both layouts starts in the calculator's standard view, portrait, instead of the layout that matches the screen's orientation.
- Photo Faceplates: the HP 49G and 49g+ Photo entries use Eric Rechlin's finished photographs and pressed sprites, the same bytes as the Emu48+ Photo skins (emu48plus 2a01cb5). Key and display positions are unchanged.

### Fixed
- **Fill Screen** (without Stretch LCD Pixels) showed gray bars above and below the display of a shaded LCD. The space around the display now has the LCD's own background.
- On a tablet held in landscape, the on-screen keyboard opened over the calculator when the app started. It now stays closed until **View > Virtual Keyboard** opens it.
- The Android layer (the Win32 layer, the debugger, settings and shortcuts) is now shared with Emu28+, Emu42+ and Emu71+ (`common/`), and picks up their fixes:
  - **Files:** `CREATE_ALWAYS` really truncates; mapped files are released; `.ico`, RLE bitmap and color-table reads are bounded; `lstrcpyn` no longer reads past unterminated KML text; `GetFullPathName` and `SetDlgItemText` are bounded.
  - **Behavior:** `MulDiv` works (KML `Scale`); `GetObject` reports bitmap heights; `RECT` has Win32's field order; timers are monotonic.
  - **Settings tail:** escaped as JSON and written in one bounded write.
- Home-screen face shortcuts open only if Emu48+ pinned them itself.
- Icons in a user-chosen KML folder are validated before they're decoded. A one-image `.ico` or an icon that isn't 32-bit could read or write outside its buffer. The largest icon image is now used.

### Added
- **View > Rotate Calculator** shows the other layout of a faceplate that has both a portrait and a landscape one. Only the calculator turns: the phone, its status and navigation bars and the menu stay as they are. The choice is saved with the calculator. Rotating back to the layout that matches the phone's orientation lets the calculator follow the phone again.
- The Photo Faceplates package includes a `NOTICE.txt`.
- Developer tooling: `tools/check.sh`, `tools/version.py`, `tools/check_vendor.py`, a buildable native host test, and `RELEASING.md`.

## [1.68.4.0-android4] - 2026-12-04
- SD card management under Tools, toggle switches in Settings, and home-screen shortcuts named by model.

## [1.68.4.0-android3] - 2026-12-04
- Saturn debugger and disassembler. Debugger tab labels stay on one line on phones.

## [1.68.4.0-android2] - 2026-12-04
- Adaptive annunciators are painted with the LCD, and face transparency applies on Android.

## [1.68.3.0-android1] - 2026-12-03
- First private beta: Emu48+ 1.68 core, Adaptive faceplates, and the Photo Faceplates companion.
