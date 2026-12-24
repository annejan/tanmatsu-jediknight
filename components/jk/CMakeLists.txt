# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# OpenJKDF2 as an ESP-IDF component, with its software renderer.
#
# OpenJKDF2/ is the unchanged upstream (a git submodule). patch_jk.py copies
# the folders that are needed into the build folder and changes them there.
# sources.cmake has the files and flags, shared with tools/host.

set(GEN ${CMAKE_CURRENT_BINARY_DIR}/gen)
include(${CMAKE_CURRENT_LIST_DIR}/sources.cmake)

if(NOT EXISTS ${CMAKE_CURRENT_LIST_DIR}/OpenJKDF2/symbols.syms)
    message(FATAL_ERROR "OpenJKDF2 is missing. Run: git submodule update --init")
endif()

# ESP-IDF reads this file twice; the first pass must make nothing.
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    execute_process(COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/patch_jk.py
        ${CMAKE_CURRENT_LIST_DIR}/OpenJKDF2 ${GEN} RESULT_VARIABLE patched)
    if(NOT patched EQUAL 0)
        message(FATAL_ERROR "The changes for the Tanmatsu do not fit this version of OpenJKDF2")
    endif()
    jk_sources(engine_srcs ${GEN})
endif()
set(port_srcs ${JK_PORT_SOURCES})
list(TRANSFORM port_srcs PREPEND port/)

idf_component_register(
    SRCS ${engine_srcs} ${port_srcs} port/jkp_tanmatsu.c port/jkp_keys.c port/jkp_usb.c
    INCLUDE_DIRS port
    PRIV_INCLUDE_DIRS ${GEN} ${GEN}/external/libsmacker ${GEN}/external/libsmusher/src ${GEN}/external/fcaseopen
    PRIV_REQUIRES esp_timer badge-bsp tpk_display tpk_sdlog tpk_crashlog tpk_profiler tpk_badge_hid
    LDFRAGMENTS linker.lf
)
if(CMAKE_BUILD_EARLY_EXPANSION)
    return()
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/patch_jk.py
    ${CMAKE_CURRENT_LIST_DIR}/patch_input.py ${CMAKE_CURRENT_LIST_DIR}/patch_files.py)

set_property(SOURCE ${engine_srcs} ${port_srcs} APPEND PROPERTY COMPILE_OPTIONS
    -include ${CMAKE_CURRENT_LIST_DIR}/shim/jkp_prefix.h ${JK_FLAGS} -O2)
set_property(SOURCE ${engine_srcs} ${port_srcs} APPEND PROPERTY COMPILE_DEFINITIONS ${JK_DEFINES})

set(small_srcs ${engine_srcs})
list(FILTER small_srcs INCLUDE REGEX "/(Gui|Dss|external)/|/Cog/(lex|y)|/Main/(Main|jkSmack|jkCutscene|jkRes|jkStrings)")
set_property(SOURCE ${small_srcs} APPEND PROPERTY COMPILE_OPTIONS -Os)
set(raster_srcs ${engine_srcs})
list(FILTER raster_srcs INCLUDE REGEX "/Raster/rdZRaster\\.c$")
set_property(SOURCE ${raster_srcs} APPEND PROPERTY COMPILE_OPTIONS -O3)

target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=exit")
if(JKP_TEST)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE LOG_LOCAL_LEVEL=ESP_LOG_INFO)
endif()
if(JKP_RELEASE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE JKP_RELEASE=1)
endif()
