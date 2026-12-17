#!/usr/bin/env bash
# Local checks. See README.md for the device runs.
#   --quick    host checks without the Android SDK
#   default    host checks and JVM unit tests
#   --full     also check upstream pins, release APKs, page alignment and lint
#   --release  full checks with strict release numbering and a minute of fuzzing
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ -n ${BUILD_LOCK:-} && -z ${CHECK_LOCKED:-} ]]; then
    CHECK_LOCKED=1 exec flock "$BUILD_LOCK" "$0" "$@"
fi
case "$#:${1:-}" in
    0:|1:--quick) full=false ;;
    1:--full|1:--release) full=true ;;
    *) echo "usage: $0 [--quick|--full|--release]" >&2; exit 2 ;;
esac
step() { printf '\n== %s\n' "$*"; }

step "Version numbering against the release tags"
if [[ ${1:-} == --release ]]; then
    tools/check-version
else
    tools/check-version --development
fi
step "Core matches the pinned Emu28+ commit"
tools/check-core
step "Shared Android layer matches its pin"
if $full; then
    tools/sync-common --check
    common/tools/check
else
    tools/sync-common --check --offline
fi
step "Shell scripts parse"
for f in tools/build-release tools/package-release tools/check.sh tests/device/build tests/device/run; do bash -n "$f"; done
step "Debugger, RLE decoder and face switch (ASan, UBSan)"
make -C tests/native
if [[ ${1:-} == --release ]]; then
    step "Fuzz the RLE decoder with the fixed crash inputs as seeds"
    make -C tests/fuzz
elif command -v clang >/dev/null; then
    step "Replay the RLE bitmap decoder's fixed crash inputs"
    make -C tests/fuzz replay
fi

workers=--max-workers="${HPSLOT_J:-2}"
if $full; then
    : "${ANDROID_HOME:?Set ANDROID_HOME, or run tools/check.sh --quick}"
    step "Vendored face renderer matches its Nonpareil revision"
    # vendor.sh fetches each blob lazily. Keep the pinned objects across checks,
    # but always run the exporter and compare the generated files.
    core=app/src/main/cpp/core
    if [[ -z ${NONPAREIL_DIR:-} && ! -d $core/../nonpareil-plus ]]; then
        export NONPAREIL_DIR="$PWD/build/nonpareil.git"
        pin=$(<"$core/face/nonpareil-revision")
        if [[ ! -d $NONPAREIL_DIR ]]; then
            : "${NONPAREIL_URL:?Set NONPAREIL_DIR to a Nonpareil+ checkout, or NONPAREIL_URL to fetch the pinned revision from}"
            git init -q --bare "$NONPAREIL_DIR"
            git -C "$NONPAREIL_DIR" remote add origin "$NONPAREIL_URL"
        fi
        if ! git -C "$NONPAREIL_DIR" show-ref --verify --quiet "refs/pins/$pin"; then
            git -C "$NONPAREIL_DIR" fetch -q --depth=1 --no-tags --filter=blob:none origin "$pin:refs/pins/$pin"
        fi
    fi
    sh "$core/face/vendor.sh" --check
    step "Release APKs, JVM unit tests and lint"
    tools/build-release "$workers" :app:testReleaseUnitTest :app:lintRelease
    step "16 KB alignment and packaged KML assets"
    common/tools/check-16k-pages dist/Emu28Plus-unsigned.apk
    python3 tests/check-assets.py dist/Emu28Plus-unsigned.apk dist/Emu28Plus-PhotoFaceplates-unsigned.apk
else
    step "Source KML assets"
    python3 tests/check-assets.py
    if [[ ${1:-} != --quick ]]; then
        step "JVM unit tests"
        ./gradlew "$workers" :app:testReleaseUnitTest
    fi
fi
printf '\nChecks passed. Run device checks separately (README.md).\n'
