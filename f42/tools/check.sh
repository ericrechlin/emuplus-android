#!/bin/sh
# Local host checks. --full adds upstream verification on published trees too.
# --release also requires a new app version and the correct Photo version.
# ANDROID_HOME is required for Gradle. BUILD_LOCK optionally serializes builds.
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
cd "$root"
case "$#:${1-}" in
    0:) pin_options=--offline ;;
    1:--full|1:--release) pin_options= ;;
    *) echo 'usage: tools/check.sh [--full | --release]' >&2; exit 2 ;;
esac

step() { printf '\n== %s\n' "$*"; }

build() {
    if [ -n "${BUILD_LOCK-}" ]; then
        flock "$BUILD_LOCK" "$@"
    else
        "$@"
    fi
}

step 'Catalog, ROMs and release tool tests'
python3 tools/test_tools.py
step 'Core files match the pinned Emu42+ core'
(cd app/src/main/cpp/core && sha256sum -c --quiet ../../../../../tools/core.sha256)
step 'Shared Android layer'
tools/sync-common --check $pin_options
step 'Version identity'
if [ "${1-}" = --release ]; then
    python3 tools/check_version.py --release
else
    python3 tools/check_version.py
fi
step 'App JNI, RLE decoder and debugger (ASan, UBSan)'
build tests/native/debugger-test.sh
if [ "$#" -ne 0 ]; then
    step 'Vendored face renderer'
    sh app/src/main/cpp/core/face/vendor.sh --check
    step 'Core provenance'
    sh tools/check_core_pin.sh
fi
step 'Versions and JVM unit tests'
build ./gradlew --max-workers="${HPSLOT_J:-2}" printVersions :app:testReleaseUnitTest
printf '\nAll checks passed.\n'
