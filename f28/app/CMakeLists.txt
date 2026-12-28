# For more information about using CMake with Android Studio, read the
# documentation: https://d.android.com/studio/projects/add-native-code.html

# Sets the minimum version of CMake required to build the native library.

cmake_minimum_required(VERSION 3.22.1)

project("org.emulator.calculator.EmuApplication")

#add_compile_options(-DDEBUG_DISPLAY)
#add_compile_options(-DDEBUG_SOUND)
#add_compile_options(-DDEBUG_DEBUGGER)
#add_compile_options(-DDEBUG_FLASH)
#add_compile_options(-DDEBUG_IO)
#add_compile_options(-DDEBUG_SERIAL)

#add_compile_options(-DDEBUG_ANDROID_WAVE_OUT)
#add_compile_options(-DDEBUG_ANDROID_TIMER)
#add_compile_options(-DDEBUG_ANDROID_PAINT)
#add_compile_options(-DDEBUG_ANDROID_THREAD)
#add_compile_options(-DDEBUG_ANDROID_FILE)

add_compile_options(-DNEW_WIN32_SOUND_ENGINE)

# For the library LodePNG
add_compile_options(-DLODEPNG_NO_COMPILE_CRC)
add_compile_options(-DSTG_NO_COMPILE_ENCODER)

add_compile_options(-DEMUXX=28)

# A function that takes more than 64 KB of the stack is an error: a thread has less than 1 MB of it.
add_compile_options(-Wframe-larger-than=65536 -Werror=frame-larger-than)
add_compile_options(-DNP_FACE_EMBED -DEMUPLUS_PORT -DEMUPLUS_PORT_ANDROID -ffp-contract=off)

# The Windows core and the vendored face renderer stay byte-identical to
# upstream, so their Win32-isms are silenced for them alone (see below).
set(UPSTREAM_WARNING_FLAGS -Wno-absolute-value -Wno-ignored-pragmas
    -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-invalid-source-encoding
    -Wno-nonportable-include-path -Wno-pointer-bool-conversion
    -Wno-pointer-integer-compare -Wno-pointer-sign -Wno-return-type -Wno-unsequenced
    -Wno-tautological-constant-out-of-range-compare)
# The Android layer owns its code: its warnings stay visible, and the
# classes already clean there are errors.
set(ANDROID_WARNING_FLAGS -Wno-ignored-pragmas -Wno-invalid-source-encoding
    -Wno-error=int-conversion -Wno-error=incompatible-pointer-types
    -Werror=return-type -Werror=unsequenced -Werror=pointer-bool-conversion)


if(CMAKE_BUILD_TYPE STREQUAL Release)
	message("RELEASE BUILD")
	add_compile_options(-O2)
endif()

# win32/case: this app's case aliases of core headers; then the shared
# Android layer (common/) and this app's own headers (common-config.h).
include_directories(src/main/cpp/win32/case ../../shared/cpp/win32 src/main/cpp/core ../../shared/cpp)
get_filename_component(COMMON_DIR ../common ABSOLUTE)

# Creates and names a library, sets it as either STATIC
# or SHARED, and provides the relative paths to its source code.
# You can define multiple libraries, and CMake builds them for you.
# Gradle automatically packages shared libraries with your APK.


