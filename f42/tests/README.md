# Tests

Run `tools/check.sh` with Python 3.9+, GNU Make, a C compiler with ASan and UBSan,
a JDK and `ANDROID_HOME` set as in the [build instructions](../README.md).
Use `HPSLOT_J` to set the build worker limit (default 2) and `BUILD_LOCK` to
serialize native and Gradle builds on a shared machine.

| Command | Coverage |
|---|---|
| `tools/check.sh` | Both faceplate catalogs, ROM hashes, core checksums, local shared-layer manifest, version consistency and all three host commands below |
| `python3 tools/test_tools.py` | Catalog and ROM validation under optimized Python, changed ROM rejection and 16 KB ELF alignment |
| `tests/native/debugger-test.sh` | App JNI, RLE4/RLE8 bitmap decoding and the shared debugger with the Emu42 core, including concurrency checks |
| `./gradlew :app:testReleaseUnitTest` | App and shared JVM tests for state files, document access, KML, program selection, LCD, orientation, shortcuts and debugger behavior |
| `tools/check.sh --full` | Default checks plus the shared pin against its source when available, vendored face renderer and core provenance. Requires GitHub access and authenticated `gh` |
| `tools/check.sh --release` | Full checks with the stricter version gate for a new release |

The host runner reuses unchanged objects in `build/native-test` and always runs all
three executables. Set `CC` to select the compiler or pass a different build
directory as the first argument to `tests/native/debugger-test.sh`.

## Android 15 window insets

On a dedicated API 35 test device with a display cutout, run
`./gradlew :app:connectedDebugAndroidTest`. To emulate a cutout, enable
**Display cutout → Tall cutout** in Developer options and restore the previous
setting afterwards. The test launches the calculator, opens Settings, About,
Help, Printer and Debugger through the menu, and checks each header against the
system bars and cutout in both orientations. No runner arguments are needed.

The release upgrade and calculator checks in [RELEASING.md](../RELEASING.md)
remain manual.
