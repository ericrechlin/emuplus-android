# For more information about using CMake with Android Studio, read the
# documentation: https://d.android.com/studio/projects/add-native-code.html

# Sets the minimum version of CMake required to build the native library.

cmake_minimum_required(VERSION 3.4.1)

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

# The folder this is built in leaves no trace, not in the build ID either: shared/ is outside the app folder.
get_filename_component(REPOSITORY_DIR ../.. ABSOLUTE)
add_compile_options(-DNEW_WIN32_SOUND_ENGINE -DNP_FACE_EMBED -DEMUPLUS_PORT -DEMUPLUS_PORT_ANDROID -ffp-contract=off -fno-strict-aliasing
    "-ffile-prefix-map=${REPOSITORY_DIR}=src"
    "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=." "-ffile-prefix-map=${CMAKE_CURRENT_BINARY_DIR}=.")
# Windows sources use several spellings for the same header.
set(core "${CMAKE_CURRENT_SOURCE_DIR}/src/main/cpp/core")
file(GLOB headers "${core}/*.h")
foreach(header IN LISTS headers)
    get_filename_component(name "${header}" NAME)
    string(TOUPPER "${name}" upper)
    string(TOLOWER "${name}" lower)
    configure_file("${header}" "include/${upper}" COPYONLY)
    configure_file("${header}" "include/${lower}" COPYONLY)
endforeach()
configure_file("${core}/ops.h" "include/Ops.h" COPYONLY)
include_directories("${core}" "${CMAKE_CURRENT_BINARY_DIR}/include")


# For the library LodePNG
add_compile_options(-DLODEPNG_NO_COMPILE_CRC)

add_compile_options(-DEMUXX=42)
set_source_files_properties(src/main/cpp/android-usrprg42.c PROPERTIES COMPILE_DEFINITIONS "MessageBox=AndroidRawMessageBox")

# A function that takes more than 64 KB of the stack is an error: a thread has less than 1 MB of it.
add_compile_options(-Wframe-larger-than=65536 -Werror=frame-larger-than)

add_compile_options(-fpermissive)
add_compile_options(-Wno-error=incompatible-pointer-types)
add_compile_options(-Wno-absolute-value)
add_compile_options(-Wno-ignored-pragmas)
add_compile_options(-Wno-incompatible-pointer-types)
add_compile_options(-Wno-int-conversion)
add_compile_options(-Wno-nonportable-include-path)
add_compile_options(-Wno-pointer-bool-conversion)
add_compile_options(-Wno-pointer-integer-compare)
add_compile_options(-Wno-pointer-sign)
add_compile_options(-Wno-return-type)
add_compile_options(-Wno-unsequenced)

if(CMAKE_BUILD_TYPE STREQUAL Release)
	message("RELEASE BUILD")
	add_compile_options(-O2)
endif()

# The shared Android layer (common/), then this app's own headers (common-config.h).
include_directories(../../shared/cpp/win32 ../../shared/cpp src/main/cpp)

# Creates and names a library, sets it as either STATIC
# or SHARED, and provides the relative paths to its source code.
# You can define multiple libraries, and CMake builds them for you.
# Gradle automatically packages shared libraries with your APK.

set_source_files_properties(src/main/cpp/core/registers.c PROPERTIES COMPILE_DEFINITIONS REGISTERS_HOST)
# A face and its fonts in a folder of the user are read through the document provider (shared/cpp/android-face.c).
set_source_files_properties(src/main/cpp/core/face/np_face.c PROPERTIES COMPILE_DEFINITIONS "fopen=android_face_open")

add_library( # Sets the name of the library.
        native-f42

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
#        src/main/cpp/core/Emu42.c #-> To rewrite
        src/main/cpp/core/engine.c
#        src/main/cpp/core/external.c # Removed in Emu42 for Windows version 1.25
        src/main/cpp/core/fetch.c
        src/main/cpp/core/files.c
        src/main/cpp/core/keyboard.c
        src/main/cpp/core/keymacro.c
        src/main/cpp/core/kml.c
        src/main/cpp/core/lodepng.c
        src/main/cpp/core/lowbat.c
        src/main/cpp/core/mops.c
        src/main/cpp/core/mru.c
        src/main/cpp/core/opcodes.c
		src/main/cpp/core/pngcrc.c
        src/main/cpp/core/pch.c
        src/main/cpp/core/redeye.c
        src/main/cpp/core/registers.c
        src/main/cpp/core/rpl.c
        src/main/cpp/core/settings.c
#        src/main/cpp/core/sndenum.c
        src/main/cpp/core/sound.c
        src/main/cpp/core/stack.c
        src/main/cpp/core/stegano.c
        src/main/cpp/core/symbfile.c
        src/main/cpp/core/timer.c
#        src/main/cpp/core/udp.c
        src/main/cpp/android-usrprg32.c
        src/main/cpp/android-usrprg42.c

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
        src/main/cpp/core/annunc.c
        src/main/cpp/core/face.c
        src/main/cpp/core/facewin.c
        src/main/cpp/core/scale.c
        src/main/cpp/core/scalepix.c
        src/main/cpp/core/face/np_face.c
        src/main/cpp/core/face/np_face_raster.c
        src/main/cpp/android-registers.c
        src/main/cpp/android-scale.c
        src/main/cpp/android-emu.c # Emu42.c rewrite
        src/main/cpp/emu-jni.c
)

# Specifies libraries CMake should link to your target library. You
# can link multiple libraries, such as libraries you define in this
# build script, prebuilt third-party libraries, or system libraries.

target_link_libraries( # Specifies the target library.
        native-f42
        android
        jnigraphics
        OpenSLES
        log)

target_link_options(native-f42 PRIVATE "-Wl,--wrap=SetMainBitmap")
# Android 15+ devices may use 16 KB pages: align every LOAD segment to 16 KB.
target_link_options(native-f42 PRIVATE "-Wl,-z,max-page-size=16384")
target_link_options(native-f42 PRIVATE "-Wl,--wrap=WaitForSingleObject,--wrap=SetHPTime,--wrap=WaitForSleepState") # calculator-pause.c
