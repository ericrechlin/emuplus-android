#!/bin/sh
# Build incrementally with GNU Make, then run all the host tests with ASan and UBSan.
#   tests/native/debugger-test.sh [BUILD_DIR]
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/../.." && pwd)
out=${1:-"$root/build/native-test"}
java_home=${JAVA_HOME:-$(dirname "$(dirname "$(readlink -f "$(command -v javac)")")")}
mkdir -p "$out/include"

# Match app/CMakeLists.txt's mixed-case includes without touching unchanged files.
python3 - "$root" "$out" "${CC:-cc}" "$java_home" <<'PY'
from pathlib import Path
import sys

root, out = map(Path, sys.argv[1:3])
core = root / 'app/src/main/cpp/core'
aliases = {'Ops.h': core / 'ops.h'}
for path in core.glob('*.h'):
    aliases[path.name.upper()] = aliases[path.name.lower()] = path
for name, path in aliases.items():
    link = out / 'include' / name
    if not link.is_symlink() or link.readlink() != path:
        link.unlink(missing_ok=True)
        link.symlink_to(path)

# A compiler or JDK change also invalidates the objects.
stamp = out / 'toolchain'
value = '\n'.join(sys.argv[1:])
if not stamp.exists() or stamp.read_text() != value:
    stamp.write_text(value)
PY
make -s -C "$out" -f "$root/tests/native/Makefile" -j"${HPSLOT_J:-2}" ROOT="$root" JAVA_HOME="$java_home"
"$out/test_app_jni"
"$out/test_bmp_rle"
"$out/test_lcd_hold"
"$out/test_debugger_jni"
log="$out/on-release.log"
"$out/test_on_release" "$root/app/src/main/assets/calculators/HP42S.ROM" 25 > "$log" || { cat "$log"; exit 1; }
grep "change of turns:\|the queue was empty\|never ends" "$log"
