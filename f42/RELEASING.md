# Releasing Emu42+ for Android

The main app (`org.emu42.plus`) and Photo Faceplates (`org.emu42.plus.photofaces`) are signed with the same release key, the **"HP Plus Emulators"** certificate. Android only installs an update signed by the same key. The main app only loads Photo faceplates from a package with a matching signature (`BundledSkins.java`). So losing the key means every user has to uninstall, and lose their calculator state, to get an update.

## The signing key

- **Custody:** the keystore and its passwords never enter this repository, release assets or logs. One person holds the key, plus a named backup holder.
- **Backup:** keep at least two offline encrypted copies in different places, with the passwords stored separately from the files. Test restoring from a backup once a year, by signing a throwaway build and comparing the certificate digest.
- **Identity:** the certificate SHA-256 digest is public and recorded in `tools/verify_release.py` (`CERTIFICATE`). A release whose digest differs must not be published.
- **Rotation:** if the key must change (compromise, or a move to Play App Signing), use APK Signature Scheme v3 key rotation (`apksigner rotate` to create a lineage, then sign with `--lineage`) so installed copies accept the new key. Update `CERTIFICATE` in the same change. Rotate the main app and Photo Faceplates together: their signatures must keep matching.
- The other "+" Android apps may share this key. Rotating one app's key is a decision for all of them.

## Release checklist

1. **Checks:** `tools/check.sh --release` passes. It runs the catalog, core-checksum, version and tool checks, the vendored face renderer check, the core provenance check (`docs/plans/core-on-main.md`) and the JVM unit tests. There is no hosted CI: this local check is the gate.
2. **Version:** in `version.properties`, give a preview the next preview number (a count shared with Windows); a public release sets `preview` to 0, and a faceplate-only public update raises `face`. Tag the release `plus-<versionName>`, for example `plus-1.33.0.0-preview4`. Raise `photoVersionCode`/`photoVersionName` only if `photofaces/src` changed. Then `python3 tools/check_version.py --release`.
3. **Build:** from a clean clone, follow `README.md`: `tools/catalog.py`, the core checksums, the Gradle unit tests and release builds (with `--no-build-cache`, so nothing comes from the build cache), then `python3 tools/package.py dist --source`. `package.py` refuses native libraries that aren't 16 KB-aligned.
4. **Sign** both APKs in `dist` with `apksigner sign`, using the release key: v1, v2 and v3 schemes, the same key for both.
5. **Verify** with `python3 tools/verify_release.py <app.apk> <photo.apk>`. It checks the certificate digest, the package names and versions against `version.properties`, that neither APK is debuggable, and 16 KB alignment.
6. **Device check:** install over the previous release on one phone, then:
   - the calculator state survives;
   - About shows the new version;
   - the Photo faceplates appear when the companion is installed;
   - one model of each family boots.
7. **Publish** the GitHub release with:
   - both APKs and the source ZIP;
   - `ROM-MANIFEST.txt`;
   - `SHA256SUMS` of every asset;
   - `SOURCE-COMMIT` (the tagged commit).

   Release notes must describe the app, not internal build processes.
8. **Record** the release in `tools/released-versions.tsv`: tag, app versionCode, Photo versionCode or `-`. Commit it to `main`.
