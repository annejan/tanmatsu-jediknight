# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# The port without the badge, as a 32-bit program like on the badge:
#   cmake -G Ninja -S tools/host -B build/host && cmake --build build/host
cmake_minimum_required(VERSION 3.16)
project(jediknight_host C)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
option(CHECK_PARSE "Compare each number that the port reads from a text with the C library's" OFF)
option(SANITIZE "Build with the address and undefined behaviour sanitizers" OFF)

set(JK ${CMAKE_CURRENT_LIST_DIR}/../../components/jk)
set(GEN ${CMAKE_CURRENT_BINARY_DIR}/gen)
execute_process(COMMAND ${Python3_EXECUTABLE} ${JK}/patch_jk.py ${JK}/OpenJKDF2 ${GEN} RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "patch_jk.py failed")
endif()
include(${JK}/sources.cmake)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${JK}/patch_jk.py ${JK}/patch_input.py ${JK}/patch_files.py)

jk_sources(srcs ${GEN})
list(TRANSFORM JK_PORT_SOURCES PREPEND ${JK}/port/)
add_executable(jediknight host.c heap.c host_audio.c ${srcs} ${JK_PORT_SOURCES})
target_include_directories(jediknight PRIVATE ${GEN}     ${GEN}/external/fcaseopen ${JK}/port)
target_compile_definitions(jediknight PRIVATE ${JK_DEFINES} JKP_COUNTERS)
target_compile_options(jediknight PRIVATE ${JK_FLAGS} -m32 -msse2 -mfpmath=sse -g -O2 -ffunction-sections -fdata-sections
    -include ${JK}/shim/jkp_prefix.h)
target_link_options(jediknight PRIVATE -m32 -Wl,--gc-sections
    -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=aligned_alloc,--wrap=free)
target_link_libraries(jediknight PRIVATE m)
if(CHECK_PARSE)
    target_compile_definitions(jediknight PRIVATE JKP_CHECK_PARSE)
endif()
if(SANITIZE)
    target_compile_options(jediknight PRIVATE -O1 -fsanitize=address,undefined -fsanitize-recover=address -fno-sanitize=shift)
    target_link_options(jediknight PRIVATE -fsanitize=address,undefined)
endif()

add_executable(test_parse EXCLUDE_FROM_ALL test_parse.c ${JK}/port/jkp_parse.c)
target_include_directories(test_parse PRIVATE ${JK}/port)
target_compile_definitions(test_parse PRIVATE JKP_CHECK_PARSE)
target_compile_options(test_parse PRIVATE -m32 -msse2 -mfpmath=sse -O2)
target_link_options(test_parse PRIVATE -m32)

# The badge's text screen as a picture. pax is C++ in part, and not needed for the game:
#   cmake -B build/host -DMESSAGE=ON && cmake --build build/host --target message
option(MESSAGE "Also build the program that draws the badge's text screen" OFF)
if(MESSAGE)
    enable_language(CXX)
    set(ROOT ${CMAKE_CURRENT_LIST_DIR}/../..)
    set(PAX_STATIC ON)
    add_subdirectory(${ROOT}/managed_components/robotman2412__pax-gfx pax EXCLUDE_FROM_ALL)
    add_executable(message EXCLUDE_FROM_ALL message.c ${ROOT}/main/message.c)
    target_include_directories(message PRIVATE ${ROOT}/main)
    target_link_libraries(message PRIVATE pax_gfx)
endif()
