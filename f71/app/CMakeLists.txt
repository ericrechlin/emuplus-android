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

include(src/main/cpp/plus-core.cmake)
set(PLUS ${vendor})
# The shared Android layer (common/) comes first; this app's own headers
# (common-config.h, win32-plus.h) are in src/main/cpp.
include_directories(../../shared/cpp/win32 ../../shared/cpp)
get_filename_component(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set_source_files_properties(${PLUS}/face/np_face.c PROPERTIES COMPILE_DEFINITIONS "fopen=android_face_open")
set_source_files_properties(${PLUS}/face/np_face.c ${PLUS}/face/np_face_raster.c PROPERTIES COMPILE_OPTIONS "-fno-fast-math;-ffp-contract=off")

# Creates and names a library, sets it as either STATIC
# or SHARED, and provides the relative paths to its source code.
# You can define multiple libraries, and CMake builds them for you.
# Gradle automatically packages shared libraries with your APK.

# The commit of a disk image takes 1 MB of the stack in this core: the threads that do it have 8 MB (win32-sync.inc,
# LoadGuard.java).
set_source_files_properties(${core}/imgfile.c PROPERTIES COMPILE_OPTIONS "-Wno-error=frame-larger-than")

add_library( # Sets the name of the library.
        native-f71

        # Sets the library as a shared library.
        SHARED

        # Provides a relative path to your source file(s).

#        ${core}/cursor.c
        ${PLUS}/face/np_face.c
        ${PLUS}/face/np_face_raster.c
        ${core}/annunc.c
        src/main/cpp/android-facewin.c
        ${core}/face.c
        ${core}/scale.c
        ${core}/scalepix.c
        ../../shared/cpp/android-face.c
        ../../shared/cpp/lcd-grid.c
        ${core}/disasm.c
        ${core}/dismem.c
        ${core}/display.c
#        ${core}/Emu71.c #-> To rewrite
        ${core}/engine.c
        ${core}/fetch.c
        ${core}/files.c
        ${core}/hpil.c #NEW
        ${core}/hpilbuf.c #NEW
        ${core}/hpilcmd.c #NEW
        ${core}/hpildev.c #NEW
        ${core}/keyboard.c
        ${core}/keymacro.c
        ${core}/kml.c
        ${core}/lodepng.c
        ${core}/mops.c
        ${core}/mru.c
        ${core}/opcodes.c
        ${core}/pch.c
#        ${core}/portcfg.c #NEW #-> To rewrite
        ${core}/portmem.c #NEW
        ${core}/satmem.c #NEW
        ${core}/settings.c
#        ${core}/sndenum.c
        ${core}/sound.c
        ${core}/stack.c
        ${core}/symbfile.c
        ${core}/tcpip.c #NEW
        src/main/cpp/android-disk.c # HPILDISK.C and a snapshot of the mounted image
        ${core}/lif.c
        ${core}/imgfile.c
        ${core}/terminal.c
        ${core}/hp71file.c
        src/main/cpp/android-paste.c # LOADPROG.C and Paste
        ${core}/timer.c

        ../../shared/cpp/win32-layer.c
        ../../shared/cpp/picture-swap.c
        ../../shared/cpp/calculator-pause.c
        src/main/cpp/plus-platform.c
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
target_link_options(native-f71 PRIVATE "-Wl,--wrap=WaitForSingleObject,--wrap=SetHPTime,--wrap=WaitForSleepState") # calculator-pause.c
