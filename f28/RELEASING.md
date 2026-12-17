# Releasing Emu28+ for Android

There's no hosted CI: these steps run locally. Set `BUILD_LOCK` to a lock file if the machine is shared.

## Before releasing

1. **The version.** In `gradle.properties`, give a preview the next `plusPreview` number. A public release sets `plusPreview` to 0, and a faceplate-only public update raises `plusFace`. If the core changed, update `app/src/main/cpp/core` and its pin:
   - write the new Emu28+ commit to `app/src/main/cpp/core-patches/UPSTREAM`;
   - run `tools/check-core --update <Emu28+ checkout at that commit>`;
   - review any `.patch` it writes.
2. **The changelog.** Move the Unreleased entries in `CHANGELOG.md` under the new version and date.
3. **The checks.** Run `tools/check.sh --release` with `ANDROID_HOME` set and clang installed. This enforces release version numbering, checks the pins, runs the host tests and a minute of RLE fuzzing, then builds both APKs with the JVM tests and lint. The packaged assets and 16 KB page alignment must pass too.
4. **The device check.** Build the APKs signed with the release key, then run `tests/device/build` and `tests/device/run` on a device named by `ANDROID_SERIAL` (see README.md). Keep the evidence directory with the release notes.
5. **Signing.** Run `tools/build-release` with `PLUS_KEYSTORE` pointing to the release keystore, and the password in `PLUS_STORE_PASSWORD`. Both APKs must carry the same certificate; `apksigner verify --print-certs` shows it. Never commit a keystore, and never write its location or password into the repository.
6. **Packaging.** `tools/package-release` writes `dist/release`:
   - the two APKs;
   - the source ZIP of the tagged commit;
   - `SOURCE-COMMIT`;
   - `ROM-MANIFEST.txt`;
   - `SHA256SUMS`.
7. **Tagging and publishing.** Tag the commit `plus-<versionName>`, for example `plus-1.40.0.0-preview4`; `tools/check-version` confirms the tag matches. Publish a pre-release or release with the contents of `dist/release` and the changelog entry as notes.
8. **Reproducibility.** Rebuild from the tag in a clean checkout. The APK entries must match the published APKs, apart from the signature files.
