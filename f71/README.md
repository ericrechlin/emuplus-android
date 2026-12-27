# Emu71+ for Android

Emu71+ emulates the HP-71B. When there is no calculator to open, it starts one with the Adaptive 7:9 face. The main app includes Eric Rechlin’s eight Adaptive layouts and a Large Screen faceplate, the HP-71B system ROM, and three plug-in modules from hpcalc.org: the HP-IL Interface, the FORTH/Assembler ROM and the Math Pac. In **Port Configuration**, **Modules** lists them by name and adds the one you choose to the port; Save plugs it in: as the Emu71 manual asks, and as on a real HP-71B, it switches a running calculator off, changes the modules while it is off and switches it on again. (A module pulled while the HP-71B runs can leave it unable to configure the next one, `ERR:Insufficient Memory`.) You can also load your own module image files there. Use **Change KML Script** to change the face of a running calculator.

Install **Emu+ Photo Faceplates** to add the photographic HP-71B to the same chooser. Both apps must have the same signing certificate. Installing or removing the companion refreshes the chooser. Emu+ can be installed beside Emu71 for Android.

Adaptive skins use the Emu71+ vector renderer, including Compact geometry, independent LCD pixel proportions, pressed-key artwork, and paired portrait and landscape faces. Android renders the two orientations at load time and scales the resulting surfaces during pinch zoom and window resizing. Rotation changes the artwork and key hit boxes while the calculator continues running. The Photo skin has a single landscape layout.

The launcher artwork uses the default Adaptive face. Display settings control whether the face fills the view and whether its LCD stretches along with it. Key hit areas extend into adjacent gaps by default. **Add to Home Screen** saves a shortcut to the current faceplate.

## Entering a program

Choose **Edit → Load Program…** to open a file. To paste text, use **Edit → Paste Stack** at the blinking cursor. Start with an empty command line for several lines of BASIC. Each line can contain up to 95 characters. Emu+ presses END LINE after each line of a multiline paste.

If Emu+ can’t keep a copy before loading a program or pasting multiple lines, choose **Cancel** to save your work first. With **Automatically Save Files** off, Emu+ uses a private copy and leaves your state file unchanged.

## Build

Build, checks and packaging are described in the [README of the repository](../README.md); the checks are `tools/check.sh` at the top.

## Sources and credits

Christoph Gießelink wrote Emu71. Régis Cosnier developed the Android port. It descends from `dgis/emu71android`. The HP-71B face renderer and parts of the core come from the Emu71+ repository at the commit pinned in `cores/cores.ini` (see `cores/README.md`). The imported sources are in `vendor/emu71plus`. Android adapters supply the device display, asset and document access, settings, sound, HP-IL transport, and JNI integration.

Eric Rechlin supplied the calculator faceplates. The bundled TeX Gyre Heros fonts and their licenses accompany the Adaptive faces. ROM provenance and hashes are in the ROM manifest. See [the ROM inventory](doc/bundled-roms.md) and [the software license](COPYING.TXT).
