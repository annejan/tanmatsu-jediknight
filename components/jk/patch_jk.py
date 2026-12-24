#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
"""Copy the engine's sources to a build folder and change the copies.

    patch_jk.py <OpenJKDF2> <output folder>

The submodule stays as upstream made it. The build compiles the copies, so a
changed header is seen by every file, however it includes it. Each text to
change must be in its file exactly as often as written here: when an update
of the submodule moves it, the configure step stops. A copy is written only
when it differs, so an unchanged file is not compiled again.

It also makes globals.h and globals.c, which upstream makes with cogapp: the
few lines of Python in the two .cog files run here, without that package.
"""

import os
import re
import sys
import textwrap
import types

FOLDERS = ["AI", "Cog", "Devices", "Dss", "Engine", "Gameplay", "General", "Gui",
           "Main", "Platform", "Primitives", "Raster", "Win95", "World", "external/fcaseopen"]
HEADERS_ONLY = ["Dw"]

PERF = '#include "jkp_port.h"\n'

# rel: [(old, new) or (old, new, how often)]
PATCHES = {
    "engine_config.h": [
        # The Dreamcast's settings, but with the software renderer.
        ("#ifdef TARGET_DREAMCAST\n// All single precision", "#if 1\n// All single precision"),
        # Everything farther than 6 units was behind the sky.
        ("#define SITHCAMERA_ZFAR (6.0)", "#define SITHCAMERA_ZFAR (64.0)"),
        # Clip surfaces to the portal they are seen through: less overdraw.
        ("#define SITHRENDER_SPHERE_TEST_SURFACES\n", ""),
        # All textures of a level fit in PSRAM.
        ("#define RDMATERIAL_LRU_LOAD_UNLOAD\n#define RDMATERIAL_MINIMIZE_STRUCTS",
         "#define RDMATERIAL_MINIMIZE_STRUCTS"),
    ],
    "types.h": [
        ("#if defined(SDL2_RENDER) || defined(RDMATERIAL_LRU_LOAD_UNLOAD)\n#ifndef SITH_DEBUG_STRUCT_NAMES\n    union {\n"
         "#endif\n    char mat_full_fpath[128];", "#if 1\n#ifndef SITH_DEBUG_STRUCT_NAMES\n    union {\n"
         "#endif\n    char mat_full_fpath[128];"),
        # port/jkp_sound.c
        ("typedef stdNullSoundBuffer stdSound_buffer_t;\ntypedef stdNullSoundBuffer stdSound_3dBuffer_t;\n",
         "typedef struct jkp_sound stdSound_buffer_t;\ntypedef struct jkp_sound stdSound_3dBuffer_t;\n"),
    ],
    "Win95/stdSound.c": [
        ("#ifdef STDSOUND_NULL\nint stdSound_Startup()", "#if 0 // port/jkp_sound.c\nint stdSound_Startup()"),
    ],
    "Win95/stdMci.c": [
        ("#elif defined(STDSOUND_NULL) || defined(STDSOUND_MAXMOD)",
         "#elif defined(STDSOUND_NULL) // port/jkp_music.c\n#elif defined(STDSOUND_MAXMOD)"),
    ],
    "Devices/sithSound.c": [
        # The worker reads it, and the game goes on.
        ("int numRead = sithSound_ReadIntoBuffer(fd, buf, bufferMaxSize);",
         "int numRead = jkp_sound_fetch(sound->dsoundBuffer2, fd, buf, bufferMaxSize);"),
    ],
    "jk.h": [
        ("#if !defined(TARGET_TWL) && !defined(TARGET_DREAMCAST)\nvoid* _memset(", "#if 0\nvoid* _memset("),
    ],
    "Engine/rdMaterial.c": [
        # All mip levels: the software renderer reads them from here.
        ("        if ((format.width <= 16 || mipmap_num >= texture->num_mipmaps-1)) { // Dreamcast",
         "        if (1) { // Dreamcast"),
        ('            printf("Load %s tex %d/%d mip %d/%d\\n", mat_fpath, tex_numa, material->num_textures, '
         'mipmap_num, texture->num_mipmaps);\n', ""),
        # A texture that was freed after the level's surfaces were read would not come back.
        ("#ifdef TARGET_RETRO_HOMEBREW\n    //if (openjkdf2_bIsExtraLowMemoryPlatform) {", "#if 0\n    //if {"),
    ],
    "Engine/rdActive.c": [
        # 630 KB for the other software path, which the z-buffer path does not use.
        ("    _memset(aActiveFaces, 0, sizeof(aActiveFaces));\n    _memset(aActiveSpans, 0, sizeof(aActiveSpans));\n", ""),
    ],
    "stdPlatform.h": [
        ("    uint16_t* pWord = (uint16_t*)((uintptr_t)p & ~(uintptr_t)1);\n"
         "    if ((uintptr_t)p & 1)\n"
         "        *pWord = (*pWord & 0x00FF) | ((uint16_t)val << 8);\n"
         "    else\n"
         "        *pWord = (*pWord & 0xFF00) | val;\n", "    *(uint8_t*)p = val;\n"),
    ],
    "stdPlatform.c": [
        ('#include "SDL2_helper.h"\n', '#include "SDL2_helper.h"\n' + PERF),
        ("uint32_t Linux_TimeMs()\n{\n", "uint32_t Linux_TimeMs()\n{\n    return jkp_time_ms();\n"),
        ("uint64_t Linux_TimeUs()\n{\n", "uint64_t Linux_TimeUs()\n{\n    return (uint64_t)jkp_time_ms() * 1000;\n"),
        ("    _strncpy(tmp, fpath, sizeof(tmp));\n", "    len = jkp_path(tmp, sizeof(tmp), fpath);\n"),
        # No result at the end of the file.
        ("        if (!res) break;\n        for (size_t i = 0; i < res; i++) {",
         "        if (!res) { *dst = 0; return dst == retval ? NULL : retval; }\n"
         "        for (size_t i = 0; i < res; i++) {"),
    ],
    "General/stdFileUtil.c": [
        ("        if (tmp[0] != '/') {\n            char aCwd[sizeof(aResolvedDirectory)];\n",
         "        jkp_path(aResolvedDirectory, sizeof(aResolvedDirectory), tmp);\n"
         "        pDirectory = aResolvedDirectory;\n"
         "        if (0) {\n            char aCwd[sizeof(aResolvedDirectory)];\n"),
        ("    struct stat st;\n    return stat(path, &st) == 0",
         "    struct stat st;\n    char aPath[256];\n    jkp_path(aPath, sizeof(aPath), path);\n    return stat(aPath, &st) == 0"),
    ],
    "Platform/Common/stdEmbeddedRes.c": [
        # Asked for every file that is opened: look in the app only, not on the card.
        ("    exists = stat(tmp_filepath, &statstuff) >= 0;\n    if (!exists) {\n        goto skip_fopen;",
         "    exists = 0;\n    if (!exists) {\n        goto skip_fopen;", None),
    ],
    "Main/jkRes.c": [
        # Loose files only where the game writes: otherwise six stat() calls on the card for each file.
        ("    hGobFile = pLowLevelHS->fileOpen(fpath, mode);\n    if ( hGobFile )\n    {\n        v8 = resIdx;",
         "    hGobFile = jkp_is_loose(fpath, mode) ? pLowLevelHS->fileOpen(fpath, mode) : 0;\n"
         "    if ( hGobFile )\n    {\n        v8 = resIdx;"),
        ("            v12 = pLowLevelHS->fileOpen(jkRes_idkGobPath, mode);\n            if ( v12 )\n            {\n                v13 = resIdx;",
         "            v12 = jkp_is_loose(fpath, mode) ? pLowLevelHS->fileOpen(jkRes_idkGobPath, mode) : 0;\n"
         "            if ( v12 )\n            {\n                v13 = resIdx;"),
    ],
    "Win95/stdGob.c": [
        # Read a file of the archive whole, with one seek and one read.
        ("    result->bUsed = 1;\n    result->parent = pGob;\n    result->entry = entry;\n    result->offset = 0;\n"
         "    // Added: Opening another file in this GOB makes the shared handle's position\n"
         "    // ambiguous: invalidate the seek-skip cache so the next read re-seeks.\n"
         "    pGob->pCurHandle = 0;\n    return result;\n}\n\nvoid stdGob_FileClose",
         "    result->bUsed = 1;\n    result->parent = pGob;\n    result->entry = entry;\n    result->offset = 0;\n"
         "    pGob->pCurHandle = 0;\n    jkp_opened(stdGob_fpath);\n"
         "    if (entry->fileSize > 0 && entry->fileSize <= JKP_WHOLE_FILE_MAX && !jkp_sound_is_file(stdGob_fpath))\n    {\n"
         "        void* pWhole = malloc(entry->fileSize);\n"
         "        if (pWhole)\n        {\n"
         "            pGobHS->fseek(pGob->hGobFile, entry->fileOffset, 0);\n"
         "            if (pGobHS->fileRead(pGob->hGobFile, pWhole, entry->fileSize) == entry->fileSize)\n            {\n"
         "                result->bIsMemoryMapped = 1;\n"
         "                result->pMemory = (intptr_t)pWhole;\n"
         "                result->memorySz = entry->fileSize;\n            }\n"
         "            else free(pWhole);\n        }\n    }\n"
         "    return result;\n}\n\nvoid stdGob_FileClose"),
        ("        size_t to_read = size;\n        if (pGobFileHandle->offset >= pGobFileHandle->memorySz) {",
         "        if (pGobFileHandle->entry && size > 1) {\n"
         "            const char* pFrom = (const char*)pGobFileHandle->pMemory + pGobFileHandle->offset;\n"
         "            size_t left = pGobFileHandle->offset < pGobFileHandle->memorySz ? pGobFileHandle->memorySz - pGobFileHandle->offset : 0;\n"
         "            if (!left) return NULL;\n"
         "            if (left > size - 1) left = size - 1;\n"
         "            const char* pEnd = (const char*)memchr(pFrom, '\\n', left);\n"
         "            size_t len = pEnd ? (size_t)(pEnd - pFrom) + 1 : left;\n"
         "            memcpy(pStr, pFrom, len);\n"
         "            pStr[len] = 0;\n"
         "            pGobFileHandle->offset += len;\n"
         "            return pStr;\n        }\n"
         "        size_t to_read = size;\n        if (pGobFileHandle->offset >= pGobFileHandle->memorySz) {"),
    ],
    "Win95/Windows.c": [
        ('    jk_printf("FATAL ERROR: %s\\n", tmp);\n    while(1);\n', '    jkp_fatal(tmp);\n', None),
    ],
    "Gui/jkGUIDialog.c": [
        # Nobody can press OK in a test.
        ("    jkGuiDialog_Ok_buttons[0].wstr = stringA;\n    jkGuiDialog_Ok_buttons[1].wstr = stringB;\n",
         "    jkp_error_dialog(stringB);\n    jkGuiDialog_Ok_buttons[0].wstr = stringA;\n    jkGuiDialog_Ok_buttons[1].wstr = stringB;\n", None),
    ],
    "Win95/Video.c": [
        # One picture for the world, the weapon and the status displays.
        ("tVBuffer* Video_swEnsureWorldBuffer(void)\n{\n", "tVBuffer* Video_swEnsureWorldBuffer(void)\n{\n    return NULL;\n"),
        # Bit 8 cuts every lit wall into triangles; the software renderer takes polygons.
        ("        a1a = Main_bMotsCompat ? 0xAA : 0x2A;\n", "        a1a = Main_bMotsCompat ? 0xA2 : 0x22;\n", None),
    ],
    "Main/jkMain.c": [
        ("#ifdef TARGET_DREAMCAST\n    newW = 640;\n    newH = 480;\n#endif\n", "    jkp_video_size(&newW, &newH);\n", 2),
    ],
    "Main/sithMain.c": [
        ("        int dbg_wr = sithGamesave_Save(v5, 1, 0, 0);\n",
         "        if (jkp_autosave) sithGamesave_Save(v5, 1, 0, 0);\n"),
    ],
    "Main/jkGame.c": [
        ('        const char* pShotMs = getenv("OPENJKDF2_AUTOSHOT_MS");\n', "        const char* pShotMs = NULL;\n"),
        ("    {\n        sithDrawScene();\n    }\n#if !defined(SDL2_RENDER)",
         "    {\n        jkp_perf_push(JKP_SCENE);\n        sithDrawScene();\n        jkp_perf_pop();\n    }\n#if !defined(SDL2_RENDER)"),
        ("    if (!stdCapture_IsActive()) // Added: omit POV weapon during capture\n#endif\n    jkPlayer_DrawPov();\n    if (rdsw_bActive)",
         "    if (!stdCapture_IsActive()) // Added: omit POV weapon during capture\n#endif\n"
         "    jkp_perf_push(JKP_POV);\n    jkPlayer_DrawPov();\n    jkp_perf_pop();\n    if (rdsw_bActive)"),
        ("    // MOTS added: scope/security cam overlays\n", "    jkp_perf_push(JKP_HUD);\n    // MOTS added: scope/security cam overlays\n"),
        ("    jkHudInv_Draw();\n#if !defined(SDL2_RENDER)", "    jkHudInv_Draw();\n    jkp_perf_pop();\n#if !defined(SDL2_RENDER)"),
        ("    std3D_DrawMenu();\n#ifdef STD3D_SUPPORTS_CAPTURE",
         "    jkp_perf_push(JKP_PRESENT);\n    std3D_DrawMenu();\n    jkp_perf_pop();\n#ifdef STD3D_SUPPORTS_CAPTURE"),
    ],
    "Engine/sithRender.c": [
        ("        sithRender_BuildVisibleSectorList(sithCamera_g_pCurCamera->sector, rdCamera_g_pCurCamera->pClipFrustum, 0.0, 0);\n",
         None, None),
        ("sithRender_numSpritesToDraw < 8 )", "sithRender_numSpritesToDraw < 64 )"),
    ],
    "Raster/rdCache.c": [
        # For the hardware path, which is not used.
        ("            if (!v11.material->bDataLoaded) {", "            if (0) {"),
        ("        for (int rdsw_i = 0; rdsw_i < rdCache_numProcFaces; rdsw_i++)\n            rdZRaster_DrawFace(&rdCache_aProcFaces[rdsw_i]);\n",
         "        jkp_perf_push(JKP_RASTER);\n"
         "        for (int rdsw_i = 0; rdsw_i < rdCache_numProcFaces; rdsw_i++)\n            rdZRaster_DrawFace(&rdCache_aProcFaces[rdsw_i]);\n"
         "        jkp_perf_pop();\n"),
    ],
    "Raster/rdZRaster.c": [
        # The port's own polygons beside upstream's (port/jkp_ngon.h).
        ("static void rdZRaster_DispatchNGon(const rdZVertex* pVerts, int numVerts, const rdZRasterState* st,\n"
         "                                   int solid, int affine, int masked, int translucent, int shade)\n{\n",
         '#include "jkp_ngon.h"\n\n'
         "static void rdZRaster_DispatchNGon(const rdZVertex* pVerts, int numVerts, const rdZRasterState* st,\n"
         "                                   int solid, int affine, int masked, int translucent, int shade)\n{\n"
         "    if (jkp_raster) {\n        jkp_dispatch(pVerts, numVerts, st, solid, affine, masked, translucent, shade);\n"
         "        return;\n    }\n"),
        ("static void rdZRaster_SizeAndClear(tVBuffer* pVBuffer)\n{\n    if (pVBuffer == NULL)\n        return;\n",
         "static bool jkp_depth_clear(int w, int h);\n"
         "static void rdZRaster_SizeAndClear(tVBuffer* pVBuffer)\n{\n    if (pVBuffer == NULL)\n        return;\n"
         "    if (jkp_depth_clear(pVBuffer->format.width, pVBuffer->format.height)) return;\n"),
        ("    if (rdZRaster_pZBuffer == NULL)\n        return;\n\n    tVBuffer* pVBuffer = rdCamera_g_pCurCamera->pCanvas->pVBuffer;\n",
         "    if (rdZRaster_pZBuffer == NULL && !jkp_raster)\n        return;\n\n"
         "    tVBuffer* pVBuffer = rdCamera_g_pCurCamera->pCanvas->pVBuffer;\n", None),
    ],
    "Raster/rdZRaster_ngon.h": [
        ("        if (xR <= xL)\n            continue;\n",
         "        if (xR <= xL)\n            continue;\n        JKP_COUNT(spans, 1);\n        JKP_COUNT(tested, xR - xL);\n"),
        ("                    pZRow[x] = oow;\n", "                    pZRow[x] = oow;\n                    JKP_COUNT(written, 1);\n"),
        ("    int yMin = (int)ceilf((float)fyMin);\n", "    JKP_COUNT(faces, 1);\n    int yMin = (int)ceilf((float)fyMin);\n"),
    ],
}

