# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
"""Changes for patch_jk.py: input (port/jkp_input.c, port/jkp_binds.c).

Same form as PATCHES and HEADER_AFTER there, which these are added to.
"""

HEADER_AFTER = {
    "Platform/Common/stdControl.c", "Devices/sithControl.c", "World/jkPlayer.c",
    "Gui/jkGUIRend.c",  # with jkp_menu_min.c
}

PATCHES = {
    # These two go with jkp_menu_min.c.
    "Gui/jkGUIRend.c": [
        ("static jkGuiMenu *jkGuiRend_activeMenu = NULL;", "jkGuiMenu *jkGuiRend_activeMenu = NULL;"),
        # Back to the caller of the engine, not out of the program.
        ("            jk_exit(msgret);\n", "            jkp_leave();\n"),
    ],
    "Gui/jkGUIJoystick.c": [
        ("static int32_t jkGuiJoystick_bIsCapturingInputs;", "int32_t jkGuiJoystick_bIsCapturingInputs;"),
        # "Configure" opens the control panel of Windows.
        ("        jkGuiJoystick_aElements[JKGUIJOYSTICK_IDX_CALIBRATE_JOYSTICK].bIsVisible = 1;\n",
         "        jkGuiJoystick_aElements[JKGUIJOYSTICK_IDX_CALIBRATE_JOYSTICK].bIsVisible = 0;\n"),
        ("        Windows_CalibrateJoystick();\n", ""),
    ],
    "Gui/jkGUIMouse.c": [
        # The wheel is two buttons. The game's own texts have no name for them.
        ("#define NUM_MOUSE_ENTRIES (7)\n", "#define NUM_MOUSE_ENTRIES (7+2)\n"),
        ("#ifdef SDL2_RENDER\n  { KEY_MOUSE_B5, ",
         "#ifdef TARGET_TANMATSU\n"
         '  { KEY_MOUSE_WHEELUP,   "Mouse Wheel Up",   0, 0, NULL, 0, 0 },\n'
         '  { KEY_MOUSE_WHEELDOWN, "Mouse Wheel Down", 0, 0, NULL, 0, 0 },\n'
         "#endif\n#ifdef SDL2_RENDER\n  { KEY_MOUSE_B5, "),
    ],
    "Platform/Common/stdControl.c": [
        # The badge's outer space bars (jkp_port.h), named for the screen with the controls.
        ('{ DIK_CONVERT,        "DIK_CONVERT" }', '{ DIK_CONVERT,        "Right space bar" }'),
        ('{ DIK_NOCONVERT,      "DIK_NOCONVERT" }', '{ DIK_NOCONVERT,      "Left space bar" }'),
        ("    result = 1.5;\n", "    result = jkp_key_as_axis(keyNum);\n"),
    ],
    "Devices/sithControl.c": [
        ("    // TODO verify these\n    sithControl_DefaultHelper(INPUT_FUNC_MLOOK, DIK_V, 2);\n",
         "    jkp_bind_keyboard();\n    return;\n    sithControl_DefaultHelper(INPUT_FUNC_MLOOK, DIK_V, 2);\n"),
        ("void sithControl_RegisterMouseBindings()\n{\n",
         "void sithControl_RegisterMouseBindings()\n{\n    jkp_bind_mouse();\n    return;\n"),
        ("void sithControl_MapDefaultsJoystick() {\n",
         "void sithControl_MapDefaultsJoystick() {\n    jkp_bind_pad();\n    return;\n"),
        # "Always run" is the default: then the key for running walks.
        ("    if ( (sithWeapon_controlOptions & 2) != 0 || sithControl_GetKey(INPUT_FUNC_FAST, 0) )",
         "    if ( ((sithWeapon_controlOptions & 2) != 0) != (sithControl_GetKey(INPUT_FUNC_FAST, 0) != 0) )", None),
    ],
    "Main/jkControl.c": [
        # The message for the brightness key read a number that nothing sets.
        ('jkStrings_GetUniStringWithFallback("GAME_GAMMA"), jkGame_gamma);',
         'jkStrings_GetUniStringWithFallback("GAME_GAMMA"), Video_modeStruct.Video_8606A4);'),
    ],
    "World/jkPlayer.c": [
        # Upstream's consoles forget the player's own controls each time.
        ("        // HACK\n#ifdef TARGET_RETRO_HOMEBREW\n        sithControl_DefaultInit();\n#endif\n",
         "        jkp_bind_missing();\n"),
    ],
}
