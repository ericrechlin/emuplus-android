# Releasing Emu71+ for Android

## Versions

The version is MAJOR.MINOR.BUILD.FACE, followed by `-previewN` for a preview, the
scheme used by all the Plus emulators: `1.20.0.0-preview21` precedes the public
release `1.20.0.0`.

- **MAJOR and MINOR** are the Emu71 release the core builds on, from
  `vendor/emu71plus/VERSION.plus`.
- **BUILD** (in `VERSION.android`) counts the public Android releases on that base,
  from 0.
- **FACE** (in `VERSION.android`) is 0, except for a public release that only updates
  faceplates.
- **PREVIEW** (in `VERSION.android`) numbers the previews, a count Windows and Android
  share; it is 0 for a public release.

The versionCode is `(((MAJOR * 100 + MINOR) * 100 + BUILD) * 100 + FACE) * 1000`
plus PREVIEW, or plus 999 for a public release, so a release follows its previews.
`tools/check-version.py` requires it to be higher than every code in
`tools/released-versions.json`.

Tags are `plus-<version>` on `main`, for example `plus-1.20.0.0-preview21`. Earlier
previews keep the tags they were published with (`plus-1.20.20.1-android9`).

## Before releasing

1. All the work is merged into `main`, and `main` is checked out and clean.
2. Set the version in `VERSION.android`: a preview takes the next preview number; a
   public release sets PREVIEW to 0, and a faceplate-only public update raises FACE.
   After a release, add its tag and versionCode to `tools/released-versions.json`.
3. The module images that are not committed are installed:
   `python3 -I tools/fetch-bundled-assets.py --archive-dir DIR`, with Sylvain Côté's
   HP-71 Compendium ZIP (`71B.ROMs.with.LIFs.zip`, a download that needs a
   sign-in, so it is not fetched) in DIR; the other archives download (see
   `doc/bundled-roms.md`).
4. `tools/check.sh` passes: the version check, the asset check, the face renderer pin,
   `./gradlew :app:hostTests` and the release APK build.
5. The instrumented tests in `app/src/androidTest` pass on a device or emulator, and a
   short manual check passes:
   - first launch opens the HP-71B;
   - key entry;
   - rotation;
   - save and reopen;
   - adding and removing the Photo Faceplates app.
6. CHANGELOG.md has a section for the version.

## Building the release

```sh
./gradlew --no-build-cache :app:assembleRelease :photofaces:assembleRelease
python3 tools/package-release.py build/distribution --sign --tag plus-<version>
```

Signing reads the release keystore path from `HPPLUS_KEYSTORE` and its password from
`HPPLUS_PASS` (key alias `hpplus`). The keystore never goes into the repository.
`package-release.py` refuses to sign a commit that isn't on `origin/main`.

The distribution directory then holds the files to attach to the GitHub release:
- `Emu71Plus.apk`;
- `Emu71Plus-Photo-Faceplates.apk`;
- `Emu71Plus-source.zip`;
- `ROM-MANIFEST.txt`;
- `SOURCE-COMMIT`;
- `SHA256SUMS`.

## After releasing

Add the tag and its versionCode to `tools/released-versions.json` and commit it to
`main`.
