# Changelog

The apps pin commits of this repository, not versions.

## Unreleased

### Added

- **Printer screen hooks** (`PrinterSimulator`, `PrinterSimulatorFragment`): an app can add a first page to the printer screen (`PrinterSimulatorFragment.extraPage`) and show the screen as part of another one. The simulator has a power switch, a paper advance and the position of its head. Without an extra page the screen is as before, except that it remembers the chosen tab. As part of another screen it has no toolbar: its menu button ends the row of tabs, and the tabs show the app's icons, so that they fit a narrow panel.
- `Settings`: `settings_side_panel` and `settings_side_panel_left` (the panel on the left of the calculator) are application settings, not ones saved with a calculator, and one value for every calculator of an app: `Settings.SHARED_KEYS` live in a small file of their own (the new constructor takes it), read when asked for, because each calculator runs in its own process with its own settings file. The first time, the file is made from the old settings files given to the constructor: a key is on if it was on in any of them. Without that file the keys are plain application keys, as before.
- **`key-queue.inc`**: the keys of the Emu28+, Emu42+ and Emu48+ wait in a queue that the UI thread asks every 5 ms (`NativeLib.keyboardStep`), so a key can be held until the calculator has taken it without holding up the screen.
- `Settings`: `settings_hide_bar_status`, `settings_hide_bar_nav` and `settings_hide_button_menu` are such settings too: one value for every calculator, never read from a state file. The settings screens show them under a heading of their own (`layout/settings_part.xml`, `settings_part_app_title` and `settings_part_state_title`).
- **`KmlChoice`**: tells which calculator a face title names, so Change KML Script can offer only the faces of the calculator that is open.
- **Only finished pictures reach the screen, without waiting for the emulator** (`FramePublisher`, `picture-swap.c`, `win32-layer.c`). The emulator thread paints the calculator in steps, and the view used to draw it while it was half painted: the corners of a rounded face flashed in the color the face marks as transparent, and the LCD flashed blank, most often while typing fast. The calculator now has four bitmaps: the emulator paints one, and when it lets go of its drawing lock after a repaint, that bitmap becomes the latest picture and another one, which no one is drawing, takes its place, with only the rectangles painted meanwhile copied into it. The roles change under a small lock of their own, in a few instructions. The view takes the latest picture from that lock and never touches the drawing lock, so a long repaint cannot keep the newest picture from the screen. `test_win32_layer` holds the drawing lock on one thread while the view asks for the picture on another, and fails if the view waits. `GestureTraceTest#frames` types fast and reads the pixels that were drawn.
- **View > Rotate Calculator** (`CalculatorOrientation`): a faceplate with both a portrait and a landscape layout shows the other one. Only the calculator turns; the phone, its status and navigation bars and the drawer stay as they are. The choice is kept with the document, in its state file. Rotating back to the layout the phone's orientation would give forgets the choice.
- **Large screens** (smallest width 600 dp or more) start such a faceplate in the calculator's standard view, landscape on the HP-71B and portrait on every other calculator, not in the layout of the screen's orientation.
- The drawer string `nav_rotate_calculator` and the icon `ic_screen_rotation_black_24dp`.
- **Keys held with one finger** (`TouchKeys`): a key held down on the faceplate, such as ALPHA or a shift, stays down while other keys are tapped with another finger, until its own finger lifts. Before, the first other finger to lift released it. Fingers are told apart by their pointer id. The app's core needs `KmlButtonAt` and `KmlReleaseButton`, and its `NativeLib` `touchDown` and `releaseButton`.

- **Touch gestures that are hard to do by accident** (`ZoomGesture`, `PanAndScaleView`, `TouchKeys`). All distances are multiples of the system's touch slop (8 dp on a typical phone).
  - Pinch: the distance between the fingers must change by 64 dp if both started on keys, else 48 dp, and each finger must move at least 16 dp; or one finger stays still and the other moves 96 dp.
  - Double-tap-slide: a short, still tap, then a second touch within 40 dp of it that slides 48 dp, mostly up or down.
  - Panning the faceplate starts after 32 dp of movement, or 48 dp within half a second of lifting a finger from a key.
  - A zoom starts at the zoom it had, with no jump, and the keys under the fingers are let go.
  - `PanAndScaleView.setTouchKeys` turns this on for a view with keys. Other views, such as the printer, scroll as before.
  - The movable LCD: a drag starts after 32 dp, its pinch follows the same rules, and a double tap needs both taps to be short, still and within 40 dp of each other.
- **The side menu opens from the left edge in gesture navigation** (`EdgeGesture`). Android's Back gesture took an edge swipe that started within about 20 dp of the left edge, so the app went to the home screen instead of opening the menu. The strip 40 dp wide and 200 dp high at the middle of the left edge now belongs to the app. The Back gesture still works from the right edge and from the rest of the left edge. An app calls `EdgeGesture.keepLeftEdgeForTheSideMenu(drawer)` once.
- `GestureTraceTest` (`test/android`): replays traces on a device or emulator.

### Changed

- `tools/sync-common` has no built-in repository address. `--update` needs `--source` or `$EMUPLUS_COMMON` (a local clone or a URL). `--check` also verifies `MANIFEST` against the pinned commit when one of them is set, and otherwise checks the copy against `MANIFEST` only and says so.

### Fixed

