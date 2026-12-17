# Releasing Emu48+ for Android

## Before releasing

1. Update `CHANGELOG.md`, and set the version in `android-release.properties`: a preview takes the next preview number; a public release sets `preview` to 0, and a faceplate-only public update raises `face`. `python3 tools/version.py` shows the resulting name, code, and tag.
2. Run `tools/check.sh --release`. It checks version eligibility against the release tags and runs the [full checks](tools/tests/README.md), including both APK builds.
3. Run the [device checks](tools/tests/README.md#release-device-checks) for boot, rotation and live companion changes. Check window insets on Android 15 with a display cutout.

## Building the release

Set `ANDROID_HOME`, `HPPLUS_KEYSTORE`, and `HPPLUS_PASSWORD` (key alias `hpplus`), then run:

```sh
./tools/build-release.sh dist --sign
```

`dist/` then holds `emu48plus-<version>.apk` and `emu48plus-<version>-photo-faceplates.apk`. Both are signed with the same certificate, which the main app requires before it reads the companion's faceplates. Never commit the keystore or put its password in a file in the repository.

## Release assets

`build-release.sh` also runs `tools/release_assets.sh`, which writes the other assets into `dist/` and checksums them all:

- `SOURCE-COMMIT`, the full commit hash of HEAD;
- `ROM-MANIFEST.txt`;
- `emu48plus-<version>-source.zip`, from `git archive` of HEAD;
- `SHA256SUMS` of every file in `dist/`.

It refuses to run with uncommitted changes, so the source ZIP always matches `SOURCE-COMMIT`. Attach every file in `dist/` to a GitHub release named `plus-<version>`, and mark it as a pre-release while it's a beta.

The notes summarize the `CHANGELOG.md` entry. A version code must never be reused: if a release is withdrawn, raise the release number for the next one.
