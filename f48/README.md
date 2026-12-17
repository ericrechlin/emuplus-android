# Emu48+ for Android

Emu48+ opens an HP 48GX on first launch. Use **New** in the navigation menu to choose among the 38G, 39G, 39g+, 39gs, 40G, 40gs, 48gII, 48GX, 48SX, 49G, 49g+, and 50g. The calculator firmware and ROM patches are included. **Save As** and **Open** use Android's document picker.

Install **Emu48+ Photo Faceplates** alongside the main app for the Photo entries in the calculator chooser. Both packages must have the same Android signing certificate. The main app reads the companion's assets using a package context after checking the certificate. Selecting a built-in script copies its dependencies to private app storage so the native face renderer can open its fonts and artwork.

The emulator uses the Emu48+ Windows core at the commit pinned in `cores/cores.ini` (see `cores/README.md`). The native build compiles the vendored C files, including the Saturn CPU, KML parser, guarded patch loader, state reader, vector face renderer, and the SD-card hardware. The Android window and input layer are based on Régis Cosnier's Emu48 for Android 3.2 at `0e5908bcbcb068019ac5ea7ec1b2f52bbe9eb809`. See [the app's ReadMe](app/src/main/assets/ReadMe.txt) for credits and license information, [firmware sources, digests, and copyright](ROM-MANIFEST.txt), and the license files accompanying the skins. The upstream Emu48 for Android ReadMe is kept as [ReadMe.txt](ReadMe.txt).

The program as a whole is licensed under the GNU General Public License, version 2 or (at your option) any later version ([LICENSE-GPL.TXT](LICENSE-GPL.TXT)), including the vendored vector face renderer. The USB serial driver is MIT-licensed ([LICENSE-MIT.TXT](LICENSE-MIT.TXT)). The SHA-256 adapter uses Brad Conte's public-domain implementation from B-Con/crypto-algorithms at `cfbde48414baacf51fc7c74f275190881f037d32`.

The launcher artwork uses the default Adaptive face. Display settings control whether the face fills the view and whether its LCD stretches along with it. Key hit areas extend into adjacent gaps by default. **Add to Home Screen** saves a shortcut to the current faceplate.

On the HP 49g+ and 50g, open **Tools → Manage SD Card (HP 49g+/50g)** or **Settings → Memory Cards HP49/50 → SD Card** to create, select, import, or eject an image. The app stores created images and imported copies in its own storage. Save the calculator state to reopen it with its mounted image.

## Build

Use a full Git clone, Python 3.9 or later, JDK 17 or 21, and the Android SDK. Set `ANDROID_HOME` to the SDK directory. Install platform 35, build tools 35.0.0, NDK 27.2.12479018, and CMake 3.22.1.

```sh
./tools/build-release.sh dist
```

This builds and aligns both unsigned release APKs. For signed packages, set `HPPLUS_KEYSTORE` and `HPPLUS_PASSWORD` in the environment, using the key alias `hpplus`, and run `./tools/build-release.sh dist --sign`. The package identities are `org.emu48.plus` and `org.emu48.plus.photofaces`.

The version name is `MAJOR.MINOR.BUILD.FACE`, followed by `-previewN` for a preview, for example `1.68.1.0-preview5` before the public `1.68.1.0`. MAJOR and MINOR come from the Windows core's `vendor/emu48plus/PLUSVER.H`; BUILD (the public Android releases on that service pack, where the public Emu48+ 1.68 is 1.68.0.0), FACE (faceplate-only public updates) and the preview number come from `android-release.properties`. The version code is the four fields in base 100, times 1000, plus the preview number, or plus 999 for a public release. Give every published preview the next preview number, a count shared with Windows. `python3 tools/version.py` prints the name, code, and release tag. `--check` fails if the code isn't newer than every existing release tag. The release script runs that check and names the APKs `emu48plus-<version>.apk` and `emu48plus-<version>-photo-faceplates.apk`.

APK entries carry UTC modification times from Git. An unchanged Windows skin asset retains its original Git timestamp from the Windows skin archive. Other copied assets use their last change in this repository. Native libraries, bytecode, and Android resources use the latest change to their corresponding inputs or build configuration. Dependency metadata uses the build configuration date. Signature records are produced by Android's signing tool.

Run `tools/check.sh` for local [checks](tools/tests/README.md). Before a release, run `tools/check.sh --release` and follow [RELEASING.md](RELEASING.md). Changes are listed in [CHANGELOG.md](CHANGELOG.md).

The skin catalog is generated from the shipped KML scripts and their transitive includes. Run `python3 tools/skin_catalog.py --check` to verify it. The same logical ROM filename can select different firmware. The 49G uses 1.19-6, the 48gII and 49g+ use 2.15, and the 50g uses 2.10.
