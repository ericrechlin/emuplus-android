# Native host tests

On Linux, `build-host-test.sh [BUILD_DIR]` runs three binaries against the app's core headers and the stubs in `common/test/native/host-stubs`.

- The debugger test links the debugger bridge, engine, disassembler and memory mappings.
- The activity test exercises skin rollback, removable card settings and USB purge flags through JNI.
- The RLE4 and RLE8 bitmap decoder test runs with AddressSanitizer and UndefinedBehaviorSanitizer.

Use `CC` to select a compiler and `EXTRA_CFLAGS` to instrument all three tests. With the default compiler, the script uses ccache if available.

```sh
app/src/test/native/build-host-test.sh
CC=clang EXTRA_CFLAGS="-fsanitize=address,undefined" app/src/test/native/build-host-test.sh build/host-asan
```

## Icon fuzzing

`app/src/test/native/fuzz/build-fuzz.sh [BUILD_DIR] [SECONDS]` builds the icon loader with clang, ASan, UBSan and libFuzzer. It links the sources listed in `app/CMakeLists.txt` directly with `fuzz_ico.c`. The corpus starts with the shipped icons. The default run lasts 60 seconds. Set `SECONDS` to `0` to replay each shipped icon once without mutation.
