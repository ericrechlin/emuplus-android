# Emu48+ for Android

Use **New** in the navigation menu to choose among the 38G, 39G, 39g+, 39gs, 40G, 40gs, 48gII, 48GX, 48SX, 49G, 49g+, and 50g. The calculator firmware and ROM patches are included. **Save As** and **Open** use Android's document picker.

Install **Emu+ Photo Faceplates** alongside the main app for the Photo entries in **Change KML Script**. Both packages must have the same Android signing certificate. The main app reads the companion's assets using a package context after checking the certificate. Selecting a built-in script copies its dependencies to private app storage so the native face renderer can open its fonts and artwork.

The emulator uses the Emu48+ Windows core at the commit pinned in `cores/cores.ini` (see `cores/README.md`). The native build compiles the vendored C files, including the Saturn CPU, KML parser, guarded patch loader, state reader, vector face renderer, and the SD-card hardware. The Android window and input layer are based on Régis Cosnier's Emu48 for Android 3.2 at `0e5908bcbcb068019ac5ea7ec1b2f52bbe9eb809`. See [the app's ReadMe](app/src/main/assets/about-f48.txt) for credits and license information, [firmware sources, digests, and copyright](ROM-MANIFEST.txt), and the license files accompanying the skins. The upstream Emu48 for Android ReadMe is kept as [ReadMe.txt](ReadMe.txt).

The program as a whole is licensed under the GNU General Public License, version 2 or (at your option) any later version ([LICENSE-GPL.TXT](LICENSE-GPL.TXT)), including the vendored vector face renderer. The USB serial driver is MIT-licensed ([LICENSE-MIT.TXT](LICENSE-MIT.TXT)). The SHA-256 adapter uses Brad Conte's public-domain implementation from B-Con/crypto-algorithms at `cfbde48414baacf51fc7c74f275190881f037d32`.

The launcher artwork uses the default Adaptive face. Display settings control whether the face fills the view and whether its LCD stretches along with it. Key hit areas extend into adjacent gaps by default. **Add to Home Screen** saves a shortcut to the current faceplate.

## Cards and Flash ROM

On an HP 48SX or 48GX, open **Settings → Memory Cards HP48** to choose a Port 2 card. Changing cards clears the stack. If the card is merged with calculator memory, save your work before making a change. If Emu+ reports a failed write, try again before closing the calculator. If another app changed the card file, save your copy under another name.

On an HP 49G, 49g+ or 50g, open **Tool → Manage Flash ROM (HP49)...** to create a Flash ROM file or choose **Load Flash ROM file...** to use an existing one. Keep the file with the calculator state. A backup excludes Flash ROM, so restoring it leaves Port 2 unchanged. After you first store an object in Port 2, reopening the calculator or changing the faceplate may restart it once. This clears the stack but keeps variables.

If the Flash ROM file can’t be written, choose **Save as File…**. When you save a recovered copy separately, open the matching calculator and load the new Flash ROM file. If there’s no space for a private copy, unsaved changes to Port 2 can be lost.

On the HP 49g+ and 50g, open **Tool → Manage SD Card (HP 49g+/50g)** or **Settings → Memory Cards HP49/50 → SD Card** to create, select, import, or eject an image. The app stores created images and imported copies in its own storage. Save the calculator state to reopen it with its mounted image.

## Build

Build, checks and packaging are described in the [README of the repository](../README.md); the checks are `tools/check.sh` at the top.

The skin catalog is generated from the shipped KML scripts and their transitive includes. Run `python3 tools/skin_catalog.py --check` to verify it.
