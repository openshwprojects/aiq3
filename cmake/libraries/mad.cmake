if(NOT USE_CODEC_MAD OR NOT BUILD_CLIENT)
    return()
endif()

if(USE_INTERNAL_MAD)
    set(INTERNAL_MAD_DIR ${SOURCE_DIR}/thirdparty/libmad)
    set(INTERNAL_MAD_BINARY_DIR ${CMAKE_BINARY_DIR}/libmad)

    # Keep upstream's generic project/cache options out of the engine build.
    # Portable C99 64-bit arithmetic works on both 32-bit and 64-bit targets.
    function(configure_internal_mad_header)
        foreach(MAD_OTHER_FPM INTEL ARM MIPS SPARC PPC DEFAULT)
            set(FPM_${MAD_OTHER_FPM} OFF)
        endforeach()
        set(FPM_64BIT ON)
        set(SIZEOF_INT 4)
        set(CMAKE_PROJECT_VERSION_MAJOR 0)
        set(CMAKE_PROJECT_VERSION_MINOR 16)
        set(CMAKE_PROJECT_VERSION_PATCH 4)
        configure_file(${INTERNAL_MAD_DIR}/mad.h.in
            ${INTERNAL_MAD_BINARY_DIR}/mad.h @ONLY)
    endfunction()
    configure_internal_mad_header()

    add_library(aiq3_mad STATIC
        ${INTERNAL_MAD_DIR}/bit.c
        ${INTERNAL_MAD_DIR}/fixed.c
        ${INTERNAL_MAD_DIR}/frame.c
        ${INTERNAL_MAD_DIR}/huffman.c
        ${INTERNAL_MAD_DIR}/layer12.c
        ${INTERNAL_MAD_DIR}/layer3.c
        ${INTERNAL_MAD_DIR}/stream.c
        ${INTERNAL_MAD_DIR}/synth.c
        ${INTERNAL_MAD_DIR}/timer.c
        ${INTERNAL_MAD_DIR}/version.c)
    target_include_directories(aiq3_mad PUBLIC
        ${INTERNAL_MAD_DIR} ${INTERNAL_MAD_BINARY_DIR})
    target_compile_definitions(aiq3_mad PRIVATE OPT_ACCURACY HAVE_ASSERT_H)
    set_target_properties(aiq3_mad PROPERTIES POSITION_INDEPENDENT_CODE ON)
    list(APPEND CLIENT_LIBRARIES aiq3_mad)
else()
    find_path(MAD_INCLUDE_DIR mad.h REQUIRED)
    find_library(MAD_LIBRARY NAMES mad REQUIRED)
    list(APPEND CLIENT_INCLUDE_DIRS ${MAD_INCLUDE_DIR})
    list(APPEND CLIENT_LIBRARIES ${MAD_LIBRARY})
endif()

list(APPEND CLIENT_DEFINITIONS USE_CODEC_MAD)
