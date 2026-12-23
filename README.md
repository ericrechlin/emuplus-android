# Emu+ for Android

One app for the HP calculators Emu28+, Emu42+, Emu48+ and Emu71+ emulate: the 10B to 42S, the 28C/28S, the 38G to 50g, and the 71B. Open it and it shows the calculator you used last; **New** shows one list of all models, grouped by kind. All ROMs are included. It needs Android 6.0 or later.

## Install and first steps

1. Copy `emuplus-0.1.apk` to the phone or tablet and open it. Android asks once whether it may install apps from there.
2. Open Emu+ and choose a calculator from the list.
3. The menu is behind the three dots at the top left, or swipe in from the left edge. **New...** starts another calculator and **Settings...** has the display, sound and vibration.
4. The app keeps the calculator you are using, saved to a file or not. If **New...** asks whether to save changes, Yes saves it to a file and No deletes it. **Save As...** saves it at any time. The files also work in the Windows programs. Uninstalling the app removes everything except the files you saved.

If a test build from before 0.1 is installed, save its calculators to files first, then uninstall it: version 0.1 has a new key, and Android does not install it over the test builds. The same goes for the test builds of the photo faceplates.

## Photo faceplates

The photographic faceplates of all four calculators are one optional second package, **Emu+ Photo Faceplates** (`emuplus-photo-faceplates-0.1.apk`, application id `org.emuplus.photos`). Install it beside Emu+ and they appear in **Change KML Script**. Both packages must be signed with the same key.

## How it is built

- `app/` is the shell: the launcher, the list of models (`assets/models.tsv`), and the router that opens a saved calculator by reading the first bytes of the file, not its name.
- `shared/` is the Android layer all four calculators use: the screen, input, state handling, settings, and the native glue (`shared/cpp`). One copy of the source, one copy in the APK.
- `f28/ f42/ f48/ f71/` are the four calculators, each a library module with its own native library (`libnative-f28.so` and so on), its faceplates, ROM notes and release notes. Their layout is the layout of Régis Cosnier's Emu28, Emu42, Emu48 and Emu71 for Android, so his later changes can be merged in with `git merge -X subtree=fNN/` (see `docs/MERGING.md`).
- Each calculator runs in its own Android process (`:f28`, `:f42`, `:f48`, `:f71`). Only one native library is loaded per process, so all four use the same Java class `org.emulator.calculator.NativeLib` and the same JNI names. `Family.java` tells the shared code which calculator the process is.
- `photos/` is the photo faceplate package: assets only, one folder per calculator family.
- `tools/skins.py` takes the faceplates and key maps from the same commits as the cores (`python3 tools/skins.py verify`).
- `cores/` and `tools/cores.py` take the four Windows cores from the emu28plus, emu42plus, emu48plus and emu71plus repositories at a pinned commit, with our changes as patch files. `python3 tools/cores.py status` shows what is new; see `cores/README.md`.

## Build

JDK 17 or 21, the Android SDK (platform 35, build tools 35.0.0, NDK 27.2.12479018, CMake 3.22.1):

```sh
echo "sdk.dir=$ANDROID_HOME" > local.properties
./gradlew :app:assembleRelease :photos:assembleRelease
```

The two packages come out unsigned (`app-release-unsigned.apk`, `photos-release-unsigned.apk`): Android installs them only after you sign both with one key of your own, for example with `apksigner` from the build tools. Every file in them has the date and time of its own last change (UTC), which the build reads from the Git history, so a clone has to be a full one. The application id is `org.emuplus.app`.

## Source

`tools/source-zip.py DIR` writes `emuplus-VERSION-source.zip`, the whole source of one commit. It belongs to every release: offer it beside the packages, because the license asks for the source at the place where the app is. The app builds from the unpacked ZIP alone, as described above; Git is not needed. Each file in it has the time of its own last change; `file-times.txt` lists these times for the build. With the same tools it gives the same unsigned packages, byte for byte.

## Checks

```sh
tools/check.sh --quick   # the cores, the fonts, the host tests of all four calculators and of the shared layer
tools/check.sh           # also the JVM unit tests of every module
tools/check.sh --full    # also the release build and the 16 KB page check
```

None needs a phone. `tools/cores.py verify --upstream` (with `EMU28PLUS_REPO` and the three other variables pointing to clones of the Windows repositories) also rebuilds every vendored core from its pinned commit. The device tests are instrumented tests: `tools/build-device-tests f48 DIR` builds one calculator into the app's own process so the tests can run in it (`f48` can be `f28`, `f42` or `f71`), and signs it with a test key it makes itself; the shared tests (gestures, frames, Save As and reload) run for every calculator, and each calculator's own device tests under `fNN/app/src/androidTest` run with it.

## License

GNU General Public License, version 2 or (at your option) any later version ([LICENSE](LICENSE)). Third-party parts and their licenses are listed in [NOTICE](NOTICE) and in each calculator's folder.

HP, Hewlett-Packard and their logos are trademarks of HP Inc or Hewlett Packard Enterprise Company.
