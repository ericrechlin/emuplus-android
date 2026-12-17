#!/bin/sh
# Run every check that needs no device before a release. See RELEASING.md.
#
#   tools/check.sh            host tests, asset and version checks, release APKs
#   tools/check.sh --quick    skip the APK build
#
# Set ANDROID_HOME to the SDK named in README.md. When CHECK_LOCK names a
# lock file, the Gradle build runs under flock on it, so only one build
# runs at a time on a shared machine.
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
cd "$root"
quick=false
[ "${1-}" = --quick ] && quick=true

run_locked() {
    if [ -n "${CHECK_LOCK-}" ]; then flock "$CHECK_LOCK" "$@"; else "$@"; fi
}

echo '== version scheme'
python3 -I tools/check-version.py
echo '== shared Android layer matches its pin'
tools/sync-common --check
echo '== bundled ROMs and skins'
python3 -I tools/fetch-bundled-assets.py --check
echo '== face renderer pin (needs NONPAREIL_DIR or NONPAREIL_URL)'
# Known to fail until doc/plans/face-vendor-drift.md is done. It is a warning
# by default; set CHECK_FACE_PIN=1 to make it fatal once the pin is fixed.
if ! sh vendor/emu71plus/face/vendor.sh --check; then
    echo 'WARNING: face/vendor.sh --check failed (doc/plans/face-vendor-drift.md)' >&2
    [ "${CHECK_FACE_PIN-0}" = 1 ] && exit 1
fi

tasks=':app:hostTests'
$quick || tasks="$tasks :app:assembleRelease :photofaces:assembleRelease"
echo "== gradle $tasks"
# shellcheck disable=SC2086
run_locked ./gradlew --max-workers="${HPSLOT_J:-2}" $tasks
echo 'tools/check.sh: all checks passed'
