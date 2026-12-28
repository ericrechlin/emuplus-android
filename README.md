# Emu+ 1.1 for Android

Emu+ puts 27 HP calculators in one Android app. It includes the ROMs and runs on Android 6.0 or later. Version 1.1 uses the same four Windows emulators as 1.0. See [what changed in 1.1](shared/CHANGELOG.md) and the notes for [Emu28+](f28/CHANGELOG.md), [Emu42+](f42/CHANGELOG.md), [Emu48+](f48/CHANGELOG.md) and [Emu71+](f71/CHANGELOG.md).

## Install and first steps

1. Open `emuplus-1.1.apk` on your phone or tablet. Allow installation from that source if Android asks. To keep your 1.0 calculators and settings, install the update over 1.0.
2. Choose a calculator. The next time you open the app, it returns to the last calculator you used.
3. Tap the menu button at the top left or swipe in from the left edge. **New...** lists the models by type. **Settings** controls the display, sound and vibration. **Help** starts with Android instructions, followed by the original Windows manual.

## Keeping your work

**Save As...** puts your calculator in a state file you choose. **Save** updates it. **Open...** restores a state file. The corresponding Windows emulator also reads these files. Uninstalling Emu+ removes private copies, so save important work outside the app.

- **Automatically Save Files** is on by default in **Settings**. When you leave the app, Emu+ saves to the calculator’s file if it has one. With the setting off, Emu+ keeps changes privately and leaves your file alone until you save. It also keeps a calculator you haven’t named yet.
- If **New...**, **Open...** or **Close** asks whether to save changes, **Yes** saves them, **No** continues without saving them and the Android Back button cancels. Choosing **No** can lose the changes when the calculator closes.
- Before replacing a calculator, **Open...** tries to keep a temporary copy so it can recover if the other file won’t open. If there’s no room, choose **Cancel** and free some space or use **Save As...**. **Open without a copy** can lose unsaved changes even if the new file won’t open.
- If the app opens a recovery copy without a filename, choose **Save As...**. If another app changed your file, **Open That File** opens the changed version. Save your own work under a new name first.

## Faceplates

Open **View → Change KML Script...** to change the faceplate. To add photos, install **Emu+ Photo Faceplates** (`emuplus-photo-faceplates-1.1.apk`) alongside Emu+. Both packages need the same signing certificate. The Photo app’s ID is `org.emuplus.photos`.

Photo Faceplates 1.0 still works. Install 1.1 for the HP-28 keyboard updates, the letter keys of the HP-20S and HP-21S and the corrected HP-27S picture. To use a custom Adaptive faceplate, select its KML folder and include the `.face` file and other files the script names.

For fine gaps between the dots on a dot-matrix display, turn on **Settings → UI → Show the LCD pixel borders**. The option is off by default.

## Loading objects and pasting text

Wait until the calculator is idle before using **Load Object...**. By default, the app asks whether to show the warning next time. **No** opens the file picker and turns off the warning. To restore it, turn on **Show Load Object Warning** in **Settings**.

On all models except the HP-71B, **Paste Stack** recognizes calculator symbols such as →, π, ≤ and the minus sign. On an HP 48GX, `12″` becomes the text `12?`. On calculators that accept only numbers, that paste leaves the registers alone.

The HP-71B has **Load Program…** in place of **Load Object...**. Use **Paste Stack** for one line at the blinking cursor or several lines at an empty prompt. Each line can contain up to 95 characters. If the app can’t keep a copy before loading a program or pasting multiple lines, it asks whether to continue.

## RAM cards and Flash ROM

On an HP 48SX or 48GX, changing a RAM card restarts the calculator and clears the stack. A merged card can also lose variables. If you need the contents, cancel and save the calculator first.

On an HP 49G, 49g+ or 50g, use **Tool → Manage Flash ROM (HP49)...** to create or load a Flash ROM file. Keep it with the matching state file. **Restore Backup** leaves Port 2 unchanged. If Emu+ can’t write the Flash ROM, use **Save as File…** to keep Port 2 in a new file before continuing. See [Emu48+](f48/README.md) for details.

## How it is built

- `app/` is the shell: the launcher, the list of models (`assets/models.tsv`), and the router that opens a saved calculator by reading the first bytes of the file, not its name.
- `shared/` is the Android layer all four calculators use: the screen, input, state handling, settings, and the native glue (`shared/cpp`). One copy of the source, one copy in the APK.
- `f28/ f42/ f48/ f71/` are the four calculators, each a library module with its own native library (`libnative-f28.so` and so on), its faceplates, ROM notes and release notes. Their layout is the layout of Régis Cosnier's Emu28, Emu42, Emu48 and Emu71 for Android, so his later changes can be merged in with `git merge -X subtree=fNN/` (see `docs/MERGING.md`).
- Each calculator runs in its own Android process (`:f28`, `:f42`, `:f48`, `:f71`). Only one native library is loaded per process, so all four use the same Java class `org.emulator.calculator.NativeLib` and the same JNI names. `Family.java` tells the shared code which calculator the process is.
- `photos/` is the photo faceplate package: assets only, one folder per calculator family.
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
