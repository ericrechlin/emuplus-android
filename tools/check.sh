#!/bin/sh
# Usage: tools/check.sh [--quick]
# The checks of the whole repository: the pinned cores, then the unit tests of the shared layer.
set -eu
cd "$(dirname "$0")/.."
echo '== cores (every vendored tree is the pinned commit plus our patches)'
python3 tools/cores.py verify --offline
echo '== forbidden fonts'
if LC_ALL=C git grep -ilE 'eurostile|bookman old style' -- . ':!tools/check.sh' ':!f*/tools/check.sh'; then
    echo 'A commercial font name appears in the files above.'; exit 1
else
    [ "$?" = 1 ] || exit 1
fi
[ "${1-}" = --quick ] && exit 0
echo '== shared layer unit tests'
./gradlew --max-workers="${HPSLOT_J:-2}" :shared:testReleaseUnitTest
echo 'All checks passed.'
