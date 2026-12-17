# Emu71+ for Android

Emu71+ emulates the HP-71B. When there is no calculator to open, it starts one with the Adaptive 7:9 face. The main app includes Eric Rechlin’s eight Adaptive layouts, the HP-71B system ROM, and 19 plug-in modules. In **Port Configuration**, **Modules** lists them by name and adds the one you choose to the port; Save plugs it in: as the Emu71 manual asks, and as on a real HP-71B, it switches a running calculator off, changes the modules while it is off and switches it on again. (A module pulled while the HP-71B runs can leave it unable to configure the next one, `ERR:Insufficient Memory`.) The HP-IL Interface, FORTH/Assembler ROM and Math Pac come from hpcalc.org; the other HP modules, CMT Tools and Zengrange Zenwand from Sylvain Côté’s HP-71 Compendium (the HP 5061-7246 Diagnostic ROM goes in Port 1, where it replaces the system ROM and shows its SELECT TEST menu; empty Port 1 and press ON to get the HP-71B back); the JPC ROM Version F, Joe Horn’s Symbolix ROM and Scott Adams’s Pirate Adventure ROM from [J-F Garnier’s site](https://www.jeffcalc.hp41.eu/emu71/index.html). Use **Change KML Script** to change the face of a running calculator.

Install **Emu71+ Photo Faceplates** to add the photographic HP-71B to the same chooser. Both apps must have the same signing certificate. Installing or removing the companion refreshes the chooser. The main package is `org.emu71.plus` and can coexist with earlier Emu71 apps.

Adaptive skins use the Emu71+ vector renderer, including Compact geometry, independent LCD pixel proportions, pressed-key artwork, and paired portrait and landscape faces. Android renders the two orientations at load time and scales the resulting surfaces during pinch zoom and window resizing. Rotation changes the artwork and key hit boxes while the calculator continues running. The Photo skin has a single landscape layout.

The launcher artwork uses the default Adaptive face. Display settings control whether the face fills the view and whether its LCD stretches along with it. Key hit areas extend into adjacent gaps by default. **Add to Home Screen** saves a shortcut to the current faceplate.

## Build

Use a full Git clone, Python 3, JDK 17 or 21, Android SDK 35 with build-tools 35.0.0, CMake 3.22.1, and NDK 27.2.12479018. Set `ANDROID_HOME` to that SDK.

```sh
./gradlew :app:assembleRelease :photofaces:assembleRelease
python3 tools/package-release.py build/distribution
```

The distribution directory contains two unsigned, aligned APKs, the source archive, `SOURCE-COMMIT`, `ROM-MANIFEST.txt` and `SHA256SUMS`. To sign both APKs, provide the release keystore path in `HPPLUS_KEYSTORE` and the password in `HPPLUS_PASS`, then add `--sign` to the Python command. The key alias is `hpplus`. The build reads all calculator assets from the checkout.

File timestamps come from Git committer times in UTC. Byte-identical Windows skin assets retain their original Git times recorded in the skin manifest. Other direct assets use their Android commit, generated resources use their inputs or the module’s resource/configuration date, and native libraries use the native source/configuration date. Dex and profiles use the Java/configuration date. Dependency metadata uses the configuration date. The source archive uses each file’s commit date.

## Tests and releases

`tools/check.sh` runs every check that needs no device, including `./gradlew :app:hostTests`. [RELEASING.md](RELEASING.md) describes the version scheme and the release steps, and [CHANGELOG.md](CHANGELOG.md) lists the changes.

## Sources and credits

Christoph Giesselink wrote Emu71. Régis Cosnier developed the Android port. This project continues the reviewed Android implementation of Emu71 for Android (commit `378fe71` of the fork this project started from), which descends from `dgis/emu71android`. The complete upstream Android history is retained in Git. The HP-71B face renderer and parts of the core come from the Emu71+ repository at the commit pinned in `cores/cores.ini` (see `cores/README.md`). The imported sources are in `vendor/emu71plus`. Android adapters supply the device display, asset and document access, settings, sound, HP-IL transport, and JNI integration.

Eric Rechlin supplied the calculator faceplates. The bundled TeX Gyre Heros fonts and their licenses accompany the Adaptive faces. ROM provenance and hashes are in the ROM manifest. See [the ROM inventory](doc/bundled-roms.md) and [the software license](COPYING.TXT).
