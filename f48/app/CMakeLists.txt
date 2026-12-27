# For more information about using CMake with Android Studio, read the
# documentation: https://d.android.com/studio/projects/add-native-code.html

# Sets the minimum version of CMake required to build the native library.

cmake_minimum_required(VERSION 3.6.0)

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
#add_compile_options(-DDEBUG_ANDROID_SERIAL)

add_compile_options(-DNEW_WIN32_SOUND_ENGINE)

# For the library LodePNG
add_compile_options(-DLODEPNG_NO_COMPILE_ENCODER)
add_compile_options(-DLODEPNG_NO_COMPILE_DISK)
add_compile_options(-DLODEPNG_NO_COMPILE_ANCILLARY_CHUNKS)
add_compile_options(-DLODEPNG_NO_COMPILE_ERROR_TEXT)
add_compile_options(-DLODEPNG_NO_COMPILE_CPP)
# add_compile_options(-DLODEPNG_NO_COMPILE_CRC) # Disabled to use new CRC function from lodepng.

add_compile_options(-DEMUXX=48)

# A function that takes more than 64 KB of the stack is an error: a thread has less than 1 MB of it.
add_compile_options(-Wframe-larger-than=65536 -Werror=frame-larger-than)

#add_compile_options(-Wno-error=implicit-function-declaration)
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
	
endif()

# The shared Android layer (common/) and this app's own Win32 headers.
include_directories(../../shared/cpp/win32 ../../shared/cpp src/main/cpp/win32)
include(src/main/cpp/plus-core.cmake)
# A face and its fonts in a folder of the user are read through the document provider (shared/cpp/android-face.c).
set_source_files_properties(${vendor}/face/np_face.c PROPERTIES COMPILE_DEFINITIONS "fopen=android_face_open")

# Creates and names a library, sets it as either STATIC
# or SHARED, and provides the relative paths to its source code.
# You can define multiple libraries, and CMake builds them for you.
# Gradle automatically packages shared libraries with your APK.


add_library( # Sets the name of the library.
        native-f48

        # Sets the library as a shared library.
        SHARED

        # Provides a relative path to your source file(s).

        ${core}/apple.c
#        ${core}/cursor.c
        ${core}/ddeserv.c
#        ${core}/debugger.c
        ${core}/disasm.c
        ${core}/dismem.c
#		${core}/display.c
		src/main/cpp/patch/display_ex.c
        ${core}/disrpl.c
#        ${core}/Emu48.c #-> To rewrite
        ${core}/engine.c
#        ${core}/external.c # Removed 167/166+
        ${core}/fetch.c
        src/main/cpp/patch/files_ex.c
        ${core}/i28f160.c
        ${core}/keyboard.c
        ${core}/keymacro.c
        ${core}/kml.c
        ${core}/lodepng.c
        ${core}/lowbat.c
        ${core}/mops.c
        ${core}/mru.c
        ${core}/opcodes.c
        ${core}/pch.c
#		${core}/pngcrc.c # Disabled to use new CRC function from lodepng.
        ${core}/redeye.c
		${core}/romcrc.c
        ${core}/rpl.c
        ${core}/serial.c
        ${core}/settings.c
#        ${core}/sndenum.c
        ${core}/sound.c
        ${core}/stack.c
        ${core}/symbfile.c
        ${core}/timer.c
#        ${core}/udp.c


        ${core}/fat16.c ${core}/sdcard.c ${core}/face.c ${core}/facewin.c
        ${core}/annunc.c ${core}/scale.c ${core}/scalepix.c
        ${vendor}/face/np_face.c ${vendor}/face/np_face_raster.c
        src/main/cpp/plus-platform.c
        ../vendor/sha256/sha256.c src/main/cpp/rom-hash.c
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
        src/main/cpp/android-emu.c # Emu48.c rewrite
        src/main/cpp/emu-jni.c
)

# Specifies libraries CMake should link to your target library. You
# can link multiple libraries, such as libraries you define in this
# build script, prebuilt third-party libraries, or system libraries.

target_link_libraries( # Specifies the target library.
        native-f48
        android
        jnigraphics
        OpenSLES
        log)
target_include_directories(native-f48 PRIVATE src/main/cpp ../../shared/cpp)
# Android 15+ devices may use 16 KB pages (checked by common/tools/check-16k-pages).
# the flash memory with port 2 outlives another faceplate and a restored backup
target_link_options(native-f48 PRIVATE "-Wl,--wrap=UnmapRom")
target_link_options(native-f48 PRIVATE "-Wl,-z,max-page-size=16384")
target_link_options(native-f48 PRIVATE "-Wl,--wrap=WaitForSingleObject,--wrap=SetHP48Time,--wrap=WaitForSleepState") # calculator-pause.c
