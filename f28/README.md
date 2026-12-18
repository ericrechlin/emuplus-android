# Emu28+ for Android

Emu28+ opens an HP-28C with 64 KB of RAM and ROM revision 1CC on first launch. The main app includes Eric Rechlin’s Adaptive and Adaptive (Compact) faceplates. Install **Emu28+ Photo Faceplates** alongside it to add the Photo (XL) skin. Open the menu and choose **Change KML Script** to switch faces while keeping the stack.

The Android menu provides saved documents, RAM backups, object transfer, printer simulation, sound, haptic feedback, and display settings. The initial calculator uses an app-private state file. Use **Save As** to keep a document in a folder of your choice. Uninstalling the main app removes its private state.

## Source

The emulator core and face renderer come from the Emu28+ repository at the commit pinned in `cores/cores.ini` (see `cores/README.md`). The fixed-window annunciator renderer uses an Android bitmap adapter. The Android activity, JNI bridge, printer simulator, and Win32 compatibility layer derive from Régis Cosnier’s Android port at `e7260ae4ad1dc89d71562ed30a26c5721bca7638`. See the upstream history, original notices, and font licenses in the calculator assets. `core/face/VENDOR.md` is shared with the Windows build: on Android, `app/CMakeLists.txt` defines `NP_FACE_EMBED`, and FACE.md is in the Emu28+ repository.

- [Emu28 for Android](https://github.com/dgis/emu28android)
- [ROM provenance](ROM-MANIFEST.txt)

The launcher artwork uses the default Adaptive face. Display settings control whether the face fills the view and whether its LCD stretches along with it. Key hit areas extend into adjacent gaps by default. **Add to Home Screen** saves a shortcut to the current faceplate.

## Build

Build, checks and packaging are described in the [README of the repository](../README.md); the checks are `tools/check.sh` at the top. The old stand-alone build, packaging and release scripts of this calculator are gone.

