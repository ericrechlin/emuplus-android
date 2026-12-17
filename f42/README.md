# Emu42+ for Android

Emu42+ opens an HP 42S on first launch. Use **New** to choose among 13 calculator models. The application includes the ROMs, 82 Adaptive layouts, fonts, and keyboard mappings. Paired faces switch their artwork, LCD, and touch targets when the device rotates.

Install **Emu42+ Photo Faceplates** alongside Emu42+ to add 15 Photo layouts to the chooser. The packages must have the same Android signing certificate. Open **Change KML Script** to change the current calculator’s face without clearing memory. Use **Save As** to keep a named state and **Open** to restore it. The navigation menu also includes the upstream printer simulator, audio, haptics, and LCD settings.

The launcher artwork uses the default Adaptive HP 42S face. Display settings control whether the face fills the view and whether its LCD stretches along with it. Key hit areas extend into adjacent gaps by default. **Add to Home Screen** saves a shortcut to the current faceplate.

## Source and build

Christoph Giesselink wrote Emu42. This port builds the Emu42+ core and face renderer from commit `11fc0ccec37209299fdb23b58650ebc6b34d1a96`. Four core files are ahead of it, with the faceplate key-hold changes of Emu42+ `300f715c5e5db972799550f1d6a0f806b88885d2` until the next core update: `keyboard.c` is that commit's, `kml.c` and `kml.h` add its `KmlButtonAt`, `KmlReleaseButton` and the PC keyboard marker in `RunKey`, and `Emu42.h` declares that marker (`bKeyboardPc`). Régis Cosnier wrote the Android port and Win32 compatibility layer. Its upstream history through `ee1e48b298775fb5ade028363c601d97da21ec18` is included here. Eric Rechlin contributed the Real Calcs faceplates and calculator ROM collection. The face parser and rasterizer include Nonpareil code. See the license files in the repository and in the Adaptive package. Windows core: Emu42+ commit `11fc0ccec37209299fdb23b58650ebc6b34d1a96` · [Android upstream](https://github.com/dgis/emu42android/tree/ee1e48b298775fb5ade028363c601d97da21ec18)

Use the Gradle wrapper with JDK 17 or 21, Android SDK 35, Build Tools 35.0.0, CMake 3.22.1, and NDK 27.2.12479018. Set `ANDROID_HOME` to the SDK directory. From a full clone, run

```sh
python3 tools/catalog.py
(cd app/src/main/cpp/core && sha256sum -c ../../../../../tools/core.sha256)
./gradlew --no-build-cache :app:testReleaseUnitTest :app:assembleRelease :photofaces:assembleRelease
python3 tools/package.py dist --source
```

Before a release, run `tools/check.sh --release` (catalog, core checksums, version identity, tool tests, the vendored face renderer, core provenance and the JVM unit tests) and follow [RELEASING.md](RELEASING.md). Set `BUILD_LOCK` to a lock file to serialize the Gradle step with other builds on a shared machine.

The APKs in `dist` are unsigned and ZIP-aligned. Sign both with the same key using Android Build Tools’ `apksigner`. The version name is MAJOR.MINOR.BUILD.FACE, followed by `-previewN` for a preview, for example 1.33.0.0-preview4 before the public 1.33.0.0. MAJOR and MINOR come from `plusver.h`; BUILD (the public Android releases on that base), FACE (faceplate-only public updates) and the preview number come from `version.properties`. The version code is `(((MAJOR×100 + MINOR)×100 + BUILD)×100 + FACE)×1000` plus the preview number, or plus 999 for a public release, so a release installs over its previews. The Photo Faceplates application has its own version in `version.properties`, raised only when its faceplates change. Before a release, raise `androidRevision` and run `python3 tools/check_version.py --release`; afterwards add the release to `tools/released-versions.tsv`. The ROM manifest records each bundled image’s SHA-256 and provenance.

## License

Emu42+ for Android is distributed under the GNU General Public License, version 2 or (at your option) any later version ([COPYING.TXT](COPYING.TXT)). The Emu42 core, the Android port and the face renderer (`app/src/main/cpp/core/face/`) are all GPL-2.0-or-later. Third-party components and their licenses (stb_truetype, LodePNG, TeX Gyre Heros, AndroidX) are listed in the app's About text, `app/src/main/assets/ReadMe.txt`, which ships with the GPL and Apache 2.0 texts.

The ROM images are copyright by HP, and HP has allowed their distribution
for decades. `ROM-MANIFEST.txt` lists each image's SHA-256.
