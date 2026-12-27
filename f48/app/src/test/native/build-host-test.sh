#!/bin/bash
# Usage: app/src/test/native/build-host-test.sh [BUILD_DIR]
# The icon fuzzer uses the same headers and flags but links the entire native library.
set -eu
root=$(cd "$(dirname "$0")/../../../.." && pwd)
build=${1:-"$root/build/host-test"}
mkdir -p "$build/core" "$build/obj"

# Mirror plus-core.cmake's Windows include spellings in one pass.
python3 - "$root/vendor/emu48plus" "$build/core" <<'PY'
from pathlib import Path
import sys
vendor, core = map(Path, sys.argv[1:])
def mirror(src, name):
    copy = core / name
    data = src.read_bytes()
    if not copy.exists() or copy.read_bytes() != data:
        copy.write_bytes(data)

for src in vendor.iterdir():
    if src.suffix in ('.C', '.H'):
        mirror(src, src.name.lower())
    if src.suffix == '.H':
        mirror(src, src.name)
for name in ('Emu48.h', 'Opcodes.h', 'Ops.h'):
    mirror(vendor / name.upper(), name)
PY

java_home=${JAVA_HOME:-$(dirname "$(dirname "$(readlink -f "$(command -v javac)")")")}
stubs=$root/../shared/test/native/host-stubs
read -ra cc <<< "${CC:-cc}"
read -ra extra <<< "${EXTRA_CFLAGS:-}"
flags=(-std=gnu11 -O1 -g -fno-strict-aliasing -D__ANDROID__ -DEMUPLUS_PORT -DEMUPLUS_PORT_ANDROID -DEMUXX=48 -DNEW_WIN32_SOUND_ENGINE -DNP_FACE_EMBED
    -DLODEPNG_NO_COMPILE_ENCODER -DLODEPNG_NO_COMPILE_DISK -DLODEPNG_NO_COMPILE_ANCILLARY_CHUNKS
    -DLODEPNG_NO_COMPILE_ERROR_TEXT -DLODEPNG_NO_COMPILE_CPP
    -include "$stubs/host-prelude.h" -I"$stubs" -I"$root/../shared/cpp/win32" -I"$root/app/src/main/cpp/win32"
    -I"$root/app/src/main/cpp" -I"$root/../shared/cpp" -I"$build" -I"$build/core" -I"$root/vendor/emu48plus"
    -I"$java_home/include" -I"$java_home/include/linux"
    -w -Wno-int-conversion -Wno-incompatible-pointer-types -Wno-return-type "${extra[@]}")

if [[ ${2:-} == --fuzz ]]; then
    # Link only the sources in this checkout. No debugger harness or leftover objects.
    mapfile -t sources < <(sed -n '/add_library(/,/^)/p' "$root/app/CMakeLists.txt" |
        sed 's/#.*//' | tr ' \t' '\n' | grep -E '\.c$' |
        sed -e "s|^\${core}/|$build/core/|" -e "s|^\${vendor}/|$root/vendor/emu48plus/|" \
            -e "s|^src/|$root/app/src/|" -e "s|^\.\./|$root/|")
    exec "${cc[@]}" "${flags[@]}" -fsanitize=address,undefined,fuzzer -fno-sanitize-recover=undefined \
        "${sources[@]}" "$root/app/src/test/native/fuzz/fuzz_ico.c" -lpthread -lm -o "$build/fuzz_ico"
fi

# The two fake cores define their own globals. Keep their binaries separate.
cache=()
if [[ -z ${CC:-} ]] && command -v ccache >/dev/null; then cache=(ccache); fi
compile() {
    local obj="$build/obj/${1##*/}.o"
    "${cache[@]}" "${cc[@]}" "${flags[@]}" -c "$1" -o "$obj" "${@:2}"
    objects+=("$obj")
}
objects=()
for src in "$build/core"/{engine,disasm,dismem}.c "$root/../shared/cpp/android-debugger.c" \
           "$root/../shared/test/native/test_debugger_jni.c"; do
    compile "$src"
done
"${cc[@]}" "${extra[@]}" "${objects[@]}" \
    -lpthread -lm -o "$build/test_debugger_jni"
"$build/test_debugger_jni"

objects=()
compile "$root/app/src/test/native/test_activity_jni.c" -ffunction-sections -fdata-sections
"${cc[@]}" "${extra[@]}" "${objects[@]}" -Wl,--gc-sections -o "$build/test_activity_jni"
"$build/test_activity_jni"

"${cc[@]}" -I"$root/../shared/cpp" -fsanitize=address,undefined "$root/../shared/test/native/test_paste_number.c" -o "$build/test_paste_number"
"$build/test_paste_number"

# The decoder test relies on exact-sized, instrumented buffers.
objects=()
san=("-fsanitize=address,undefined" -fno-sanitize-recover=all)
compile "$root/../shared/test/native/test_bmp_rle.c" "${san[@]}"
compile "$root/../shared/cpp/bmp-rle.c" "${san[@]}"
"${cc[@]}" "${extra[@]}" "${san[@]}" "${objects[@]}" -o "$build/test_bmp_rle"
"$build/test_bmp_rle"
