// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The default controls, for the badge's keyboard and what can be on its USB
// port. patch_jk.py puts these in the place of upstream's defaults, so the
// game's own screens for the controls show them, change them, save them with
// the player, and "Restore Defaults" brings them back.
//
// The arrows and the three space bars do what they do in the sibling port,
// tanmatsu-darkforces. F1 to F8 are in jkHudInv_InputInit() (jkHudInv.c).
#include "jkp_port.h"

#include "Devices/sithControl.h"
#include "globals.h"

enum { BACKWARDS = 4 }; // the other direction of an axis: back, right (turn), left (step), up (look)

static void axis(int function, int number, int flags, float scale) {
    stdControlKeyInfoEntry* entry = sithControl_BindAxis(function, number, flags);
    if (entry) entry->binaryAxisVal = scale;
}

typedef struct {
    uint8_t  function, flags;
    uint16_t key;
} bind_t;

// Mysteries of the Sith's engine turns the steps to the side round (sithControl.c).
static int slide(int flags) { return Main_bMotsCompat ? flags ^ BACKWARDS : flags; }

static void bind_all(const bind_t* binds, int count) {
    for (int i = 0; i < count; i++)
        sithControl_BindControl(binds[i].function, binds[i].key, binds[i].function == INPUT_FUNC_SLIDE ? slide(binds[i].flags) : binds[i].flags);
}
#define BIND_ALL(list) bind_all(list, sizeof(list) / sizeof(list[0]))

