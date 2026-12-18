# Emu42+ for Android

Emu42+ opens an HP 42S on first launch. Use **New** to choose among 13 calculator models. The application includes the ROMs, 82 Adaptive layouts, fonts, and keyboard mappings. Paired faces switch their artwork, LCD, and touch targets when the device rotates.

Install **Emu42+ Photo Faceplates** alongside Emu42+ to add 15 Photo layouts to the chooser. The packages must have the same Android signing certificate. Open **Change KML Script** to change the current calculator’s face without clearing memory. Use **Save As** to keep a named state and **Open** to restore it. The navigation menu also includes the upstream printer simulator, audio, haptics, and LCD settings.

The launcher artwork uses the default Adaptive HP 42S face. Display settings control whether the face fills the view and whether its LCD stretches along with it. Key hit areas extend into adjacent gaps by default. **Add to Home Screen** saves a shortcut to the current faceplate.

## Source and build

Christoph Giesselink wrote Emu42. This port builds the Emu42+ core and face renderer from the commit pinned in `cores/cores.ini` (see `cores/README.md`). Régis Cosnier wrote the Android port and Win32 compatibility layer. Its upstream history through `ee1e48b298775fb5ade028363c601d97da21ec18` is included here. Eric Rechlin contributed the Real Calcs faceplates and calculator ROM collection. The face parser and rasterizer include Nonpareil code. See the license files in the repository and in the Adaptive package. Windows core: Emu42+ commit `11fc0ccec37209299fdb23b58650ebc6b34d1a96` · [Android upstream](https://github.com/dgis/emu42android/tree/ee1e48b298775fb5ade028363c601d97da21ec18)

Build, checks and packaging are described in the [README of the repository](../README.md); the checks are `tools/check.sh` at the top. The old stand-alone build, packaging and release scripts of this calculator are gone.

## License

Emu42+ for Android is distributed under the GNU General Public License, version 2 or (at your option) any later version ([COPYING.TXT](COPYING.TXT)). The Emu42 core, the Android port and the face renderer (`app/src/main/cpp/core/face/`) are all GPL-2.0-or-later. Third-party components and their licenses (stb_truetype, LodePNG, TeX Gyre Heros, AndroidX) are listed in the app's About text, `app/src/main/assets/ReadMe.txt`, which ships with the GPL and Apache 2.0 texts.

The ROM images are copyright by HP, and HP has allowed their distribution
for decades. `ROM-MANIFEST.txt` lists each image's SHA-256.