# Files that need the port's header.
HEADER_AFTER = {
    "Gui/jkGUIDialog.c", "Devices/sithSound.c",
    "General/stdFileUtil.c", "Main/jkRes.c", "Win95/stdGob.c", "Win95/Windows.c", "Win95/Video.c", "Main/jkMain.c",
    "Main/sithMain.c", "Main/jkGame.c", "Engine/sithRender.c", "Raster/rdCache.c", "Raster/rdZRaster.c",
}


def patched(rel, text):
    for patch in PATCHES.get(rel, []):
        old, new = patch[0], patch[1]
        wanted = patch[2] if len(patch) > 2 else 1
        count = text.count(old)
        if (wanted is None and count == 0) or (wanted is not None and count != wanted):
            sys.exit(f"patch_jk.py: {rel}: {count} matches, not {wanted}, for:\n{old}")
        if new is not None:
            text = text.replace(old, new)
    if rel in HEADER_AFTER:
        text = PERF + text
    return text


def write(target, data):
    try:
        with open(target, "rb") as f:
            if f.read() == data:
                return
    except FileNotFoundError:
        os.makedirs(os.path.dirname(target), exist_ok=True)
    with open(target, "wb") as f:
        f.write(data)


def cog(path, names):
    """Run the [[[cog ... ]]] blocks of a file."""
    out = []
    module = types.ModuleType("cog")
    module.out = lambda s="": out.append(s)
    module.outl = lambda s="": out.append(s + "\n")
    sys.modules["cog"] = module

    def block(match):
        out.clear()
        exec(compile(textwrap.dedent(match.group(1)), path, "exec"), dict(names))
        return "".join(out)

    with open(path, encoding="utf-8") as f:
        text = f.read()
    return re.sub(r"\[\[\[cog\n(.*?)\]\]\]\n\[\[\[end\]\]\]", block, text, flags=re.S)


