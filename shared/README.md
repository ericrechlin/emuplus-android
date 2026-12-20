# emuplus-android-common

The Android layer shared by the Emu28+, Emu42+, Emu48+ and Emu71+ Android apps:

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
- the face shortcuts, printer simulator and other views that are the same in every app;
- the tests of all of the above (`test/`);
- the vendoring tool (`tools/sync-common`) and the 16 KB page check for release APKs (`tools/check-16k-pages`).

Each app keeps its own emulator core, `MainActivity`, `emu-jni.c`, `MainScreenView`, assets, catalog and release tooling.

## How an app uses it

An app keeps an exact copy of one commit of this repository at `common/`:

```sh
EMUPLUS_COMMON=<clone or URL> tools/sync-common --update <commit>   # vendor a commit; writes common/REVISION and common/MANIFEST
tools/sync-common --check             # fail if anything under common/ differs from the pin
```

`tools/sync-common` in the app is a two-line wrapper around `common/tools/sync-common`. Each app's `tools/check.sh` runs `--check`.

An update checks the staged tree before replacing `common/`. If interrupted during the swap, the previous copy stays in `.common.previous/`. If `common/` is missing, rename the previous copy back before running the wrapper.

Never edit files under `common/` in an app. Change this repository, then update the pin in each app. When this repository is named and reachable, `--check` also verifies `common/MANIFEST` against the pinned commit. `$EMUPLUS_COMMON` or `--source` can point it at a local clone.

The app's build wires the copy in:

- **CMake:** compile `../common/cpp/*.c` and put `../common/cpp`, `../common/cpp/win32` and the app's own `src/main/cpp` on the include path.
- **Gradle:**
  - `java.srcDirs += '../common/java'` and `res.srcDirs += '../common/res'` for `main`;
  - `java.srcDirs += '../common/test/android'` for `androidTest`: `GestureTraceTest` replays touch traces through the real activity and logs what each one did (taps with drift, two-thumb typing, swipes, pinches, side menu, movable LCD);
  - `java.srcDirs += '../common/test/java'` for `test`, with `testImplementation 'org.json:json:20240303'` (the settings tests need the real `org.json`, not Android's stubs).
- **`app/src/main/cpp/common-config.h`:** the app's switches (see [docs/CONFIG.md](docs/CONFIG.md)). It may also name a header with the Win32 declarations its own core needs.

## Checks

Run `tools/check` on a host with Python 3, Git, tar and a C compiler. It covers the following without an Android SDK or device.

- Vendoring, rollback on failed updates and 16 KB page alignment in APKs
- The Win32 layer, RLE bitmap decoder and string helpers under AddressSanitizer and UndefinedBehaviorSanitizer
- The Winsock shim over a local socket pair
- The printer simulator with a bounds-checking bitmap when a JDK is available

The default compiler is `cc`. The runner uses `ccache` when installed for the layer and decoder. Set `CC` to choose a compiler explicitly.

For full coverage, the apps also run the JVM tests in `test/java` against the Android SDK and the host debugger test in `test/native/test_debugger_jni.c` against each app's own core and `EMUXX`. Host builds force-include `test/native/host-stubs/host-prelude.h` and put `test/native/host-stubs` first on the include path.

## License

GNU General Public License, version 2 ([LICENSE](LICENSE)). The source files say "version 2, or (at your option) any later version". An app that also includes a GPL-2.0-only component, such as the face renderer, is GPL-2.0-only as a whole. The original layer is by Régis Cosnier (Emu48/Emu42/Emu28/Emu71 for Android). The USB serial driver isn't here: only Emu48+ uses it, and it stays in that app (MIT).
