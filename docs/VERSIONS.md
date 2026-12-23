# Emu+ versions

The app's version is the single line in `VERSION` at the top of the repository: `MAJOR.MINOR`.
Builds are numbered 0.1, 0.2, 0.3 and so on until the public 1.0. The About screen shows it, and the
build takes `versionName` from it. `versionCode` is `MAJOR * 100 + MINOR` (0.2 is 2, 1.0 is 100), so a later
version always installs over an earlier one.

The files of a release are `emuplus-VERSION.apk`, `emuplus-photo-faceplates-VERSION.apk` and `emuplus-VERSION-source.zip`
(`tools/source-zip.py`, from the same commit). The build leaves
them unsigned; both are signed afterwards with the release key, which is kept outside the repository and the build
machine. The app reads the photo faceplates only when both have the same key, and Android installs an update only
over an app with the same key, so the key stays the same from 0.1 on. The test builds before 0.1 had another key.

Each version is built from the Windows emulators' preview releases: `cores/cores.ini` pins the exact commit of
each core, and `tools/components.py` lists those commits in About. To make the next version, move the pins
(`tools/cores.py update`), run `tools/components.py`, raise `VERSION`, and run `tools/check.sh --full`.