def main():
    root, out = os.path.abspath(sys.argv[1]), sys.argv[2]
    source = os.path.join(root, "src")
    files = [name for name in os.listdir(source) if name.endswith((".h", ".c"))]
    for folder in FOLDERS + HEADERS_ONLY:
        for path, _, names in os.walk(os.path.join(source, folder)):
            files += [os.path.relpath(os.path.join(path, name), source)
                      for name in names
                      if name.endswith((".h",) if folder in HEADERS_ONLY else (".h", ".c", ".hpp", ".cpp", ".inl"))]
    missing = [rel for rel in PATCHES if rel not in files]
    if missing:
        sys.exit("patch_jk.py: gone upstream: " + ", ".join(missing))
    for rel in files:
        with open(os.path.join(source, rel), "rb") as f:
            data = f.read()
        if rel in PATCHES or rel in HEADER_AFTER:
            data = patched(rel, data.decode("utf-8").replace("\r\n", "\n")).encode("utf-8")
        write(os.path.join(out, rel), data)
    ui = os.path.join(root, "resource", "ui")
    names = {
        "symbols_fpath": os.path.join(root, "symbols.syms"),
        "project_root": root,
        "embedded_resources": "+".join(os.path.join(ui, n) for n in ("openjkdf2.uni", "openjkdf2_i8n.uni")),
    }
    for name in ("globals.h", "globals.c"):
        write(os.path.join(out, name), cog(os.path.join(source, name + ".cog"), names).encode("utf-8"))


if __name__ == "__main__":
    main()
