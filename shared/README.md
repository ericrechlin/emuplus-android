# The Android layer of Emu+

What the four calculators Emu28+, Emu42+, Emu48+ and Emu71+ share:

- Régis Cosnier's Win32-over-NDK compatibility layer (`cpp/win32-layer.{c,h}`, `cpp/win32/`), plus the parts split out of it:
  - events, workers and message queues (`cpp/win32-sync.inc`)
  - the Winsock shim (`cpp/win32-socket.{c,h}`);
  - the bounded string helpers (`cpp/win32-string.{c,h}`);
  - the RLE bitmap decoder (`cpp/bmp-rle.{c,h}`);
- the Saturn debugger: `cpp/android-debugger.c` and `java/org/emulator/calculator/Debugger{Fragment,Model,Native}.java`;
- `Settings.java`, which reads and writes the settings embedded at the end of a state file;
- `CalculatorOrientation.java`: **View > Rotate Calculator** and the layout a faceplate with both a portrait and a landscape layout starts in;
- `LcdLetterbox.java`: the strips **Fill Screen** leaves beside an LCD it keeps in proportion get the LCD's own background;
- `TouchKeys.java`: each finger on the faceplate holds its own key until it lifts (hold ALPHA or a shift with one finger, type with another); the app's `MainScreenView` passes it the touches;
- `ZoomGesture.java`: the pinch and the double-tap-slide, told apart from typing (every distance is a multiple of the touch slop); `PanAndScaleView` uses it, and so does the movable LCD's pinch;
- `KmlChoice.java`: which faces Change KML Script offers for the open calculator.
- `FramePublisher.java` and `picture-swap.c`: four bitmaps change roles when the emulator finishes a repaint, so the view only draws finished pictures and never waits for the emulator.
- `EdgeGesture.java`: keeps Android's Back gesture off the left screen edge over the middle of the screen, so the side menu opens with an edge swipe in gesture navigation;
- the face shortcuts, printer simulator and other views that are the same for every calculator;
- the tests of all of the above (`test/`);
- the 16 KB page check for release APKs (`tools/check-16k-pages`).

Each calculator keeps its own emulator core, `MainActivity`, `emu-jni.c`, `MainScreenView`, assets and list of faceplates.

## How a calculator uses it

`shared/` is a library module of this repository; `f28/`, `f42/`, `f48/` and `f71/` compile `shared/cpp` into their own native library.

- **`app/src/main/cpp/common-config.h`:** the calculator's switches (see [docs/CONFIG.md](docs/CONFIG.md)). It may also name a header with the Win32 declarations its own core needs.

## Checks

Run `tools/check` on a host with Python 3, Git, tar and a C compiler. It covers the following without an Android SDK or device.

- 16 KB page alignment in APKs
- The Win32 layer, RLE bitmap decoder and string helpers under AddressSanitizer and UndefinedBehaviorSanitizer
- The Winsock shim over a local socket pair
- The printer simulator with a bounds-checking bitmap when a JDK is available

The default compiler is `cc`. The runner uses `ccache` when installed for the layer and decoder. Set `CC` to choose a compiler explicitly.

For full coverage, the apps also run the JVM tests in `test/java` against the Android SDK and the host debugger test in `test/native/test_debugger_jni.c` against each app's own core and `EMUXX`. Host builds force-include `test/native/host-stubs/host-prelude.h` and put `test/native/host-stubs` first on the include path.

## License

GNU General Public License, version 2 or (at your option) any later version ([LICENSE](LICENSE)). The original layer is by Régis Cosnier (Emu48/Emu42/Emu28/Emu71 for Android). The USB serial driver isn't here: only Emu48+ uses it, and it is in `f48/` (MIT).
