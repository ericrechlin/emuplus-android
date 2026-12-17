# Emu48+ checks

Run `tools/check.sh` on Linux with the [build prerequisites](../../README.md#build), Bash and a C compiler with AddressSanitizer and UndefinedBehaviorSanitizer. Set `BUILD_LOCK` to a lock file to serialize builds if needed.

| Command | Coverage |
| --- | --- |
| `tools/check.sh --quick` | Version fields, skin catalogs and dependencies, vendored core, local shared-layer manifest, firmware digests and commercial font names |
| `tools/check.sh` | Quick checks, [native host tests](../../app/src/test/native/README.md) and release JVM tests |
| `tools/check.sh --full` | Default checks, comparison with the shared commit when reachable, both unsigned APKs, 16 KB native library alignment and compilation of the device checks |
| `tools/check.sh --release` | Full checks plus release tag and version code eligibility |

Set `EMUPLUS_COMMON` to a local clone of the shared layer for the full comparison without a network fetch. Device checks and icon fuzzing run separately.

## Release device checks

Use a clean test installation with no saved document or companion. Sign both release APKs and the checks APK with the same certificate. With the [signing environment](../../RELEASING.md#building-the-release) set, build the checks APK from the repository root.

```sh
tools/tests/build-device-checks.sh /tmp/emu48plus-checks.apk
```

Install the main APK and the checks APK. Run each mode from a device shell with `am instrument -w -e mode boot org.emu48.plus.tests/.DeviceChecks`, replacing `boot` with the desired mode. Check for `PASS` and the mode name in the output. Screenshots go to `screens` under the main app's external files directory.

- **boot** checks the first launch's LCD, reuses its 48GX for arithmetic and a state round trip, then opens the 38G, 48SX and 50g. The SX runs the arithmetic check as well. Use `-e models /48gx/48sx/` for a subset. A filter matching no sampled models fails.
- **rotation** turns the device with the 48GX open. On a phone the LCD must move with the layout. A tablet at least 600 dp wide must keep the portrait face.
- **live** updates the open chooser on companion installation and removal and loads a Photo face from the updated list. First push the signed companion APK to `/data/local/tmp/emu48plus-faces-check.apk`. The check installs and uninstalls it.

## Window insets

The rotation check also opens Settings, About, Help Topics, Printer and Debugger in each orientation. It measures their headers against the system bars and display cutout. Add `-e screenInsets true` for screenshots of each dialog.

On an Android 15 test device with no active cutout overlay, run the rotation check in a device shell with a simulated tall cutout.

```sh
(
    set -e
    overlay=com.android.internal.display.cutout.emulation.tall
    cmd overlay enable "$overlay"
    trap 'cmd overlay disable "$overlay"' EXIT
    am instrument -w -e mode rotation org.emu48.plus.tests/.DeviceChecks
)
```
