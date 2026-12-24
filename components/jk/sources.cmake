# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# The engine's files, defines and flags, for the badge and for the PC build.
# jk_sources(<out variable> <folder with the patched copy>)

function(jk_sources out gen)
    file(GLOB srcs
        ${gen}/*.c
        ${gen}/AI/*.c ${gen}/Cog/*.c ${gen}/Devices/*.c ${gen}/Dss/*.c ${gen}/Engine/*.c ${gen}/Gameplay/*.c
        ${gen}/General/*.c ${gen}/Gui/*.c ${gen}/Main/*.c ${gen}/Primitives/*.c ${gen}/Raster/*.c
        ${gen}/Win95/*.c ${gen}/World/*.c
        ${gen}/Platform/Common/stdControl.c ${gen}/Platform/Common/stdEmbeddedRes.c
        ${gen}/Platform/Networking/None/*.c ${gen}/Platform/Posix/*.c
        ${gen}/external/libsmacker/smacker.c ${gen}/external/libsmacker/smk_bitstream.c
        ${gen}/external/libsmacker/smk_hufftree.c
        ${gen}/external/libsmusher/src/smush.c ${gen}/external/libsmusher/src/codec47.c
        ${gen}/external/libsmusher/src/codec48.c)
    # The start-up of other systems, multiplayer menus, the desktop console, tools.
    list(FILTER srcs EXCLUDE REGEX
        "/(main|hook|unusedWontImpl|InstallHelper|stdCapture|jkQuakeConsole|jkGUIMultiplayer|jkGUIMultiTally|jkGUIBuildMulti)\\.c$")
    set(${out} ${srcs} PARENT_SCOPE)
endfunction()

set(JK_PORT_SOURCES jkp_engine.c jkp_platform.c jkp_screens.c)
list(APPEND JK_PORT_SOURCES jkp_input.c jkp_binds.c jkp_script.c)
list(APPEND JK_PORT_SOURCES jkp_files.c jkp_json.c jkp_parse.c jkp_tour.c)

set(JK_DEFINES
    QOL_IMPROVEMENTS PLAT_MISSING_WIN32 TARGET_RETRO_HOMEBREW TARGET_TANMATSU _DEFAULT_SOURCE SMK_FAST
    LINUX_TMP NO_JK_MMAP TARGET_NO_MULTIPLAYER_MENUS PLATFORM_NOSOCKETS PLATFORM_POSIX STDSOUND_NULL
    RDRASTER_SOFTWARE_RENDERER
    OPENJKDF2_MAJOR_VERSION=0 OPENJKDF2_MINOR_VERSION=9 OPENJKDF2_PATCH_VERSION=0 OPENJKDF2_TWEAK_VERSION=0
    OPENJKDF2_RELEASE_VERSION_STRING="tanmatsu" OPENJKDF2_RELEASE_VERSION_STRING_U=u"tanmatsu"
    OPENJKDF2_RELEASE_COMMIT="11bc28af" OPENJKDF2_RELEASE_COMMIT_SHORT="11bc28af"
    OPENJKDF2_RELEASE_COMMIT_U=u"11bc28af" OPENJKDF2_RELEASE_COMMIT_SHORT_U=u"11bc28af")

# No fast-math: upstream's Dreamcast build fell through floors with it. The
# engine's constants have no f, and the badge has no hardware for double.
set(JK_FLAGS -std=gnu11 -w -fwrapv -fno-strict-aliasing -fsigned-char -fcommon -ffp-contract=off
    -fsingle-precision-constant -fno-math-errno -ftrivial-auto-var-init=zero)
