#!/bin/sh
# Usage: app/src/test/native/fuzz/build-fuzz.sh [BUILD_DIR] [SECONDS]   (needs clang)
set -eu
root=$(cd "$(dirname "$0")/../../../../.." && pwd)
build=${1:-"$root/build/fuzz"}
seconds=${2:-60}
CC=clang "$root/app/src/test/native/build-host-test.sh" "$build" --fuzz
if [ "$seconds" = 0 ]; then
    # Replay each shipped icon once, with no corpus writes.
    exec env ASAN_OPTIONS=detect_leaks=0 "$build/fuzz_ico" "$root"/app/src/main/assets/calculators/*.ico
fi
corpus=$build/corpus-ico
mkdir -p "$corpus"
cp "$root"/app/src/main/assets/calculators/*.ico "$corpus"/
ASAN_OPTIONS=detect_leaks=0 "$build/fuzz_ico" -max_total_time="$seconds" -max_len=65536 "$corpus"
