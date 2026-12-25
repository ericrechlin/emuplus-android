# libemuplus_printer: the animated HP 82240B of the printer screen.
cmake_minimum_required(VERSION 3.22.1)
project(emuplus_printer C CXX)
# A function that takes more than 64 KB of the stack is an error: a thread has less than 1 MB of it.
add_compile_options(-Wframe-larger-than=65536 -Werror=frame-larger-than)

add_library(emuplus_printer SHARED jni.cpp PrinterFace.cpp PrinterMotion.cpp PrinterPaper.cpp
        face/face.c face/face_raster.c)
target_include_directories(emuplus_printer PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../f42/app/src/main/cpp/core/third_party/stb)
target_compile_definitions(emuplus_printer PRIVATE NP_FACE_EMBED NP_FACE_BACKGROUND_ALPHA)
target_compile_features(emuplus_printer PRIVATE cxx_std_17)
# Its face engine has the names of the calculators' own copy: export only the JNI functions.
target_compile_options(emuplus_printer PRIVATE -O2 -ffp-contract=off -fvisibility=hidden
        "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=." "-ffile-prefix-map=${CMAKE_CURRENT_BINARY_DIR}=.")
target_link_options(emuplus_printer PRIVATE -Wl,-z,max-page-size=16384)
target_link_libraries(emuplus_printer jnigraphics m)
