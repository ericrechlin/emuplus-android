# Emu+ versions

The app's version is the single line in `VERSION` at the top of the repository: `MAJOR.MINOR`,
or `MAJOR.MINOR.PATCH` for a version that only repairs the one before it. The About screen shows it, and the
build takes `versionName` from it. `versionCode` is `MAJOR * 10000 + MINOR * 100 + PATCH` (1.1 is 10100, 1.1.1 is
10101), so a later version always installs over an earlier one. Version 1.0 had the code 100.

The files of a release are `emuplus-VERSION.apk`, `emuplus-photo-faceplates-VERSION.apk` and `emuplus-VERSION-source.zip`
(`tools/source-zip.py`, from the same commit). Photo Faceplates 1.1 updates the HP-28, HP-20S and HP-21S keyboards
and fits the HP-27S face to its image. Emu+ 1.1 can also use Photo Faceplates 1.0.
The build leaves both packages unsigned. The app reads the photo faceplates only when both packages
are signed with the same key. Keep the release key outside the repository and the build machine.

Each version is built from released commits of the Windows emulators: `cores/cores.ini` pins them, and
`tools/components.py` lists them in About. To make the next version,
move the pins (`tools/cores.py update`), run `tools/components.py`, raise `VERSION`, and run `tools/check.sh --full`.
The faceplates are the released ones of emuplus-faceplates: run `tools/faceplates.py verify --upstream` too, which
also finds a faceplate that was repaired there after it was copied here.
