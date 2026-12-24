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
        ("    pGob->pCurHandle = 0;\n    return result;\n}\n\nvoid stdGob_FileClose",
         "    pGob->pCurHandle = 0;\n    jkp_opened(stdGob_fpath);\n    return result;\n}\n\nvoid stdGob_FileClose"),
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
        ('    jk_printf("FATAL ERROR: %s\\n", tmp);\n    while(1);\n', '    jkp_engine_error(tmp);\n', None),
        # The game's key handler stayed after a level: Escape in a film or the
        # credits then opened the menu of a level that was gone, and crashed.
        ("#ifndef SDL2_RENDER\n    if ( Windows_bInittedGdi )\n#endif\n    {", "    {"),
    ],
    "Gui/jkGUIDialog.c": [
        ("    jkGuiDialog_Ok_buttons[0].wstr = stringA;\n    jkGuiDialog_Ok_buttons[1].wstr = stringB;\n",
         "    jkp_error_dialog(stringB);\n    jkGuiDialog_Ok_buttons[0].wstr = stringA;\n    jkGuiDialog_Ok_buttons[1].wstr = stringB;\n", None),
    ],
    # --- Menus (port/jkp_screens.c) ---
    "jk.c": [
        ("int jk_MessageBoxW(HWND hWnd, LPCWSTR lpText, LPCWSTR lpCaption, UINT uType)\n{\n    assert(0);\n",
         "int jk_MessageBoxW(HWND hWnd, LPCWSTR lpText, LPCWSTR lpCaption, UINT uType)\n{\n    jkp_message_box(lpText, lpCaption);\n"),
    ],
    "Gui/jkGUI.c": [
        # The game's picture has another size than the menus: set the mode each time.
        ("    if ( !v3 && stdDisplay_bModeSet && v4 == Video_curMode && stdDisplay_bPaged == 1 || stdDisplay_SetMode(v4, palette, 1) )",
         "    if ( stdDisplay_SetMode(v4, palette, 1) )"),
    ],
    "Gui/jkGUIRend.c": [
        # The first letter takes the place of a name that was only offered.
        ("            v8 = element->texInfo.textHeight;\n            if ( v8 > 0 )\n",
         "            jkp_offered(element->wstr);\n            v8 = element->texInfo.textHeight;\n            if ( v8 > 0 )\n"),
        ("            if ( _wcslen((const char16_t *)v7) < v5->selectedTextEntry - 1 )\n",
         "            if ( jkp_offered(element->wstr) )\n            {\n                *(char16_t *)v7 = 0;\n                v5->texInfo.textHeight = 0;\n            }\n"
         "            if ( _wcslen((const char16_t *)v7) < v5->selectedTextEntry - 1 )\n"),
        ("static jkGuiMenu *jkGuiRend_activeMenu = NULL;", "jkGuiMenu *jkGuiRend_activeMenu = NULL;"),
        ("static int32_t jkGuiRend_bNeedPaint = 1;", "int32_t jkGuiRend_bNeedPaint = 1;"),
        ("    jkGuiRend_FocusElementDir(menu, FOCUS_NONE);\n", "    jkp_menu_opened(menu);\n"),
        # Back to the caller of the engine, not out of the program.
        ("            jk_exit(msgret);\n", "            jkp_leave();\n"),
        # A dialog leaves its picture behind: draw the menu below it with its background.
        ("#ifndef TARGET_RETRO_HOMEBREW\n#ifdef STD3D_SUPPORTS_HD_ASSETS", "#if 1\n#ifdef STD3D_SUPPORTS_HD_ASSETS"),
        # Keep the backgrounds until the last menu closes: each is read from the card.
        ("        jkGuiRend_bNeedPaint = 1;\n\n#ifdef STDBITMAP_PARTIAL_LOAD\n    for (int i = 0; i < 35; i++) {\n",
         "        jkGuiRend_bNeedPaint = 1;\n\n#ifdef STDBITMAP_PARTIAL_LOAD\n    for (int i = 0; i < 35 && !jkGuiRend_menuNestDepth; i++) {\n"),
    ],
    "Gui/jkGUIPlayer.c": [
        ("    jkPlayer_playerShortName[0] = 0; // Added\n", "    jkp_last_player(jkPlayer_playerShortName, 32);\n"),
        ("#ifdef TARGET_DREAMCAST\n                // Added: pre-fill", "#if 1\n                // Added: pre-fill"),
        ('__wcsncpy(jkGuiPlayer_awTmp_555D28, u"Player", 6);', "jkp_default_player(jkGuiPlayer_awTmp_555D28, 16);"),
        ("    while ( v14 );\n    jkGuiRend_DarrayFree(&a1a);\n",
         "    while ( v14 );\n    jkp_player_chosen(jkPlayer_playerShortName);\n    jkGuiRend_DarrayFree(&a1a);\n"),
    ],
    "Gui/jkGUIMain.c": [
        ("                stdPrintf(pHS->errorPrint, \".\\\\Gui\\\\jkGUIMain.c\", 297, \"Cannot find cutscene '%s'.\\n\", v6);\n",
         "                (void)v6;\n                jkp_film_missing(v12);\n"),
        # No mods, no multiplayer: close the gaps.
        ('3, {130, 430, 150, 40}, 1, 0, 0, 0, 0, 0, {0}, 0},\n    {ELEMENT_TEXTBUTTON, 17, 2, u"Expansions & Mods", 3, {370, 430, 150, 40}, 1,',
         '3, {250, 430, 150, 40}, 1, 0, 0, 0, 0, 0, {0}, 0},\n    {ELEMENT_TEXTBUTTON, 17, 2, u"Expansions & Mods", 3, {370, 430, 150, 40}, 0,'),
        ("        jkGuiMain_elements[0].rect.y = 160;\n        jkGuiMain_elements[1].rect.y = 220;\n        jkGuiMain_elements[2].rect.y = 280;\n",
         "        jkGuiMain_elements[8].bIsVisible = jkGuiMain_elements[9].bIsVisible = 0;\n"
         "        jkGuiMain_elements[0].rect.y = 190;\n        jkGuiMain_elements[1].rect.y = 220;\n        jkGuiMain_elements[2].rect.y = 255;\n"),
        ("        jkGuiMain_elements[0].rect.y = 160+25;\n        jkGuiMain_elements[1].rect.y = 220+25;\n        jkGuiMain_elements[2].rect.y = 280+25;\n",
         "        jkGuiMain_elements[8].bIsVisible = jkGuiMain_elements[9].bIsVisible = 0;\n"
         "        jkGuiMain_elements[0].rect.y = 210;\n        jkGuiMain_elements[1].rect.y = 220+25;\n        jkGuiMain_elements[2].rect.y = 275;\n"),
    ],
    "Gui/jkGUISound.c": [
        # 0.6 is a little less as a float: each OK on this page took one off the volumes.
        ("(__int64)(jkGuiSound_musicVolume * 100.0)", "(__int64)(jkGuiSound_musicVolume * 100.0 + 0.5)"),
        ("(__int64)(jkGuiSound_sfxVolume * 100.0)", "(__int64)(jkGuiSound_sfxVolume * 100.0 + 0.5)"),
        # Mysteries of the Sith took this line away; its sounds are the small ones.
        ("    jkGuiSound_elements[8].wstr = v0;\n", "    jkGuiSound_elements[8].wstr = Main_bMotsCompat ? NULL : v0;\n"),
        # Without SDL these are written only when the program is shut down, which this one never is.
        ("        sithSoundMixer_UpdateMusicVolume(jkGuiSound_musicVolume);\n        stdSound_SetMenuVolume(jkGuiSound_sfxVolume);\n    }\n",
         "        sithSoundMixer_UpdateMusicVolume(jkGuiSound_musicVolume);\n        stdSound_SetMenuVolume(jkGuiSound_sfxVolume);\n"
         "        wuRegistry_SaveFloat(\"musicVolume\", jkGuiSound_musicVolume);\n"
         "        wuRegistry_SaveFloat(\"sfxVolume\", jkGuiSound_sfxVolume);\n"
         "        wuRegistry_SaveInt(\"numChannels\", jkGuiSound_numChannels);\n    }\n"),
    ],
    "Gui/jkGUISingleplayer.c": [
        # Its button is wider than the menu's own column, and it is for level makers.
        ("    Main_bDevMode = 1;\n    jkGuiSingleplayer_buttons1", "    jkGuiSingleplayer_buttons1"),
    ],
    "Gui/jkGUIEsc.c": [
        # The first focus: Escape, Enter goes on with the game.
        ("        jkGuiRend_MenuSetEscapeKeyShortcutElement(&jkGuiEsc_menu, &jkGuiEsc_aElements[JKGUIESC_ELMT_RETURNTOGAME]);\n",
         "        jkGuiRend_MenuSetEscapeKeyShortcutElement(&jkGuiEsc_menu, &jkGuiEsc_aElements[JKGUIESC_ELMT_RETURNTOGAME]);\n"
         "        jkGuiRend_MenuSetReturnKeyShortcutElement(&jkGuiEsc_menu, &jkGuiEsc_aElements[JKGUIESC_ELMT_RETURNTOGAME]);\n"),
    ],
    "Gui/jkGUIForce.c": [
        # Between two levels Escape did nothing, or pressed OK when the powers had been looked at in a level.
        ("    jkGuiRend_MenuSetReturnKeyShortcutElement(jkGuiForce_pMenu, &jkGuiForce_pElements[EIDX_OK_BUTTON]);\n\n    int clicked;",
         "    jkGuiRend_MenuSetReturnKeyShortcutElement(jkGuiForce_pMenu, &jkGuiForce_pElements[EIDX_OK_BUTTON]);\n"
         "    jkGuiRend_MenuSetEscapeKeyShortcutElement(jkGuiForce_pMenu, &jkGuiForce_pElements[bEnableIdk ? EIDX_QUIT : EIDX_OK_BUTTON]);\n\n    int clicked;"),
    ],
    "Gui/jkGUISaveLoad.c": [
        ("    _wcsncpy(jkGuiSaveLoad_word_559830, &jkGuiSaveLoad_word_559C54[8], 0xFFu);\n    jkGuiSaveLoad_word_559830[255] = 0;\n    while ( 1 )",
         "    jkp_default_save(jkGuiSaveLoad_word_559830, 0xFF, jkGuiSaveLoad_numEntries);\n    while ( 1 )"),
    ],
    "Main/jkCredits.c": [
        # A level leaves its own volume of the music behind: the first one 0, the last one 0.3.
        ("    // MOTS added: CD aTracks\n", "    sithSoundMixer_SetMusicVol(1.0f);\n\n    // MOTS added: CD aTracks\n"),
        ('#include "Win95/stdMci.h"\n', '#include "Win95/stdMci.h"\n#include "Devices/sithSoundMixer.h"\n'),
        # It scrolled the picture on the screen, which this display does not give back.
        ("        stdDisplay_VBufferCopy(&Video_menuBuffer, &Video_otherBuf, 0, 0, &a4, 0);\n",
         "        stdDisplay_VBufferCopy(&Video_menuBuffer, &Video_menuBuffer, 0, 0, &a4, 0);\n"),
        ("stdDisplay_ClearRect(&Video_otherBuf, 0, 0);", "stdDisplay_ClearRect(&Video_menuBuffer, 0, 0);", 2),
        ("        JK_FREE(jkCredits_pVbuffer2);\n", "        stdDisplay_VBufferFree(jkCredits_pVbuffer2);\n"),
        ("        stdDisplay_VBufferFree(jkCredits_pVbufferTmp);\n",
         "        stdDisplay_VBufferFree(jkCredits_pVbufferTmp);\n    jkCredits_pVbufferTmp = 0;\n"),
    ],
    "Dss/sithGamesave.c": [
        # A saved game in the seat of the E-WEB cannon: the cannon is tied to the player with physics of its own, which
        # was not saved. After a load it stood beside the player's eyes on the floor.
        ("(v7->attach_flags & (SITH_ATTACH_NOMOVE|SITH_ATTACH_FORCE_SERIALIZE)) != 0",
         "(v7->attach_flags & (SITH_ATTACH_NOMOVE|SITH_ATTACH_FORCE_SERIALIZE|SITH_ATTACH_THING)) != 0"),
    ],
    "Main/jkHudCameraView.c": [
        # The corners of the security camera's picture are made for 640x480: they were half outside this one.
        ('#include "jkHudCameraView.h"\n', '#include "jkHudCameraView.h"\n#include "General/stdMath.h"\n'),
        ("        pBmIter++;\n        \n        if (pBmIter >= &jkHudCameraView_aBitmaps[4]) {\n",
         "        if (*pBmIter->pBitmap) {\n            const tRasterInfo* size = &(*(*pBmIter->pBitmap)->mipSurfaces)->format;\n"
         "            pBmIter->unk4 = stdMath_ClampInt((int)pBmIter->unk4, 0, iVar1 - (int)size->width);\n"
         "            pBmIter->unk5 = stdMath_ClampInt((int)pBmIter->unk5, 0, iVar2 - (int)size->height);\n        }\n"
         "        pBmIter++;\n        \n        if (pBmIter >= &jkHudCameraView_aBitmaps[4]) {\n"),
    ],
    "Main/jkDev.c": [
        # A long message goes on in the next line (jkp_message.c).
        ("    v1 = jkDev_log_55A4A4;\n    if ( jkDev_log_55A4A4 >= 5 )\n    {\n        v2 = 0;\n        v3 = 0;\n        while ( jkDev_aEntries[v3].timeMsExpiration == -1 )\n",
         "    if ( Main_bMotsCompat )\n    {\n        char16_t line[128];\n        const char16_t *rest = jkp_message_break(str, line);\n        if ( rest )\n        {\n"
         "            jkDev_PrintUniString(line);\n            return jkDev_PrintUniString(rest);\n        }\n    }\n"
         "    v1 = jkDev_log_55A4A4;\n    if ( jkDev_log_55A4A4 >= 5 )\n    {\n        v2 = 0;\n        v3 = 0;\n        while ( jkDev_aEntries[v3].timeMsExpiration == -1 )\n"),
    ],
    "Gameplay/sithInventory.c": [
        ("    jkDev_DebugLog(sithInventory_g_aTypes[typeId].fpath);\n", "    jkDev_DebugLog(jkp_item_name(typeId));\n"),
    ],
    # --- end of the menus ---
    "Win95/Video.c": [
        # One picture for the world, the weapon and the status displays.
        ("tVBuffer* Video_swEnsureWorldBuffer(void)\n{\n", "tVBuffer* Video_swEnsureWorldBuffer(void)\n{\n    return NULL;\n"),
        # Bit 8 cuts every lit wall into triangles; the software renderer takes polygons.
        ("        a1a = Main_bMotsCompat ? 0xAA : 0x2A;\n", "        a1a = Main_bMotsCompat ? 0xA2 : 0x22;\n", None),
    ],
    "Main/jkMain.c": [
        ("#ifdef TARGET_DREAMCAST\n    newW = 640;\n    newH = 480;\n#endif\n", "    jkp_video_size(&newW, &newH);\n", 2),
        # A film that is not on the card is skipped without a word.
        ("        stdString_CharToWchar(wTmp, jkMain_aLevelJklFname, 127);\n        wTmp[127] = 0;\n"
         "        Windows_ErrorMsgboxWide(\"ERR_CANNOT_LOAD_FILE %s\", wTmp);\n        switch ( a1 )",
         "        (void)wTmp;\n        jkp_log(\"FILM %s is not there\", jkMain_aLevelJklFname);\n        switch ( a1 )"),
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
    "Engine/rdCamera.c": [
        # A picture wider than 320x200 shows more at the sides; the angle was for the whole width, and it lost the top and bottom.
        ("            pCamera->focalLength = project_width_half / tangent;\n",
         "            flex_t more = (pCanvas->widthMinusOne + 1 - pCanvas->xStart - 1.6f * (pCanvas->heightMinusOne + 1 - pCanvas->yStart)) * 0.5f;\n"
         "            pCamera->focalLength = (project_width_half - (more > 0.0f ? more : 0.0f)) / tangent;\n"),
    ],
    "Engine/sithRender.c": [
        ("        sithRender_BuildVisibleSectorList(sithCamera_g_pCurCamera->sector, rdCamera_g_pCurCamera->pClipFrustum, 0.0, 0);\n",
         None, None),
        ("sithRender_numSpritesToDraw < 8 )", "sithRender_numSpritesToDraw < 64 )"),
        # The walk through the rooms in view: not a third time from the same room (port/jkp_seen.c).
        ("    // Added: noclip\n    if (sithPlayer_bNoClippingRend) return;\n    \n    v45 = pSector->clipVisited;\n",
         "    // Added: noclip\n    if (sithPlayer_bNoClippingRend) return;\n    if (jkp_seen_known(pSector, pFrustrum, depth)) return;\n"
         "    v45 = pSector->clipVisited;\n"),
        ("        if (adjoinIter->sector->clipVisited)\n#endif\n        {\n            continue;\n        }\n\n"
         "        // Added\n        if (++sithRender_adjoinSafeguard >= 0x100000) {\n            stdPlatform_Printf(\"Hit safeguard...\\n\");\n"
         "            break;\n        }\n\n        adjoinSurface = adjoinIter->surface;\n\n        adjoinMat",
         "        if (adjoinIter->sector->clipVisited)\n#endif\n        {\n            jkp_seen_stopped(adjoinIter, depth);\n            continue;\n"
         "        }\n\n        // Added\n        if (++sithRender_adjoinSafeguard >= 0x100000) {\n"
         "            stdPlatform_Printf(\"Hit safeguard...\\n\");\n            break;\n        }\n\n"
         "        adjoinSurface = adjoinIter->surface;\n\n        adjoinMat"),
        ("    pSector->clipVisited = v45;\n}\n", "    pSector->clipVisited = v45;\n    jkp_seen_done(pSector, pFrustrum, depth);\n}\n"),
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
    "Devices/sithSound.c", "Gui/jkGUIDialog.c", "Gui/jkGUIMain.c", "Gui/jkGUIRend.c", "Gui/jkGUIPlayer.c", "Gui/jkGUISaveLoad.c", "jk.c", "Gameplay/sithInventory.c",
    "General/stdFileUtil.c", "Main/jkRes.c", "Win95/stdGob.c", "Win95/Windows.c", "Win95/Video.c", "Main/jkMain.c", "Main/jkDev.c",
    "Main/sithMain.c", "Main/jkGame.c", "Engine/sithRender.c", "Raster/rdCache.c", "Raster/rdZRaster.c",
}

# Each part of the port has its own changes in a file beside this one.
sys.dont_write_bytecode = True
for part in ("patch_input", "patch_files"):
    part = __import__(part)
    HEADER_AFTER |= part.HEADER_AFTER
    for rel, patches in part.PATCHES.items():
        PATCHES.setdefault(rel, []).extend(patches)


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