- **Virtual Keyboard** on a turned phone no longer takes the whole screen; the calculator stays in view.
- **Closing a calculator right after it started** no longer crashes: `DestroyWindow(NULL)` returns at once (the app's `stop()` ran it before the calculator's window existed).
- **A calculator picture that stayed blank after two resizes in a row.** `FramePublisher` only dropped its copies when a picture was showing; resized again before the first copy of the new size was taken, every later copy was refused until the next resize. A new size now replaces all four bitmaps at once.
- Opening a state file can no longer override recent files or default KML settings for the app.
- The 82240A printer now stays in Roman 8. Printer self-tests include extended characters and identify the selected model.
- Printer previews and shared images include the last printed line. Printing past the end of the paper no longer crashes the app.
- Truncated RLE bitmap faceplates are rejected when loading a calculator.
- The debugger restores all 256 breakpoints from a full list and correctly reports when another cannot be added.
- Closing a calculator could hang, waiting forever for the emulation to stop, when it was not in the debugger.
- Four-bit bitmap faceplates now use the correct colors when sampled or scaled.
- Closing a calculator could crash when a worker thread released its message queue.
- **Fill Screen** without Stretch LCD Pixels: the strips beside the LCD, which keeps its proportions, get the LCD's own background column by column (`LcdLetterbox`). They were one color from a single pixel of the faceplate, with red and blue swapped in Emu71+, so they showed as gray bars above and below the display of a shaded LCD such as the Adaptive faces'.
- **`CreateFile` with `OPEN_ALWAYS` makes a missing file**, as Windows does. Save As to a new name failed before, because only `CREATE_ALWAYS` and `CREATE_NEW` created the file. `OPEN_ALWAYS` is defined in `win32-layer.h`, and `test_win32_layer.c` checks that it creates, keeps and that `OPEN_EXISTING` still fails.

### Removed

- Compatibility with earlier Plus test builds: a pinned face shortcut without the `faceTitle` extra (the apps pinned those before 2026-12-04) is no longer rewritten to add it, and the `settings_bundled_first_launch_done` preference of early Emu71+ builds is no longer kept out of the settings saved with a calculator.

## ad9db4e

The first shared version. It merges the four apps' copies of the layer, which had grown apart from the same original, and keeps every fix that any one copy had.

### Fixed (in every app)

- **Files:**
  - `SetCurrentDirectory()` returns TRUE only when `chdir()` succeeds.
  - `CreateFile()`:
    - an absolute path is always a plain file, never an asset or a SAF-relative name;
    - an `assets/...` name opens from the asset root, even with a current asset folder;
    - `CREATE_ALWAYS` truncates, and `CREATE_NEW` fails if the file exists;
    - a document-scheme path and an asset path can't overflow their buffers.
  - `SetFilePointer()` and `SetEndOfFile()` are 64-bit.
  - `MapViewOfFile()` reports a failed `mmap()` as NULL.
  - `UnmapViewOfFile()` releases the view instead of leaking it.
- **Icons (`LoadImage`):**
  - every size and offset in an `.ico` file is checked against the file;
  - the largest, then deepest, entry is used (the debug override to entry 1 is gone);
  - only uncompressed 32-bit BMP entries are decoded;
  - the error paths no longer leak.
- **Bitmaps:**
  - `GetObject()` reports a bitmap's height (it reported the width);
  - `PatBlt()` clips to the destination, and `BLACKNESS` works without a palette;
  - `BitBlt()` checks the source bitmap's header;
  - `StretchBlt()` supports `NOTSRCCOPY` and a DC clip rectangle;
  - `SetDIBColorTable()` stays within the palette;
  - `CreateDIBitmap()` and `CreateDIBSection()` copy the whole color table, and the `2 ^ 16` size bug is gone;
  - the RLE4/RLE8 decoder (`bmp-rle.c`) rejects invalid and oversized headers;
  - `GetDIBits()` stays within the bitmap.
- **Strings:**
  - `lstrcpyn()` never reads or writes past its bound, including on unterminated KML text (`win32-string.c`);
  - `GetFullPathName()`, `SetDlgItemText()` and `_splitpath()` are bounded;
  - the KML chooser writes the caller's buffer, bounded.
- **Timers:**
  - `timeGetTime()` is monotonic milliseconds;
  - the timer thread has the right signature and is detached;
  - a failed thread start no longer leaves a dangling timer;
  - `timeSetEvent()` returns the id before a zero-delay one-shot can free it.
- **Other:**
  - `MulDiv()` is implemented (it returned 0), so KML `Scale` works.
  - `RECT` has Win32's `LONG` fields in Win32's order, so brace initializers in the cores and adapters fill the right fields.
  - `LARGE_INTEGER` detects byte order with the compiler's `__BYTE_ORDER__`.
- **Winsock (`win32-socket.c`):**
  - `closesocket()` returns its result;
  - `ioctlsocket(FIONBIO)` really toggles non-blocking mode;
  - `WSAGetLastError()` maps `errno`;
  - `FIONBIO` has the same value on both sides.
- **`Settings.java`:**
  - the settings tail of a state file is parsed with bounds checks and full reads, as UTF-8;
  - JSON strings are escaped, and arrays are valid JSON;
  - decimal values parse the same on every JVM;
  - the tail is written in one bounded write.
- **`FaceShortcuts.java`:**
  - `isPinned()` lets an app accept only face shortcuts it pinned itself;
  - the code runs on API 23.
- **Debugger test:**
  - the test program uses the right Saturn opcodes for `DAT0=A A` (140) and `A=DAT0 A` (142);
  - its RPL case starts with a lead-in instruction;
  - it maps Emu71+ memory pages correctly.

### Added

- `tools/sync-common`, to vendor and check this repository.
- `tools/check-16k-pages`, for release APKs.
- `tools/check`, for the host tests.
- The per-app switches in [docs/CONFIG.md](docs/CONFIG.md).
