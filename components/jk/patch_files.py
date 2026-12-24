# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
"""Changes for patch_jk.py: files, settings, saved games, loading time.

Same form as PATCHES and HEADER_AFTER there, which these are added to.
"""

HEADER_AFTER = {
    "jk.c", "Win95/stdGob.c", "Main/jkRes.c", "General/stdFileUtil.c", "stdPlatform.c",
    "Dss/sithGamesave.c", "General/stdConffile.c", "General/stdHashtbl.c", "General/stdString.c", "Main/jkControl.c",
    "World/jkPlayer.c", "Gui/jkGUISaveLoad.c",
    "Gui/jkGUITitle.c",
}

PATCHES = {
    # --- Files (port/jkp_files.c) ---
    "stdPlatform.c": [
        ("    handlers->fileEof = Linux_stdFeof;\n", "    handlers->fileEof = Linux_stdFeof;\n    jkp_file_services(handlers);\n"),
    ],
    "Win95/stdGob.h": [
        ("    size_t memorySz;\n#endif\n} GobFileHandle;",
         "    size_t memorySz;\n    void* pWhole; // what to free for pMemory, or for the part of a big text\n"
         "    const char* pPart;\n    size_t partStart, partEnd;\n#endif\n} GobFileHandle;"),
    ],
    "Win95/stdGob.c": [
        # A damaged or cut-off archive is named.
        ("        pGob->entries[v4].fileSize = diskEntry.fileSize;\n",
         "        pGob->entries[v4].fileSize = diskEntry.fileSize;\n"
         "        jkp_archive_entry(pGob->hGobFile, diskEntry.fileOffset, diskEntry.fileSize, diskEntry.fname, sizeof(diskEntry.fname));\n"),
        ("        stdPlatform_Printf(\"OpenJKDF2: Gob failed to open `%s`.\\n\", pGob->fpath); // Added\n",
         "        stdPlatform_Printf(\"OpenJKDF2: Gob failed to open `%s`.\\n\", pGob->fpath); // Added\n"
         "        jkp_archive_unopened(pGob->fpath);\n"),
        ("    if ( header.version != 20 )\n    {\n", "    if ( header.version != 20 )\n    {\n        jkp_file_damaged(pGob->fpath, \"damaged\");\n"),
        ("    if ( _memcmp((const char *)&header, \"GOB \", 4u) )\n    {\n",
         "    if ( _memcmp((const char *)&header, \"GOB \", 4u) )\n    {\n        jkp_file_damaged(pGob->fpath, \"damaged\");\n"),
        ("    pGob->entries = (stdGobEntry *)STD_ALLOC(sizeof(stdGobEntry) * pGob->numFiles);\n",
         "    if (!jkp_archive_holds(pGob->hGobFile, header.entryTable_offs + 4, pGob->numFiles, 136))\n"
         "        jkp_file_damaged(pGob->fpath, \"cut off or damaged\");\n"
         "    pGob->entries = (stdGobEntry *)STD_ALLOC(sizeof(stdGobEntry) * pGob->numFiles);\n"),
        ("        result->pMemory = (intptr_t)data;\n", "        result->pMemory = (intptr_t)data;\n        result->pWhole = data;\n"),
        # Read whole only when it is read as text; the others through the archive's blocks.
        ("    result->memorySz = 0;\n#endif\n", "    result->memorySz = 0;\n    result->pWhole = NULL;\n    result->partEnd = 0;\n#endif\n"),
        ("    if (pHandle->pMemory) {\n        free((void*)pHandle->pMemory);\n",
         "    free(pHandle->pWhole);\n    pHandle->pWhole = NULL;\n    if (pHandle->pMemory) {\n"),
        ("    const char *result;\n    Gob *gob;\n\n#ifdef QOL_IMPROVEMENTS\n",
         "    const char *result;\n    Gob *gob;\n\n    stdGob_ReadWhole(pGobFileHandle);\n#ifdef QOL_IMPROVEMENTS\n"),
        ("    const char16_t *ret_; // edi\n\n", "    const char16_t *ret_; // edi\n\n    stdGob_ReadWhole(f);\n"),
        ("const char* stdGob_FileGets(GobFileHandle *pGobFileHandle, char *pStr, unsigned int size)\n{\n",
         "static bool stdGob_ReadWhole(GobFileHandle* f)\n{\n"
         "    if (f->bIsMemoryMapped) return true;\n"
         "    if (f->entry->fileSize <= 0) return false;\n"
         "    free(f->pWhole);\n"
         "    f->pWhole = NULL;\n"
         "    f->pMemory = (intptr_t)jkp_archive_whole(f->parent->hGobFile, f->entry->fileOffset, f->entry->fileSize, &f->pWhole);\n"
         "    if (!f->pMemory) return false;\n"
         "    f->memorySz = f->entry->fileSize;\n"
         "    f->bIsMemoryMapped = 1;\n"
         "    return true;\n}\n\n"
         "// The text from where the file is now, for jkp_text_line(). A level is up to 4.2 MB of text, on top of all that is\n"
         "// made of it, and needs that in one piece: of a big text only a part is in memory. At least 16 KB, or all of the rest.\n"
         "const char* jkp_text_here(void* pHandle, size_t* pLeft)\n{\n"
         "    GobFileHandle* f = (GobFileHandle*)pHandle;\n"
         "    size_t size = f->entry->fileSize, at = f->offset;\n"
         "    if (!f->bIsMemoryMapped && f->entry->fileSize > 512 * 1024) {\n"
         "        if (at >= size) return *pLeft = 0, \"\";\n"
         "        if (!f->partEnd || at < f->partStart || at > f->partEnd || (f->partEnd - at < 16 * 1024 && f->partEnd < size)) {\n"
         "            free(f->pWhole);\n"
         "            f->pWhole = NULL;\n"
         "            f->partStart = at;\n"
         "            f->partEnd = size - at < 256 * 1024 ? size : at + 256 * 1024;\n"
         "            f->pPart = (const char*)jkp_archive_whole(f->parent->hGobFile, f->entry->fileOffset + at, f->partEnd - at, &f->pWhole);\n"
         "            if (!f->pPart) return f->partEnd = 0, NULL;\n"
         "        }\n"
         "        f->parent->pCurHandle = 0; // the other functions must look for their place again\n"
         "        *pLeft = f->partEnd - at;\n"
         "        return f->pPart + (at - f->partStart);\n"
         "    }\n"
         "    if (!stdGob_ReadWhole(f)) return NULL;\n"
         "    *pLeft = (size_t)f->offset < f->memorySz ? f->memorySz - f->offset : 0;\n"
         "    return (const char*)f->pMemory + f->offset;\n}\n"
         "void jkp_text_skip(void* pHandle, size_t bytes) { ((GobFileHandle*)pHandle)->offset += bytes; }\n\n"
         "const char* stdGob_FileGets(GobFileHandle *pGobFileHandle, char *pStr, unsigned int size)\n{\n"),
    ],
    "Main/jkRes.c": [
        # A file of an archive as text, or NULL for another file.
        ("int jkRes_FEof(stdFile_t fd)\n",
         "void* jkp_text_handle(intptr_t fd)\n{\n"
         "#ifdef JKP_CHECK_PARSE\n"
         "    if (getenv(\"JKP_UPSTREAM_TEXT\")) return NULL; // the lines of upstream's own reader, to compare\n"
         "#endif\n"
         "    return jkRes_aFiles[fd - 1].useLowLevel ? NULL : jkRes_aFiles[fd - 1].gobHandle;\n}\n\n"
         "int jkRes_FEof(stdFile_t fd)\n"),
    ],
    "General/stdFileUtil.c": [
        ("static void _mkdir(const char *dir, int perms) {\n    char tmp[256];\n    char *p = NULL;\n    size_t len;\n\n"
         "    snprintf(tmp, sizeof(tmp),\"%s\",dir);\n",
         "static void _mkdir(const char *dir, int perms) {\n    char tmp[256];\n    char *p = NULL;\n    size_t len;\n\n"
         "    jkp_path(tmp, sizeof(tmp), dir);\n"),
        # "._Res2.gob" and the like, that a Mac leaves on a card.
        ('        if (!strcmp(pEntry->d_name, ".") || !strcmp(pEntry->d_name, ".."))\n', "        if (pEntry->d_name[0] == '.')\n"),
        ("    _strncpy(tmp, lpFileName, sizeof(tmp));\n", "    len = jkp_path(tmp, sizeof(tmp), lpFileName);\n"),
        ("    stdString_SafeStrCopy(tmp, lpPathName, sizeof(tmp));\n",
         "    len = jkp_path(tmp, sizeof(tmp), lpPathName);\n    jkp_settings_forget(tmp);\n"),
    ],
    # --- Text to numbers (port/jkp_parse.c) ---
    "jk.h": [
        ("int _sscanf(const char * s, const char * format, ...);", "#define _sscanf jkp_sscanf\nint jkp_sscanf(const char * s, const char * format, ...);"),
        ("double _atof(const char* str);\nint _atoi(const char* str);",
         "#define _atof jkp_atof\n#define _atoi jkp_atoi\nfloat jkp_atof(const char* str);\nint jkp_atoi(const char* str);"),
    ],
    "jk.c": [
        # On a PC the end of a buffer on the stack plus 0x7FFF can pass the end of 32 bits: the last letter went away.
        ("    int ret = vsnprintf (s, 0x7FFF, format, aArgs);\n", "    int ret = vsprintf (s, format, aArgs);\n"),
        ("int _sscanf(const char * s, const char * format, ...)\n{\n    va_list aArgs;\n    va_start (aArgs, format);\n"
         "    int ret = vsscanf (s, format, aArgs);\n    va_end (aArgs);\n    return ret;\n}\n", ""),
        ("double _atof(const char* str)\n{\n    return atof(str);\n}\n\nint _atoi(const char* str)\n{\n    return atoi(str);\n}\n", ""),
        ("char __tolower(char a)\n{\n    return tolower(a);\n}", "char __tolower(char a)\n{\n    return a >= 'A' && a <= 'Z' ? a + 32 : a;\n}"),
        ("    for(int i = 0; str[i]; i++){\n      str[i] = tolower(str[i]);\n    }\n", "    jkp_lower(str);\n"),
    ],
    "General/stdString.c": [
        ("    v1 = pStr;\n    for (result = *pStr; result; ++v1 )\n    {\n        *v1 = __tolower(result);\n        result = v1[1];\n    }\n",
         "    jkp_lower(pStr);\n"),
    ],
    "General/stdConffile.c": [
        ("  while (buf_left)\n  {\n    // Added: std_g_pHS -> stdConffile_pHS\n",
         "  void* text = stdConffile_pHS != pLowLevelHS && !stdConffile_bMotsScrambled && openFile ? jkp_text_handle(openFile) : NULL;\n"
         "  while (text && buf_left)\n  {\n"
         "    // The same as below for a file that is in memory, in one step for each line.\n"
         "    int lines = 0;\n"
         "    line_len = jkp_text_line(text, line_iter, buf_left, &lines);\n"
         "    stdConffile_linenum += lines;\n"
         "    if (!line_len) return 0;\n"
         "    line_len += line_iter - stdConffile_g_aLine;\n"
         "    if (line_len >= 2 && stdConffile_g_aLine[line_len - 2] == '\\\\')\n    {\n"
         "      line_iter = &stdConffile_g_aLine[line_len - 2];\n"
         "      buf_left = STDCONF_LINEBUFFER_LEN - line_len;\n"
         "      continue;\n    }\n"
         "    if (stdConffile_g_aLine[line_len - 1] == '\\r' || stdConffile_g_aLine[line_len - 1] == '\\n')\n"
         "      stdConffile_g_aLine[line_len - 1] = 0;\n"
         "    return 1;\n  }\n"
         "  while (buf_left)\n  {\n    // Added: std_g_pHS -> stdConffile_pHS\n"),
        ("  i = 0;\n  stdConffile_g_entry.numArgs = 0;\n  iter = _strtok(pStr, \", \\t\\n\\r\");\n",
         "  return stdConffile_g_entry.numArgs = jkp_split(pStr, (char**)stdConffile_g_entry.aArgs,\n"
         "                                                 sizeof(stdConffile_g_entry.aArgs) / sizeof(stdConffile_g_entry.aArgs[0]));\n"
         "  i = 0;\n  stdConffile_g_entry.numArgs = 0;\n  iter = _strtok(pStr, \", \\t\\n\\r\");\n"),
    ],
    "General/stdHashtbl.c": [
        # Upstream makes 11 lists for the 3600 files of an archive, to save memory.
        ("    size = (int)log2(size) / 2;\n", "    if (size <= 256) size = (int)log2(size) / 2;\n"),
    ],
    "Engine/rdMaterial.c": [
        # Without SITH_DEBUG_STRUCT_NAMES the name was never kept: each model loaded its own copy of each material,
        # and a saved game had no names for the lightsaber's.
        ("    v26 = stdFileFromPath(mat_fpath);\n#ifdef SITH_DEBUG_STRUCT_NAMES\n"
         "    rdMaterial_WordSafeStrCopy(material->mat_fpath, v26, sizeof(material->mat_fpath)); // Added: word-safe\n#endif\n",
         "    v26 = stdFileFromPath(mat_fpath);\n"
         "    rdMaterial_WordSafeStrCopy(material->mat_full_fpath, v26, sizeof(material->mat_full_fpath));\n"),
    ],
    "Gui/jkGUI.c": [
        # Each menu loads its picture when it opens, and all are thrown away when one closes. Loading nine of them
        # at the start was 2.7 MB from the card for nothing.
        ("        // Added\n        stdBitmap_EnsureData(bgBitmap);\n", ""),
    ],
    "Gui/jkGUITitle.c": [
        # The bar at most ten times a second: each time is a whole picture.
        ("    if ( jkGuiTitle_loadPercent != (__int64)percentage )\n    {\n",
         "    static int64_t drawn_us;\n"
         "    if ( jkGuiTitle_loadPercent != (__int64)percentage && (percentage >= 100.0 || jkp_clock_us() - drawn_us > 100000) )\n    {\n"
         "        drawn_us = jkp_clock_us();\n"),
    ],
    # --- Players ---
    "World/jkPlayer.c": [
        # There is no other renderer: not a setting.
        ('    sithCvar_RegisterBool("r_softwareRenderer",          0,                         &rdroid_bSoftwareRenderer,          CVARFLAG_LOCAL);\n', ""),
        ('        stdJSON_SaveBool(ext_fpath, "bSoftwareRenderer", rdroid_bSoftwareRenderer);\n', ""),
        ('        rdroid_bSoftwareRenderer = stdJSON_GetBool(ext_fpath, "bSoftwareRenderer", rdroid_bSoftwareRenderer);\n',
         "        rdroid_bSoftwareRenderer = 1;\n"),
        ('#include "Devices/sithControl.h"\n', '#include "Devices/sithConsole.h"\n#include "Devices/sithControl.h"\n'),
        ("        stdConffile_CloseWrite();\n#ifdef TARGET_DREAMCAST\n        dcStorage_Flush(); // Added: persist",
         "        stdConffile_CloseWrite();\n"
         "        if (!jkp_write_ok()) sithConsole_PrintWString(u\"The settings could not be saved. Is the SD card full?\");\n"
         "#ifdef TARGET_DREAMCAST\n        dcStorage_Flush(); // Added: persist"),
        # A damaged player does not open here at all: that is a reason to repair, or the game would end.
        ("    if (!util_FileExistsLowLevel(fpath))\n        return 0;\n\n    stdString_snprintf(bakPath,",
         "    stdString_snprintf(bakPath,"),
        # The film that each player has seen: Mysteries of the Sith begins with another one.
        ("            _strncpy(&jkPlayer_cutscenePath[32 * jkPlayer_setNumCutscenes], \"01-02a.smk\", 0x1Fu);\n",
         "            _strncpy(&jkPlayer_cutscenePath[32 * jkPlayer_setNumCutscenes], Main_bMotsCompat ? \"jkmintro.san\" : \"01-02a.smk\", 0x1Fu);\n"),
        ("            if ( !_memcmp(pathIter, \"01-02a.smk\", 0xBu) )\n",
         "            if ( !strcmp(pathIter, Main_bMotsCompat ? \"jkmintro.san\" : \"01-02a.smk\") )\n"),
        # A damaged file could write past the end of the list.
        ("                for (int i = 0; i < jkPlayer_setNumCutscenes; i++)\n                {\n                    if ( !stdConffile_ReadArgs() )\n",
         "                if (jkPlayer_setNumCutscenes < 0 || jkPlayer_setNumCutscenes > 32) jkPlayer_setNumCutscenes = 0;\n"
         "                for (int i = 0; i < jkPlayer_setNumCutscenes; i++)\n                {\n                    if ( !stdConffile_ReadArgs() )\n"),
    ],
    # --- Saved games ---
    "Engine/sithCamera.c": [
        # The joints are set when the thing is drawn: they are empty in the first picture of a level or after a load.
        ("            if ( focusThing->moveType == SITH_MT_PATH && focusThing->renderData.paJointMatrices)\n",
         "            if ( focusThing->moveType == SITH_MT_PATH && focusThing->renderData.paJointMatrices\n"
         "                && rdVector_Dot3(&focusThing->renderData.paJointMatrices->lvec, &focusThing->renderData.paJointMatrices->lvec) > 0.5f )\n"),
    ],
    "World/sithWorld.c": [
        # A damaged level without things: "Could not load level!".
        ("            sithPlayer_PlacePlayers(pWorld);\n", "            if (!pWorld->aThings) return 0;\n            sithPlayer_PlacePlayers(pWorld);\n"),
    ],
    "Main/jkEpisode.c": [
        # The rest of a long line; a damaged file may end before the line does.
        ("pHS->fileGets(v17, v31, 64);", "if ( !pHS->fileGets(v17, v31, 64) ) _strcpy(v31, \"\\n\");"),
        ("pHS->fileGets(v17, v32, 64);", "if ( !pHS->fileGets(v17, v32, 64) ) _strcpy(v32, \"\\n\");"),
        ("pHS->fileGets(v2, sType, 64);", "if ( !pHS->fileGets(v2, sType, 64) ) _strcpy(sType, \"\\n\");", None),
        ("pHS->fileGets(v2, v31, 64);", "if ( !pHS->fileGets(v2, v31, 64) ) _strcpy(v31, \"\\n\");"),
        ("pHS->fileGets(v2, sFile, 64);", "if ( !pHS->fileGets(v2, sFile, 64) ) _strcpy(sFile, \"\\n\");"),
    ],
    "Main/sithMain.c": [
        # Before the save, which can fail on a full card: a death must not lead back to the level before.
        ("        if (jkp_autosave) sithGamesave_Save(v5, 1, 0, 0);\n",
         "        if (jkp_autosave) stdString_SafeStrCopy(sithGamesave_autosave_fname, v5, 128);\n"
         "        if (jkp_autosave) sithGamesave_Save(v5, 1, 0, 0);\n"),
    ],
    "Devices/sithSoundMixer.c": [
        # A looping sound without a place has no distances: they went into the saved game as its volume and place.
        # One in the middle of a fade is saved as it will be: the file has no room for where the fade goes, and it ended silent.
        ("            if (pSound)\n            {\n                if (iter->flags & SITHSOUNDFLAG_LOOP)\n"
         "                    sithDSSThing_PlaySound(\n",
         "            if (pSound)\n            {\n"
         "                int placed = iter->flags & (SITHSOUNDFLAG_FOLLOWSTHING | SITHSOUNDFLAG_ABSOLUTE);\n"
         "                int fades = (iter->flags & (SITHSOUNDFLAG_FADE_IN | SITHSOUNDFLAG_FADE_OUT)) && iter->volume > 0.0f;\n"
         "                if (iter->flags & SITHSOUNDFLAG_LOOP)\n"
         "                    sithDSSThing_PlaySound(\n"),
        ("                        iter->anonymous_5,\n                        iter->maxPosition,\n                        iter->flags,\n",
         "                        placed ? iter->anonymous_5 : fades ? iter->volume : iter->vol_2,\n"
         "                        iter->maxPosition,\n"
         "                        fades ? iter->flags & ~(SITHSOUNDFLAG_FADE_IN | SITHSOUNDFLAG_FADE_OUT) : iter->flags,\n"),
    ],
    "engine_config.h": [
        # The game's own number. The sixth level has more than 128, and a saved game of it did not load.
        ("#define SITHAI_MAX_ACTORS (128)", "#define SITHAI_MAX_ACTORS (256)"),
        # The menu uses six texts.
        ("#define JOYSTICK_MAX_STRS (3)", "#define JOYSTICK_MAX_STRS (6)"),
    ],
    # --- Reads outside a variable (address sanitizer) ---
    "Main/jkHudInv.c": [
        ("&jkHudInv_itemTexfmt, sizeof(rdTexFormat)) || std3D", "&jkHudInv_itemTexfmt, sizeof(Video_format.format)) || std3D"),
        ("&Video_format.format, sizeof(jkHudInv_itemTexfmt));", "&Video_format.format, sizeof(Video_format.format));"),
    ],
    "Engine/sithPuppet.c": [
        ("        v4 = &sithPup->playingAnim->keyframe;\n", "        v4 = sithPup->playingAnim ? &sithPup->playingAnim->keyframe : NULL;\n"),
    ],
    "Gameplay/sithPlayer.c": [
        # No saved game that can be read: the level again.
        ('        stdFnames_ChangeExt(v1, "jks");\n        sithGamesave_Restore(v1, 0, 0);\n',
         '        stdFnames_ChangeExt(v1, "jks");\n        if (!sithGamesave_Restore(v1, 0, 0)) jkMain_MissionReload();\n'),
        ("void sithPlayer_debug_loadauto(SithThing *player)\n{\n", "int jkMain_MissionReload();\nvoid sithPlayer_debug_loadauto(SithThing *player)\n{\n"),
    ],
    "Dss/sithGamesave.c": [
        ("            return sithGamesave_RestoreFile(fpath);\n        }\n    }\n    return 0;\n",
         "            return sithGamesave_RestoreFile(fpath);\n        }\n    }\n"
         "    if (jkp_save_check(fpath) == JKP_SAVE_DAMAGED) sithConsole_PrintWString(u\"This saved game is damaged.\");\n"
         "    return 0;\n"),
        ("        stdConffile_CloseWrite();\n",
         "        stdConffile_CloseWrite();\n"
         "        if (!jkp_write_ok())\n        {\n"
         "            sithConsole_PrintWString(u\"The game could not be saved. Is the SD card full?\");\n"
         "            sithMessage_g_outputstream = multiplayerFlagsSave;\n"
         "            sithGamesave_state = SITH_GS_NONE;\n"
         "            return 0;\n        }\n"
         "        if (!__strcmpi(stdFnames_FindMedName(sithGamesave_aCurFilename), \"quicksave.jks\"))\n"
         "            sithConsole_PrintWString(jkStrings_GetUniStringWithFallback(\"GUI_SLGAMEQUICKSAVED\"));\n"),
    ],
    "Gui/jkGUISaveLoad.c": [
        # Only the header, and only of a saved game that is complete.
        ('                v2 = pLowLevelHS->fileOpen(path, "rb"); // Added: pHS -> pLowLevelHS\n',
         "                v2 = jkp_open_save_header(path);\n"),
    ],
    "Main/jkControl.c": [
        # Said when it is true: sithGamesave_Process.
        ('                sithConsole_PrintWString(jkStrings_GetUniStringWithFallback("GUI_SLGAMEQUICKSAVED"));\n', ""),
    ],
}
