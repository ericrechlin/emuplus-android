# Emu+ for Android

One app for the HP calculators Emu28+, Emu42+, Emu48+ and Emu71+ emulate: the 10B to 42S, the 28C/28S, the 38G to 50g, and the 71B. Open it and it shows the calculator you used last; **New** shows one list of all models, grouped by kind.

## How it is built

- `app/` is the shell: the launcher, the list of models (`assets/models.tsv`), and the router that opens a saved calculator by reading the first bytes of the file, not its name.
- `shared/` is the Android layer all four calculators use: the screen, input, state handling, settings, and the native glue (`shared/cpp`). One copy of the source, one copy in the APK.
- `f28/ f42/ f48/ f71/` are the four calculators, each a library module with its own native library (`libnative-f28.so` and so on), its faceplates, ROM notes and release notes. Their layout is the layout of Régis Cosnier's Emu28, Emu42, Emu48 and Emu71 for Android, so his later changes can be merged in with `git merge -X subtree=fNN/` (see `docs/MERGING.md`).
- Each calculator runs in its own Android process (`:f28`, `:f42`, `:f48`, `:f71`). Only one native library is loaded per process, so all four use the same Java class `org.emulator.calculator.NativeLib` and the same JNI names. `Family.java` tells the shared code which calculator the process is.
- `cores/` and `tools/cores.py` take the four Windows cores from the emu28plus, emu42plus, emu48plus and emu71plus repositories at a pinned commit, with our changes as patch files. `python3 tools/cores.py status` shows what is new; see `cores/README.md`.

## Build

JDK 17 or 21, the Android SDK (platform 35, build tools 35.0.0, NDK 27.2.12479018, CMake 3.22.1):

```sh
echo "sdk.dir=$ANDROID_HOME" > local.properties
./gradlew :app:assembleRelease
```

The release build is signed with the debug key until a release key exists. The application id is `org.emuplus.app`.

## License

GNU General Public License, version 2 or (at your option) any later version ([LICENSE](LICENSE)). Third-party parts and their licenses are listed in [NOTICE](NOTICE) and in each calculator's folder.
