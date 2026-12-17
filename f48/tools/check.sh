#!/bin/sh
# Usage: tools/check.sh [--quick | --full | --release]
# BUILD_LOCK optionally serializes compilers with other jobs.
set -eu
cd "$(dirname "$0")/.."
lock() { if [ -n "${BUILD_LOCK:-}" ]; then flock "$BUILD_LOCK" "$@"; else "$@"; fi; }

usage() { echo "Usage: $0 [--quick | --full | --release]" >&2; exit 2; }
[ "$#" -le 1 ] || usage
mode=${1-}
case "$mode" in
    ''|--quick) full=false ;;
    --full|--release) full=true ;;
    *) usage ;;
esac

echo '== version'
if [ "$mode" = --release ]; then
    python3 tools/version.py --check
else
    python3 tools/version.py
fi
echo '== skin catalog'; python3 tools/skin_catalog.py --check
echo '== vendored core'; python3 tools/check_vendor.py
echo '== shared Android layer'
if "$full"; then tools/sync-common --check; else tools/sync-common --check --offline; fi
echo '== firmware digests'
(cd app/src/main/assets/firmware && awk '!/^#/ {print $1"  "$2}' ../../../../../ROM-MANIFEST.txt | sha256sum -c --quiet -)
echo '== forbidden fonts'
if LC_ALL=C git grep --threads="${HPSLOT_J:-2}" -ilE 'eurostile|bookman old style' -- . ':!tools/check.sh'; then
    echo 'A commercial font name appears in the files above.'; exit 1
else
    [ "$?" = 1 ] || exit 1
fi
[ "$mode" = --quick ] && exit 0

echo '== native host tests'
lock app/src/test/native/build-host-test.sh build/host-test
echo '== Gradle checks'
set -- :app:testReleaseUnitTest
if "$full"; then set -- "$@" :app:assembleRelease :photofaces:assembleRelease; fi
lock ./gradlew --max-workers="${HPSLOT_J:-2}" "$@"
if "$full"; then
    common/tools/check-16k-pages app/build/outputs/apk/release/*-unsigned.apk
    lock tools/tests/build-device-checks.sh --compile-only
fi
echo 'All checks passed.'
