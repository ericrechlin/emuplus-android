# For more information about using CMake with Android Studio, read the
# documentation: https://d.android.com/studio/projects/add-native-code.html

# Sets the minimum version of CMake required to build the native library.

cmake_minimum_required(VERSION 3.13)
project(emu71plus C CXX)

#add_compile_options(-DDEBUG_SOUND)
#add_compile_options(-DDEBUG_DEBUGGER)
#add_compile_options(-DDEBUG_IO)
#add_compile_options(-DDEBUG_TCPIP)

#add_compile_options(-DDEBUG_ANDROID_WAVE_OUT)
#add_compile_options(-DDEBUG_ANDROID_TIMER)
#add_compile_options(-DDEBUG_ANDROID_PAINT)
#add_compile_options(-DDEBUG_ANDROID_THREAD)
#add_compile_options(-DDEBUG_ANDROID_FILE)

#add_compile_options(-DNEW_WIN32_SOUND_ENGINE)
#add_compile_options(-DWIN32_TIMER_THREAD) # old timer algorithm which stop when no more thread!

add_compile_options(-DEMUXX=71)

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
	add_compile_options(-Ofast)
endif()

set(PLUS ${CMAKE_CURRENT_SOURCE_DIR}/../vendor/emu71plus)
# The shared Android layer (common/) comes first; this app's own headers
# (common-config.h, win32-plus.h) are in src/main/cpp.
include_directories(../../shared/cpp/win32 src/main/cpp/core src/main/cpp/include-case ${PLUS} ../../shared/cpp)
get_filename_component(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
add_compile_options(-ffile-prefix-map=${REPO_ROOT}=. -fno-strict-aliasing)
add_compile_definitions(NP_FACE_EMBED)
set_source_files_properties(${PLUS}/face/face.c PROPERTIES COMPILE_DEFINITIONS "fopen=android_face_open")
set_source_files_properties(${PLUS}/face/face.c ${PLUS}/face/face_raster.c PROPERTIES COMPILE_OPTIONS "-fno-fast-math;-ffp-contract=off")

# Creates and names a library, sets it as either STATIC
# or SHARED, and provides the relative paths to its source code.
# You can define multiple libraries, and CMake builds them for you.
# Gradle automatically packages shared libraries with your APK.

add_library( # Sets the name of the library.
        native-f71

        # Sets the library as a shared library.
        SHARED

        # Provides a relative path to your source file(s).

#        src/main/cpp/core/cursor.c
        ${PLUS}/face/face.c
        ${PLUS}/face/face_raster.c
        src/main/cpp/core/annunc-plus.c
        src/main/cpp/core/facewin-plus.c
        src/main/cpp/core/face-plus.c
        src/main/cpp/core/scale-plus.c
        src/main/cpp/core/scalepix-plus.c
        src/main/cpp/android-face.c
        src/main/cpp/core/disasm.c
        src/main/cpp/core/dismem.c
        src/main/cpp/core/display.c
#        src/main/cpp/core/Emu71.c #-> To rewrite
        src/main/cpp/core/engine.c
        src/main/cpp/core/external.c
        src/main/cpp/core/fetch.c
        src/main/cpp/core/files.c
        src/main/cpp/core/hpil.c #NEW
        src/main/cpp/core/hpilbuf.c #NEW
        src/main/cpp/core/hpilcmd.c #NEW
        src/main/cpp/core/hpildev.c #NEW
        src/main/cpp/core/keyboard.c
        src/main/cpp/core/keymacro.c
        src/main/cpp/core/kml.c
        src/main/cpp/core/lodepng.c
        src/main/cpp/core/mops.c
        src/main/cpp/core/mru.c
        src/main/cpp/core/opcodes.c
        src/main/cpp/core/pch.c
#        src/main/cpp/core/portcfg.c #NEW #-> To rewrite
        src/main/cpp/core/portmem.c #NEW
        src/main/cpp/core/satmem.c #NEW
        src/main/cpp/core/settings.c
#        src/main/cpp/core/sndenum.c
        src/main/cpp/core/sound.c
        src/main/cpp/core/stack.c
        src/main/cpp/core/symbfile.c
        src/main/cpp/core/tcpip.c #NEW
        src/main/cpp/core/hpildisk.c # internal HP-IL drives
        src/main/cpp/core/lif.c
        src/main/cpp/core/imgfile.c
        src/main/cpp/core/terminal.c
        src/main/cpp/core/hp71file.c
        src/main/cpp/core/loadprog.c
        src/main/cpp/core/timer.c

        ../../shared/cpp/win32-layer.c
        src/main/cpp/win32-extras.c # Win32 pieces for HP-IL drives and the program loader
        ../../shared/cpp/win32-socket.c # winsock shim over POSIX (host-testable)
        ../../shared/cpp/win32-string.c # bounded lstrcpyn/GetFullPathName (host-testable)
        ../../shared/cpp/bmp-rle.c
        src/main/cpp/android-lif.c
        src/main/cpp/lif71.c # LIF codec + HP-71 file header model (host-testable)
        ../../shared/cpp/android-debugger.c
        src/main/cpp/android-layer.c
        src/main/cpp/android-portcfg.c # portcfg.c rewrite
        src/main/cpp/android-emu.c # Emu71.c rewrite
        src/main/cpp/emu-jni.c
        src/main/cpp/android-hpilvid.c # HPILVID.C adapter: the video device of the Large Screen
        src/main/cpp/android-terminal.c # the Large Screen view (SCALEWIN.C terminal code)
        src/main/cpp/android-imgfile.c # IMGFILEW.C for the file system of Android
        src/main/cpp/android-loadprog.c # File, Load Program: the UI of LOADPROG.C on Android
        src/main/cpp/android-doslink.cpp # the DOSLINK device on the loop
        ${PLUS}/ilper/IldevBase.cpp
        ${PLUS}/ilper/Ildrive.cpp
        ${PLUS}/ilper/bridge.cpp
        ${PLUS}/ilvideo/Vid80Dev.cpp
        ${PLUS}/ilvideo/Vid80Display.c
)
set_source_files_properties(
        src/main/cpp/android-doslink.cpp
        ${PLUS}/ilper/IldevBase.cpp ${PLUS}/ilper/Ildrive.cpp ${PLUS}/ilper/bridge.cpp
        ${PLUS}/ilvideo/Vid80Dev.cpp
        PROPERTIES COMPILE_OPTIONS "-std=c++17;-fexceptions;-frtti")

# Specifies libraries CMake should link to your target library. You
# can link multiple libraries, such as libraries you define in this
# build script, prebuilt third-party libraries, or system libraries.

target_link_libraries( # Specifies the target library.
        native-f71
        android
        jnigraphics
        OpenSLES
        log)
target_include_directories(native-f71 PRIVATE src/main/cpp)
# Android 15+ devices may use 16 KB pages (checked by common/tools/check-16k-pages).
target_link_options(native-f71 PRIVATE "-Wl,-z,max-page-size=16384")
