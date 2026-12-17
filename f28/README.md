# Emu28+ for Android

Emu28+ opens an HP-28C with 64 KB of RAM and ROM revision 1CC on first launch. The main app includes Eric Rechlin’s Adaptive and Adaptive (Compact) faceplates. Install **Emu28+ Photo Faceplates** alongside it to add the Photo (XL) skin. Open the menu and choose **Change KML Script** to switch faces while keeping the stack.

The Android menu provides saved documents, RAM backups, object transfer, printer simulation, sound, haptic feedback, and display settings. The initial calculator uses an app-private state file. Use **Save As** to keep a document in a folder of your choice. Uninstalling the main app removes its private state.

## Source

The emulator core and face renderer come from Emu28+ commit `32910e57f5e277c61f59cc4f2a90a327c7484b9e`. The core files in `app/src/main/cpp/core` use the Android port’s filename conventions. They match that commit byte for byte, except for the Android changes recorded as patches in `app/src/main/cpp/core-patches`. Besides the annunciator renderer, these carry the faceplate key-hold changes of Emu28+ `31e25e87b657b8555c4f2ffe58a3eee9c99aa374` until the next core update: `keyboard.c` is that commit's, `kml.c` and `kml.h` add its `KmlButtonAt`, `KmlReleaseButton` and the PC keyboard marker in `RunKey`, and `Emu28.h` declares that marker (`bKeyboardPc`). `tools/check-core` verifies this offline. The fixed-window annunciator renderer uses an Android bitmap adapter. The Android activity, JNI bridge, printer simulator, and Win32 compatibility layer derive from Régis Cosnier’s Android port at `e7260ae4ad1dc89d71562ed30a26c5721bca7638`. See the upstream history, original notices, and font licenses in the calculator assets. `core/face/VENDOR.md` is shared with the Windows build: on Android, `app/CMakeLists.txt` defines `NP_FACE_EMBED`, and FACE.md is in the Emu28+ repository.

- [Emu28 for Android](https://github.com/dgis/emu28android)
- [ROM provenance](ROM-MANIFEST.txt)

The launcher artwork uses the default Adaptive face. Display settings control whether the face fills the view and whether its LCD stretches along with it. Key hit areas extend into adjacent gaps by default. **Add to Home Screen** saves a shortcut to the current faceplate.

## Build

Use a full Git checkout, Python 3.9 or later, JDK 17 or 21, and the Android SDK. Set `ANDROID_HOME` and install platform 35, build-tools 35.0.0, CMake 3.22.1, and NDK 27.2.12479018. The wrapper supplies Gradle.

```sh
tools/build-release
./gradlew :app:testReleaseUnitTest
python3 tests/check-assets.py dist/Emu28Plus-unsigned.apk dist/Emu28Plus-PhotoFaceplates-unsigned.apk
```

The release script writes aligned unsigned APKs to `dist`. Set `PLUS_KEYSTORE` to a keystore path and supply `PLUS_STORE_PASSWORD` through the environment to sign both APKs with the `hpplus` alias. The main app checks the companion’s signature before opening its assets.

The Adaptive skins use the desktop face parser and rasterizer. Android owns the viewport, zoom gestures, and rotation. These HP-28C skins have a single open-clamshell layout in both orientations.

## Versioning

Releases are numbered MAJOR.MINOR.BUILD.FACE, followed by `-previewN` for a preview, for example `1.40.0.0-preview4` before the public `1.40.0.0`, and tagged `plus-` followed by that name. MAJOR and MINOR come from the Windows core in `app/src/main/cpp/core/VERSION.plus`. BUILD counts the public Android releases on that base, FACE faceplate-only public updates, and *N* the previews, a count shared with Windows (0 for a public release); they are set in `gradle.properties` as `plusBuild`, `plusFace` and `plusPreview`. Releases before 1.40.0.0-preview4 were numbered MAJOR.MINOR.BUILD.FACE-android*N*.

The versionCode is `(((MAJOR×100 + MINOR)×100 + BUILD)×100 + FACE)×1000` plus *N*, or plus 999 for a public release, so every release installs over the previous one and a public release over its previews. Give each published preview the next preview number. `tools/check-version` fails if the versionCode does not exceed every earlier release tag, or if a tagged commit builds a different versionName.

## Verification

Run `tools/check.sh` while developing. [RELEASING.md](RELEASING.md) lists the checks for publishing. See the [changelog](CHANGELOG.md) and [third-party notices](THIRD-PARTY-NOTICES.md) for release history and licenses.

| Command | Checks |
| --- | --- |
| `tools/check.sh --quick` | Version history, local core and shared pins, shell syntax, native tests, fixed RLE inputs with clang, and KML source assets. No Android SDK needed. |
| `tools/check.sh` | Quick checks plus JVM tests for the app and shared layer. |
| `tools/check.sh --full` | Also compare upstream pins, run the shared host tests, build both release APKs, run lint, check native 16 KB page alignment and verify packaged assets against source. |
| `tools/check.sh --release` | Full checks with strict release numbering and 60 seconds of RLE fuzzing seeded with the fixed inputs. Requires clang. |

Use a checkout with tags. Between releases the development tiers accept an unchanged versionName and versionCode from an ancestor tag. Standalone `tools/check-version` and `--release` require a higher code after that tag.

Full checks reuse the pinned Nonpareil Git objects in `build/nonpareil.git` and regenerate the renderer comparison on each run. Set `NONPAREIL_DIR` and `EMUPLUS_COMMON` to existing local clones to check both upstream pins without fetching them.

`make -C tests/native` runs the debugger against the production core, the bitmap decoder and the JNI face switch under AddressSanitizer and UndefinedBehaviorSanitizer. It needs a C compiler and a JDK for `jni.h`. `make -C tests/fuzz replay` replays the fixed decoder inputs. `make -C tests/fuzz` runs libFuzzer.

### Device checks

On a dedicated device with a display cutout (real or emulated), run `./gradlew :app:connectedDebugAndroidTest`. It checks all five full-window screens in portrait and landscape. Add `-Pandroid.testInstrumentationRunnerArguments.screenInsets=true` to save screenshots in `insets/` under the app's external files directory.

The release device check performs a clean installation of the signed release APKs in `dist` on the device named by `ANDROID_SERIAL`, then removes its three test packages. Give it the path of a lock file shared by everyone using that device, and an empty evidence directory.

```sh
tests/device/build "$PWD/probe"
ANDROID_SERIAL=<device> tests/device/run "$DEVICE_LOCK" "$PWD/probe/check.apk" "$PWD/evidence"
```

## Notices

The emulator is distributed under the GNU General Public License, version 2 or (at your option) any later version ([COPYING.TXT](COPYING.TXT)).

The Adaptive faces use three fonts derived from TeX Gyre Heros 2.004 by B. Jackowski and J. M. Nowacki. They are subset and renamed Nonpareil Heros 28C, as the GUST Font License requires for modified versions. The license and the original font's readme are in `app/src/main/assets/calculators`.

The ROM images are copyright by HP, and HP has allowed their distribution
for decades. [ROM-MANIFEST.txt](ROM-MANIFEST.txt) lists its source and checksum.
