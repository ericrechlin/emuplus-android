#!/bin/sh
# The checks of the whole repository, with no phone or emulator.
#
#   tools/check.sh --quick   the cores, the fonts and the host tests of every calculator
#   tools/check.sh           also the JVM unit tests of the shared layer and of the four calculators
#   tools/check.sh --full    also the release build, the 16 KB page check and the build-folder check of the APK
#
# Set ANDROID_HOME (the Android SDK) for the Gradle steps. BUILD_LOCK names a lock file:
# when it is set, every Gradle step runs under flock on it.
#
# The cores: tools/cores.py verify --offline checks the lists and the patches. With
# EMU28PLUS_REPO, EMU42PLUS_REPO, EMU48PLUS_REPO and EMU71PLUS_REPO (clones of the
# four Windows repositories) set, it also rebuilds every vendored tree from its pinned commit.
# With EMUPLUS_FACEPLATES_REPO (a clone of emuplus-faceplates) set, it compares the faceplates with its releases.
set -eu
cd "$(dirname "$0")/.."
mode=${1-}
case "$mode" in
    ''|--quick|--full) ;;
    *) echo 'usage: tools/check.sh [--quick | --full]' >&2; exit 2 ;;
esac

step() { printf '\n== %s\n' "$*"; }
lock() { if [ -n "${BUILD_LOCK-}" ]; then flock "$BUILD_LOCK" "$@"; else "$@"; fi; }

step 'cores: every vendored tree is the pinned commit plus our patches'
python3 tools/cores.py verify --offline
if [ -n "${EMU28PLUS_REPO-}${EMU42PLUS_REPO-}${EMU48PLUS_REPO-}${EMU71PLUS_REPO-}" ]; then
    python3 tools/cores.py verify --upstream
fi

step 'faceplates: the released ones, but for the listed exceptions'
python3 tools/faceplates.py verify
if [ -n "${EMUPLUS_FACEPLATES_REPO-}" ]; then
    python3 tools/faceplates.py verify --upstream
fi

step 'About screen: the component versions match the cores'
python3 -I tools/components.py --check

step 'forbidden fonts'
fonts='eurostile|bookman old style'
if [ -e .git ]; then set -- git grep -ilE "$fonts" -- . ':!tools/check.sh'
else set -- grep -rilE "$fonts" . --exclude=check.sh --exclude-dir=build --exclude-dir=.gradle --exclude-dir=.cxx   # the source ZIP
fi
if LC_ALL=C "$@"; then
    echo 'A commercial font name appears in the files above.'; exit 1
else
    [ "$?" = 1 ] || exit 1
fi

step 'shared layer: strings, sockets (serial and TCP), the Win32 layer, the printer'
sh shared/tools/check

step 'Emu28+: debugger JNI, bitmap decoder, face switch (ASan, UBSan)'
make -C f28/tests/native
step 'Emu28+: replay of the fixed crash inputs of the bitmap decoder'
if echo 'int LLVMFuzzerTestOneInput(const char *d, long n) { return 0; }' |
    clang -fsanitize=fuzzer,address -x c - -o /dev/null >/dev/null 2>&1
then make -C f28/tests/fuzz replay
else make -C f28/tests/fuzz replay-plain; fi          # no clang with the libFuzzer runtime: the same inputs, with cc
step 'Emu28+: skins and their files'
python3 f28/tests/check-assets.py
python3 f28/tests/check-display-lock.py

step 'Emu42+: debugger JNI and bitmap decoder (ASan, UBSan)'
sh f42/tests/native/debugger-test.sh
step 'Emu42+: chooser index and ROMs'
(cd f42 && python3 tools/catalog.py)

step 'Emu48+: debugger JNI and bitmap decoder (ASan, UBSan)'
bash f48/app/src/test/native/build-host-test.sh
step 'Emu48+: the timer when the emulation is held up (ASan, UBSan)'
make -C f48/tests/native
step 'Emu48+: skin catalog'
(cd f48 && python3 tools/skin_catalog.py --check)

step 'Emu71+: the clock when the timer comes late (ASan, UBSan)'
make -C f71/tests/native
step 'Emu71+: state save, module images, timer, LCD zoom, bundled files'
for t in test_state_save_failures test_load_guard test_port_images test_timer_oneshot test_bundled_assets; do
    python3 -I "f71/tools/$t.py"
done
python3 -I f71/tools/test_lcd_zoomxy.py --sanitize
python3 -I f71/tools/fetch-bundled-assets.py --check

[ "$mode" = --quick ] && exit 0

step 'JVM unit tests of the shared layer and of the four calculators'
lock ./gradlew --max-workers="${HPSLOT_J:-2}" :shared:testReleaseUnitTest \
    :app:testReleaseUnitTest :f28:testReleaseUnitTest :f42:testReleaseUnitTest :f48:testReleaseUnitTest :f71:testReleaseUnitTest
# a skipped test has tested nothing
if grep -l '<skipped' shared/build/test-results/*/*.xml app/build/test-results/*/*.xml f??/app/build/test-results/*/*.xml f??/build/test-results/*/*.xml 2>/dev/null; then
    echo 'Tests in the files above were skipped.'; exit 1
fi
[ "$mode" = --full ] || { printf '\nAll checks passed.\n'; exit 0; }

step 'release build and 16 KB pages'
lock ./gradlew --no-build-cache --max-workers="${HPSLOT_J:-2}" :app:assembleRelease :photos:assembleRelease
shared/tools/check-16k-pages app/build/outputs/apk/release/*.apk
python3 -I f28/tests/check-assets.py app/build/outputs/apk/release/app-release-unsigned.apk
step 'no build or home folder inside the APK'
python3 -I tools/check-apk-paths app/build/outputs/apk/release/app-release-unsigned.apk
python3 -I tools/check-apk-paths photos/build/outputs/apk/release/photos-release-unsigned.apk
step 'every file in the packages has the time of its own last change'
python3 -I tools/check-file-times app/build/outputs/apk/release/app-release-unsigned.apk photos/build/outputs/apk/release/photos-release-unsigned.apk
printf '\nAll checks passed.\n'
