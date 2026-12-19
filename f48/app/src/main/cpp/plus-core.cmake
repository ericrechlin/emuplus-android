# Windows file names are case-insensitive. Keep the original source bytes and
# prepare the spellings used by the Windows sources and the Android adapters.
set(vendor "${CMAKE_CURRENT_SOURCE_DIR}/../vendor/emu48plus")
set(core "${CMAKE_CURRENT_BINARY_DIR}/core")
get_filename_component(vendor_real "${vendor}" REALPATH)
file(GLOB originals "${vendor}/*.C" "${vendor}/*.H")
foreach(src IN LISTS originals)
    get_filename_component(name "${src}" NAME)
    string(TOLOWER "${name}" lower)
    configure_file("${src}" "${core}/${lower}" COPYONLY)
    if(name MATCHES "\\.H$")
        configure_file("${src}" "${core}/${name}" COPYONLY)
    endif()
endforeach()
foreach(name Emu48.h Opcodes.h Ops.h)
    string(TOUPPER "${name}" upper)
    configure_file("${vendor}/${upper}" "${core}/${name}" COPYONLY)
endforeach()
include_directories("${CMAKE_CURRENT_BINARY_DIR}" "${core}" "${vendor}")
add_compile_options("$<$<NOT:$<CONFIG:Debug>>:-g0>" -O2 -fno-strict-aliasing -ffp-contract=off -fvisibility=hidden
    "-ffile-prefix-map=${vendor_real}=vendor/emu48plus"
    "-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=app"
    "-ffile-prefix-map=${CMAKE_CURRENT_BINARY_DIR}=native")
add_compile_definitions(NP_FACE_EMBED NDEBUG EMUPLUS_PORT EMUPLUS_PORT_ANDROID)