void jkp_bind_keyboard(void) {
    static const bind_t keys[] = {
        {INPUT_FUNC_FORWARD, 0, DIK_UP},
        {INPUT_FUNC_FORWARD, BACKWARDS, DIK_DOWN},
        {INPUT_FUNC_FORWARD, 0, DIK_W},
        {INPUT_FUNC_FORWARD, BACKWARDS, DIK_S},
        {INPUT_FUNC_TURN, 0, DIK_LEFT},
        {INPUT_FUNC_TURN, BACKWARDS, DIK_RIGHT},
        {INPUT_FUNC_SLIDE, BACKWARDS, DIK_A},
        {INPUT_FUNC_SLIDE, 0, DIK_D},
        {INPUT_FUNC_SLIDETOGGLE, 0, DIK_LMENU},
        {INPUT_FUNC_SLIDETOGGLE, 0, DIK_RMENU},
        {INPUT_FUNC_FAST, 0, DIK_LSHIFT},
        {INPUT_FUNC_FAST, 0, DIK_RSHIFT},
        {INPUT_FUNC_SLOW, 0, DIK_CAPITAL},
        {INPUT_FUNC_FIRE1, 0, JKP_KEY_SPACE_LEFT},
        {INPUT_FUNC_FIRE1, 0, DIK_RCONTROL},
        {INPUT_FUNC_JUMP, 0, DIK_SPACE},
        {INPUT_FUNC_JUMP, 0, DIK_X},
        {INPUT_FUNC_FIRE2, 0, JKP_KEY_SPACE_RIGHT},
        {INPUT_FUNC_FIRE2, 0, DIK_Z},
        {INPUT_FUNC_DUCK, 0, DIK_LCONTROL},
        {INPUT_FUNC_ACTIVATE, 0, DIK_RETURN},
        {INPUT_FUNC_ACTIVATE, 0, DIK_E},
        // Page Up and Page Down are Fn + Up and Fn + Down on the badge.
        {INPUT_FUNC_PITCH, BACKWARDS, DIK_NEXT},
        {INPUT_FUNC_PITCH, 0, DIK_PRIOR},
        {INPUT_FUNC_PITCH, BACKWARDS, DIK_L},
        {INPUT_FUNC_PITCH, 0, DIK_O},
        {INPUT_FUNC_CENTER, 0, DIK_C},
        {INPUT_FUNC_CENTER, 0, DIK_HOME},
        {INPUT_FUNC_SELECT1, 0, DIK_1},
        {INPUT_FUNC_SELECT2, 0, DIK_2},
        {INPUT_FUNC_SELECT3, 0, DIK_3},
        {INPUT_FUNC_SELECT4, 0, DIK_4},
        {INPUT_FUNC_SELECT5, 0, DIK_5},
        {INPUT_FUNC_SELECT6, 0, DIK_6},
        {INPUT_FUNC_SELECT7, 0, DIK_7},
        {INPUT_FUNC_SELECT8, 0, DIK_8},
        {INPUT_FUNC_SELECT9, 0, DIK_9},
        {INPUT_FUNC_SELECT0, 0, DIK_0},
        {INPUT_FUNC_PREVWEAPON, 0, DIK_Q},
        {INPUT_FUNC_NEXTWEAPON, 0, DIK_R},
        {INPUT_FUNC_PREVSKILL, 0, DIK_V},
        {INPUT_FUNC_USESKILL, 0, DIK_F},
        {INPUT_FUNC_NEXTSKILL, 0, DIK_G},
        {INPUT_FUNC_PREVSKILL, 0, DIK_SEMICOLON},
        {INPUT_FUNC_NEXTSKILL, 0, DIK_APOSTROPHE},
        {INPUT_FUNC_PREVINV, 0, DIK_Y},
        {INPUT_FUNC_USEINV, 0, DIK_U},
        {INPUT_FUNC_NEXTINV, 0, DIK_I},
        {INPUT_FUNC_PREVINV, 0, DIK_LBRACKET},
        {INPUT_FUNC_NEXTINV, 0, DIK_RBRACKET},
        {INPUT_FUNC_MAP, 0, DIK_TAB},
        {INPUT_FUNC_INCREASE, 0, DIK_EQUALS},
        {INPUT_FUNC_DECREASE, 0, DIK_MINUS},
        // F9 to F11 are Fn + F3 to F5 on the badge. No screenshot: this display cannot write one.
        {INPUT_FUNC_GAMESAVE, 0, DIK_F9},
        {INPUT_FUNC_GAMELOAD, 0, DIK_F10},
        {INPUT_FUNC_GAMMA, 0, DIK_F11},
        {INPUT_FUNC_TALK, 0, DIK_T},
        {INPUT_FUNC_TALLY, 0, DIK_GRAVE},
        // Only on a USB keyboard: upstream's keys.
        {INPUT_FUNC_FORWARD, 0, DIK_NUMPAD8},
        {INPUT_FUNC_FORWARD, BACKWARDS, DIK_NUMPAD2},
        {INPUT_FUNC_TURN, 0, DIK_NUMPAD4},
        {INPUT_FUNC_TURN, BACKWARDS, DIK_NUMPAD6},
        {INPUT_FUNC_SLIDE, BACKWARDS, DIK_NUMPAD1},
        {INPUT_FUNC_SLIDE, 0, DIK_NUMPAD3},
        {INPUT_FUNC_JUMP, 0, DIK_ADD},
        {INPUT_FUNC_FIRE2, 0, DIK_NUMPAD0},
        {INPUT_FUNC_CENTER, 0, DIK_NUMPAD5},
    };
    BIND_ALL(keys);
    if (!Main_bMotsCompat) return;
    // Mysteries of the Sith has 17 powers; F5 to F8 have the first four. Here
    // each of the others has a key too, of those that Jedi Knight leaves free.
    static const bind_t powers[] = {
        {INPUT_FUNC_ACTIVATE4, 0, DIK_H},          // healing
        {INPUT_FUNC_ACTIVATE5, 0, DIK_M},          // persuasion
        {INPUT_FUNC_ACTIVATE6, 0, DIK_B},          // blinding
        {INPUT_FUNC_ACTIVATE7, 0, DIK_COMMA},      // absorb
        {INPUT_FUNC_ACTIVATE8, 0, DIK_PERIOD},     // protection
        {INPUT_FUNC_ACTIVATE9, 0, DIK_K},          // grip
        {INPUT_FUNC_ACTIVATE10, 0, DIK_BACKSLASH}, // destruction
        {INPUT_FUNC_ACTIVATE11, 0, DIK_END},       // deadly sight: Fn + Right
        {INPUT_FUNC_ACTIVATE12, 0, DIK_SLASH},     // farsight
        {INPUT_FUNC_ACTIVATE13, 0, DIK_N},         // projection
        {INPUT_FUNC_ACTIVATE14, 0, DIK_J},         // saber throw
        {INPUT_FUNC_ACTIVATE15, 0, DIK_P},         // push
        {INPUT_FUNC_ACTIVATE16, 0, DIK_F12},       // chain lightning: Fn + F6
        {INPUT_FUNC_USELASTSELECTED, 0, DIK_DELETE}, // the power or item that was chosen last: Fn + Backspace
    };
    BIND_ALL(powers);
}