add_library( # Sets the name of the library.
        native-f28

        # Sets the library as a shared library.
        SHARED

        # Provides a relative path to your source file(s).

#        src/main/cpp/core/cursor.c
        src/main/cpp/core/ddeserv.c
#        src/main/cpp/core/debugger.c
        src/main/cpp/core/disasm.c
        src/main/cpp/core/dismem.c
        src/main/cpp/core/display.c
		src/main/cpp/core/dispnum.c
        src/main/cpp/core/disrpl.c
#        src/main/cpp/core/Emu28.c #-> To rewrite
        src/main/cpp/core/engine.c
#        src/main/cpp/core/external.c REMOVED in 1.34
        src/main/cpp/core/fetch.c
        src/main/cpp/core/document.c
        src/main/cpp/core/files.c
        src/main/cpp/core/keyboard.c
        src/main/cpp/core/keymacro.c
        src/main/cpp/core/kml.c
        src/main/cpp/core/lodepng.c
        src/main/cpp/core/mops.c
        src/main/cpp/core/mru.c
        src/main/cpp/core/opcodes.c
		src/main/cpp/core/pngcrc.c
        src/main/cpp/core/pch.c
        src/main/cpp/core/redeye.c
        src/main/cpp/core/rpl.c
        src/main/cpp/core/settings.c
#        src/main/cpp/core/sndenum.c
        src/main/cpp/core/sound.c
		src/main/cpp/core/stack.c
		src/main/cpp/core/stegano.c
        src/main/cpp/core/symbfile.c
        src/main/cpp/core/timer.c
#        src/main/cpp/core/udp.c

        src/main/cpp/core/scale.c
        src/main/cpp/core/scalepix.c
        src/main/cpp/core/annunc.c
        src/main/cpp/core/face.c
        src/main/cpp/core/facewin.c
        src/main/cpp/core/face/np_face.c
        src/main/cpp/core/face/np_face_raster.c
        src/main/cpp/plus-platform.c
        ../../shared/cpp/win32-layer.c
        ../../shared/cpp/picture-swap.c
        ../../shared/cpp/calculator-pause.c
        ../../shared/cpp/win32-socket.c
        ../../shared/cpp/win32-string.c
        ../../shared/cpp/bmp-rle.c
        ../../shared/cpp/android-debugger.c
        ../../shared/cpp/android-face.c
        ../../shared/cpp/lcd-grid.c
        src/main/cpp/android-layer.c
        src/main/cpp/android-emu.c # Emu28.c rewrite
        src/main/cpp/memory-28c.c
        src/main/cpp/emu-jni.c
)

# Specifies libraries CMake should link to your target library. You
# can link multiple libraries, such as libraries you define in this
# build script, prebuilt third-party libraries, or system libraries.

target_link_libraries( # Specifies the target library.
        native-f28
        android
        jnigraphics
        OpenSLES
        log)

target_link_options(native-f28 PRIVATE "-Wl,-z,max-page-size=16384" "-Wl,--wrap=SwitchToState,--wrap=WaitForSleepState,--wrap=RPL_CreateTemp,--wrap=MessageBox") # memory-28c.c
target_link_options(native-f28 PRIVATE "-Wl,--wrap=WaitForSingleObject,--wrap=SetHPTime") # calculator-pause.c
# The folder this is built in leaves no trace, not in the build ID either: shared/ is outside the app folder.
get_filename_component(REPOSITORY_DIR ../.. ABSOLUTE)
target_compile_options(native-f28 PRIVATE "-ffile-prefix-map=${REPOSITORY_DIR}=src" "-ffile-prefix-map=${CMAKE_SOURCE_DIR}=app" "-ffile-prefix-map=${COMMON_DIR}=common"
    "-fdebug-prefix-map=${CMAKE_BINARY_DIR}=native-build" -fno-strict-aliasing)
target_include_directories(native-f28 PRIVATE src/main/cpp)

# A face and its fonts in a folder of the user are read through the document provider (shared/cpp/android-face.c).
set_source_files_properties(src/main/cpp/core/face/np_face.c PROPERTIES COMPILE_DEFINITIONS "fopen=android_face_open")

get_target_property(NATIVE_SOURCES native-f28 SOURCES)
foreach(source IN LISTS NATIVE_SOURCES)
    if(source MATCHES "^src/main/cpp/core/")
        set_source_files_properties(${source} PROPERTIES COMPILE_OPTIONS "${UPSTREAM_WARNING_FLAGS}")
    else()
        set_source_files_properties(${source} PROPERTIES COMPILE_OPTIONS "${ANDROID_WARNING_FLAGS}")
    endif()
endforeach()

