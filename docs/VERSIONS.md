# Emu+ versions

The app's version is the single line in `VERSION` at the top of the repository: `MAJOR.MINOR`,
or `MAJOR.MINOR.PATCH` for a version that only repairs the one before it. The About screen shows it, and the
build takes `versionName` from it. `versionCode` is `MAJOR * 10000 + MINOR * 100 + PATCH` (1.1 is 10100, 1.1.1 is
10101), so a later version always installs over an earlier one. Version 1.0 had the code 100.

The files of a release are `emuplus-VERSION.apk`, `emuplus-photo-faceplates-VERSION.apk` and `emuplus-VERSION-source.zip`
(`tools/source-zip.py`, from the same commit). The photo faceplates are published again only when they have changed:
those of 1.0 belong to 1.0.1 as well. The build leaves the two packages unsigned; both are signed
afterwards with the release key, which is kept outside the repository and the build machine. Both have to
have the same key: the app reads the photo faceplates only then.

Each version is built from released commits of the Windows emulators: `cores/cores.ini` pins them, and
`tools/components.py` lists them in About. To make the next version,
move the pins (`tools/cores.py update`), run `tools/components.py`, raise `VERSION`, and run `tools/check.sh --full`.
The faceplates are the released ones of emuplus-faceplates: run `tools/faceplates.py verify --upstream` too, which
also finds a faceplate that was repaired there after it was copied here.