void jkp_bind_mouse(void) {
    // 8: a movement, not a position. Degrees for each count of the mouse; upstream
    // has 0.4 and 0.3. These are the sibling port's, which are good for a mouse of today.
    axis(INPUT_FUNC_TURN, AXIS_MOUSE_X, BACKWARDS | 8, 0.175f);
    axis(INPUT_FUNC_PITCH, AXIS_MOUSE_Y, BACKWARDS | 8, 0.175f);
    static const bind_t buttons[] = {
        {INPUT_FUNC_FIRE1, 0, KEY_MOUSE_B1},
        {INPUT_FUNC_FIRE2, 0, KEY_MOUSE_B2},
        {INPUT_FUNC_JUMP, 0, KEY_MOUSE_B3},
        {INPUT_FUNC_PREVWEAPON, 0, KEY_MOUSE_WHEELUP},
        {INPUT_FUNC_NEXTWEAPON, 0, KEY_MOUSE_WHEELDOWN},
    };
    BIND_ALL(buttons);
}

// Start opens the menu and is not here (jkp_input.c).
void jkp_bind_pad(void) {
    axis(INPUT_FUNC_FORWARD, AXIS_JOY1_Y, BACKWARDS, 1.0f);
    axis(INPUT_FUNC_SLIDE, AXIS_JOY1_X, slide(0), 1.0f);
    axis(INPUT_FUNC_TURN, AXIS_JOY1_Z, BACKWARDS, 1.0f);
    axis(INPUT_FUNC_PITCH, AXIS_JOY1_R, BACKWARDS, 1.0f);
    static const bind_t buttons[] = {
        {INPUT_FUNC_JUMP, 0, KEY_JOY1_B1},             // A
        {INPUT_FUNC_DUCK, 0, KEY_JOY1_B2},             // B
        {INPUT_FUNC_USELASTSELECTED, 0, KEY_JOY1_B3},  // X: the Force power or item that was chosen last
        {INPUT_FUNC_ACTIVATE, 0, KEY_JOY1_B4},         // Y
        {INPUT_FUNC_MAP, 0, KEY_JOY1_B5},              // Back
        {INPUT_FUNC_CENTER, 0, KEY_JOY1_B8},           // left stick
        {INPUT_FUNC_PREVWEAPON, 0, KEY_JOY1_B10},      // left shoulder
        {INPUT_FUNC_NEXTWEAPON, 0, KEY_JOY1_B11},      // right shoulder
        {INPUT_FUNC_FIRE2, 0, KEY_JOY1_B16},           // left trigger
        {INPUT_FUNC_FIRE1, 0, KEY_JOY1_B17},           // right trigger
        {INPUT_FUNC_NEXTINV, 0, KEY_JOY1_HUP},
        {INPUT_FUNC_PREVINV, 0, KEY_JOY1_HDOWN},
        {INPUT_FUNC_PREVSKILL, 0, KEY_JOY1_HLEFT},
        {INPUT_FUNC_NEXTSKILL, 0, KEY_JOY1_HRIGHT},
    };
    BIND_ALL(buttons);
    // The right stick: the lightsaber, which has another number in each game.
    sithControl_BindControl(Main_bMotsCompat ? INPUT_FUNC_SELECT1 : INPUT_FUNC_SELECT0, KEY_JOY1_B9, 0);
}

// After a player's own controls were read. A player from a PC knows nothing
// of the outer space bars, and one from before the days of USB no controller.
void jkp_bind_missing(void) {
    if (!sithControl_IsKeyBound(JKP_KEY_SPACE_LEFT) && !sithControl_IsKeyBound(JKP_KEY_SPACE_RIGHT)) {
        sithControl_BindControl(INPUT_FUNC_FIRE1, JKP_KEY_SPACE_LEFT, 0);
        sithControl_BindControl(INPUT_FUNC_FIRE2, JKP_KEY_SPACE_RIGHT, 0);
    }
    bool pad = false;
    for (int i = KEY_JOY1_B1; i <= KEY_JOY1_HDOWN; i++) pad |= sithControl_IsKeyBound(i) != 0;
    if (!pad) jkp_bind_pad();
}
