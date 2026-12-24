// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Input, the engine's side. The engine listens in two ways and gets both:
//
//   - Play reads the state of keys and axes once in each picture
//     (stdControl_ReadControls). A key goes down and up at most once in a
//     picture; what came faster waits for the next one, so that a tap that
//     is shorter than a picture still counts.
//   - Menus, films and the chat line get window messages. For the menus and
//     films jkp_menu_event() makes them; for the chat line this file.
//
// Between play and menus everything is let go. What is still held then does
// nothing until it was released: the engine asks for that with
// stdControl_Flush(). The same after a death.
#include "jkp_port.h"

#include "Devices/sithControl.h"
#include "World/sithThing.h"
#include "Platform/stdControl.h"
#include "Win95/Window.h"
#include "globals.h"
#include "jk.h"
#include "stdPlatform.h"

extern int32_t jkGuiJoystick_bIsCapturingInputs; // no longer static: patch_input.py

enum { WAITING_MAX = 6 };

// --- Keys for play ---

static uint8_t s_down[JK_NUM_KEYS];    // the devices: down now
static uint8_t s_blocked[JK_NUM_KEYS]; // held since before the last flush
static uint8_t s_waiting[JK_NUM_KEYS]; // changes that the engine has not seen
static int     s_axes[JKP_PAD_AXES];

static bool key_change(int key, bool down) {
    if (key <= 0 || key >= JK_NUM_KEYS || s_down[key] == down) return false; // a keyboard's own repeat
    s_down[key] = down;
    if (s_blocked[key]) {
        s_blocked[key] = 0;
        return true;
    }
    // Two less: the last state stays right.
    if (++s_waiting[key] > WAITING_MAX) s_waiting[key] -= 2;
    return true;
}

static void key_click(int key) {
    if (key_change(key, true)) key_change(key, false);
}

static int key_of_pad(int button) {
    static const uint16_t hats[4] = {KEY_JOY1_HUP, KEY_JOY1_HDOWN, KEY_JOY1_HLEFT, KEY_JOY1_HRIGHT};
    if (button >= JKP_PAD_UP && button <= JKP_PAD_RIGHT) return hats[button - JKP_PAD_UP];
    return button < 8 ? KEY_JOY1_B1 + button : KEY_JOY1_B9 + button - 8;
}

static void forget_engine_keys(void) {
    memset(stdControl_aKeyInfo, 0, sizeof(stdControl_aKeyInfo));
    memset(stdControl_aKeyPressed, 0, sizeof(stdControl_aKeyPressed));
    memset(stdControl_aKeyIdleTimes, 0, sizeof(stdControl_aKeyIdleTimes));
    memset(stdControl_aAxisStates, 0, sizeof(stdControl_aAxisStates));
}

static void let_go(void) {
    memcpy(s_blocked, s_down, sizeof(s_blocked));
    memset(s_waiting, 0, sizeof(s_waiting));
    Window_lastXRel = Window_lastYRel = 0;
    forget_engine_keys();
}

// --- Events ---

static void message(UINT msg, WPARAM w) { Window_msg_main_handler(g_hWnd, msg, w, 0); }

// The controls' screens wait for the key or button to use: it is an answer,
// not a command. They read it as the game does.
static bool capturing(void) { return jkGuiKeyboard_bOnceIdk || jkGuiJoystick_bIsCapturingInputs; }

// The characters of a US keyboard, by key code. Both keyboards have these keys.
static int char_of_key(int key) {
    static const char plain[]   = "\0\0001234567890-=\0\0qwertyuiop[]\0\0asdfghjkl;'`\0\\zxcvbnm,./";
    static const char shifted[] = "\0\0!@#$%^&*()_+\0\0QWERTYUIOP{}\0\0ASDFGHJKL:\"~\0|ZXCVBNM<>?";
    if (key == DIK_SPACE) return ' ';
    if (key >= (int)sizeof(plain) - 1) return 0;
    return (s_down[DIK_LSHIFT] || s_down[DIK_RSHIFT]) ? shifted[key] : plain[key];
}

static void on_char(int c) {
    const jkp_event_t e = {.kind = JKP_EV_CHAR, .down = true, .code = c};
    if (c && !capturing() && !jkp_menu_event(&e)) message(WM_CHAR, c);
}

static void on_key(int key, bool down) {
    if (!key_change(key, down)) return;
    if (capturing() && key != DIK_ESCAPE) return;
    // For menus and text the three space bars are one.
    if (key == JKP_KEY_SPACE_LEFT || key == JKP_KEY_SPACE_RIGHT) key = DIK_SPACE;
    const int         c = down ? char_of_key(key) : 0; // before a menu opens in the next lines
    const jkp_event_t e = {.kind = JKP_EV_KEY, .down = down, .code = key};
    if (!jkp_menu_event(&e) && down) {
        switch (key) {
            case DIK_ESCAPE: message(WM_KEYFIRST, VK_ESCAPE); break;
            case DIK_RETURN:
            case DIK_NUMPADENTER: message(WM_CHAR, VK_RETURN); break;
            case DIK_BACK: message(WM_CHAR, VK_BACK); break;
        }
    }
    on_char(c);
}

static void on_mouse_move(const jkp_event_t* e) {
    if (jkp_menu_event(e)) return;
    Window_lastXRel += e->x;
    Window_lastYRel += e->y;
}

static void on_mouse_button(const jkp_event_t* e) {
    if (e->code <= 2 && key_change(KEY_MOUSE_B1 + e->code, e->down) && !capturing()) jkp_menu_event(e);
}

static void on_wheel(const jkp_event_t* e) {
    if (!capturing() && jkp_menu_event(e)) return;
    for (int n = e->y; n > 0; n--) key_click(KEY_MOUSE_WHEELUP);
    for (int n = e->y; n < 0; n++) key_click(KEY_MOUSE_WHEELDOWN);
}

// --- Game controller ---

// In menus and films the controller presses the keyboard's keys.
static void pad_as_key(int button, bool down) {
    static const uint8_t keys[JKP_PAD_BUTTONS] = {
        [JKP_PAD_A] = DIK_RETURN,  [JKP_PAD_B] = DIK_ESCAPE, [JKP_PAD_BACK] = DIK_ESCAPE, [JKP_PAD_START] = DIK_RETURN,
        [JKP_PAD_LB] = DIK_PRIOR,  [JKP_PAD_RB] = DIK_NEXT,  [JKP_PAD_UP] = DIK_UP,       [JKP_PAD_DOWN] = DIK_DOWN,
        [JKP_PAD_LEFT] = DIK_LEFT, [JKP_PAD_RIGHT] = DIK_RIGHT,
    };
    if (keys[button] && !capturing()) jkp_menu_key(keys[button], down);
}

static void on_pad_button(int button, bool down) {
    if (button >= JKP_PAD_BUTTONS || !key_change(key_of_pad(button), down)) return;
    if (!jkp_in_game()) pad_as_key(button, down);
    else if (down && button == JKP_PAD_START) message(WM_KEYFIRST, VK_ESCAPE);
}

// 0 in the middle fifth, then from 0 to the full value.
static int without_middle(int v) {
    enum { MIDDLE = 6553, FULL = 32767 };
    const int size = v < 0 ? -v : v;
    if (size <= MIDDLE) return 0;
    const int out = (size - MIDDLE) * FULL / (FULL - MIDDLE);
    return v < 0 ? -out : out;
}

static void on_pad_axis(int axis, int value) {
    static int8_t stick[2];
    if (axis >= JKP_PAD_AXES) return;
    int v = without_middle(value);
    // The view: finer near the middle.
    if (axis == JKP_PAD_RX || axis == JKP_PAD_RY) v = (v + (v < 0 ? -v : v) / 128 * (v / 128) / 2) / 2;
    s_axes[axis] = v;
    if (axis > JKP_PAD_LY) return;
    // The left stick is also the four arrow keys in menus: on at 5/8, off at 3/8.
    const int8_t before = stick[axis];
    int8_t       now    = value > 20000 ? 1 : value < -20000 ? -1 : 0;
    if (before * value > 12000) now = before;
    stick[axis] = now;
    if (now == before || jkp_in_game()) return;
    const int low = axis == JKP_PAD_LX ? JKP_PAD_LEFT : JKP_PAD_UP, high = axis == JKP_PAD_LX ? JKP_PAD_RIGHT : JKP_PAD_DOWN;
    if (before) pad_as_key(before < 0 ? low : high, false);
    if (now) pad_as_key(now < 0 ? low : high, true);
}

// --- The pump ---

// The controller's own screen needs to know that there is one.
static void pad_seen(void) { stdControl_aJoystickExists[0] = stdControl_aJoystickEnabled[0] = 1; }

// A message can open a menu that has its own loop, and that loop comes here
// again: every handler writes down what it knows before it sends.
void jkp_pump(void) {
    jkp_event_t e;
    while (jkp_event_next(&e)) {
        switch (e.kind) {
            case JKP_EV_KEY: on_key(e.code, e.down); break;
            case JKP_EV_CHAR: on_char(e.code); break;
            case JKP_EV_MOUSE_MOVE: on_mouse_move(&e); break;
            case JKP_EV_MOUSE_BUTTON: on_mouse_button(&e); break;
            case JKP_EV_WHEEL: on_wheel(&e); break;
            case JKP_EV_PAD_AXIS: pad_seen(); on_pad_axis(e.code, e.x); break;
            case JKP_EV_PAD_BUTTON: pad_seen(); on_pad_button(e.code, e.down); break;
        }
    }
}

void jkp_input_quit(void) { g_should_exit = 1; }

// --- stdControl: what the engine calls ---

int stdControl_Startup() {
    memset(stdControl_aKeyInfo, 0, sizeof(stdControl_aKeyInfo));
    // -0x7FFF: the middle is 0. No dead zone here: without_middle() has it.
    for (int i = AXIS_JOY1_X; i <= AXIS_JOY1_R; i++) stdControl_RegisterAxis(i, -0x7FFF, 0x7FFF, 0.0f);
    stdControl_RegisterAxis(AXIS_MOUSE_X, -250, 250, 0.0f);
    stdControl_RegisterAxis(AXIS_MOUSE_Y, -200, 200, 0.0f);
    stdControl_RegisterAxis(AXIS_MOUSE_Z, -20, 20, 0.0f); // the wheel is two buttons
    stdControl_aJoystickMaxButtons[0] = JKP_PAD_BUTTONS;
    stdControl_bStartup = 1;
    return 1;
}
void stdControl_Shutdown() { stdControl_bStartup = 0; }

void stdControl_Flush() {
    // What the devices did until now belongs to what was before.
    jkp_event_t e;
    while (jkp_event_next(&e)) {
        if (e.kind == JKP_EV_KEY) key_change(e.code, e.down);
        else if (e.kind == JKP_EV_MOUSE_BUTTON && e.code <= 2) key_change(KEY_MOUSE_B1 + e.code, e.down);
        else if (e.kind == JKP_EV_PAD_BUTTON && e.code < JKP_PAD_BUTTONS) key_change(key_of_pad(e.code), e.down);
        else if (e.kind == JKP_EV_PAD_AXIS) on_pad_axis(e.code, e.x);
    }
    let_go();
    stdControl_curReadTime = stdControl_lastReadTime = stdPlatform_GetTimeMsec();
}

void stdControl_SetActivation(int active) {
    if (!stdControl_bOpen) return;
    if (stdControl_bControlsActive != active) let_go();
    stdControl_bControlsActive = active;
}
int stdControl_Open() {
    stdControl_bOpen = 1;
    let_go();
    stdControl_bControlsActive = 1;
    return 1;
}
int stdControl_Close() {
    stdControl_bOpen = 0;
    let_go();
    stdControl_bControlsActive = 0;
    return 1;
}
int stdControl_ShowMouseCursor(int show_it) {
    static int state;
    return state += show_it ? 1 : -1;
}
void stdControl_ToggleMouse() {}
void stdControl_ShowSystemKeyboard() {}
void stdControl_HideSystemKeyboard() {}
BOOL stdControl_IsSystemKeyboardShowing() { return 0; }

void stdControl_ReadMouse() {
    stdControl_aAxisStates[AXIS_MOUSE_X] = Window_lastXRel;
    stdControl_aAxisStates[AXIS_MOUSE_Y] = Window_lastYRel;
    if (Window_lastXRel || Window_lastYRel) stdControl_bControlsIdle = 0;
    Window_lastXRel = Window_lastYRel = 0;
}

static uint16_t s_held_ms[JK_NUM_KEYS];

static bool bound_to(int key, int function) {
    const stdControlKeyInfo* info = &sithControl_aInputFuncToKeyinfo[function];
    for (uint32_t i = 0; i < info->numEntries; i++)
        if ((info->aEntries[i].flags & INPUT_MAPPING_FLAG_DXKEY) && info->aEntries[i].dxKeyNum == key) return true;
    return false;
}

// A key as an axis. Upstream has 1.5 for a held key and for the picture after
// it: 300 degrees a second, so that a tap turns 15 degrees or more at 40
// pictures a second. Here the original game's speed of 200, and half of it at
// first: a tap turns 3 degrees, to aim with. Walking stops at 1 anyway.
float jkp_key_as_axis(int key) {
    enum { SLOW_MS = 250 };
    if (!bound_to(key, INPUT_FUNC_TURN) && !bound_to(key, INPUT_FUNC_PITCH)) return 1.5f;
    if (!stdControl_aKeyInfo[key]) return 0.0f;
    return s_held_ms[key] >= SLOW_MS ? 1.0f : 0.5f + 0.5f / SLOW_MS * s_held_ms[key];
}

void stdControl_ReadControls() {
    if (!stdControl_bControlsActive) return;
    stdControl_bControlsIdle = 1;
    stdControl_curReadTime   = stdPlatform_GetTimeMsec();
    stdControl_readDeltaTime = stdControl_curReadTime - stdControl_lastReadTime;
    stdControl_updateKHz     = stdControl_readDeltaTime ? 1.0f / (float)stdControl_readDeltaTime : 1.0f;
    stdControl_updateHz      = stdControl_updateKHz * 1000.0f;

    // The dead player's keys do not move the one from the saved game.
    static bool was_dead;
    const bool  dead = sithPlayer_g_pLocalPlayerThing && (sithPlayer_g_pLocalPlayerThing->flags & SITH_TF_DEAD);
    if (was_dead && !dead) let_go();
    was_dead = dead;

    // Who types a line does not walk.
    static bool was_typing;
    if (was_typing != (jkHud_bChatOpen != 0)) let_go();
    was_typing = jkHud_bChatOpen != 0;
    if (was_typing) memset(s_waiting, 0, sizeof(s_waiting));

    for (int i = 0; i < JK_NUM_KEYS; i++) {
        bool down = stdControl_aKeyInfo[i];
        if (s_waiting[i]) {
            s_waiting[i]--;
            down = !down;
        }
        s_held_ms[i] = !down ? 0 : s_held_ms[i] > 60000 ? s_held_ms[i] : s_held_ms[i] + stdControl_readDeltaTime;
        stdControl_UpdateKeyState(i, down, stdControl_curReadTime);
    }
    static const uint8_t axes[JKP_PAD_AXES] = {AXIS_JOY1_X, AXIS_JOY1_Y, AXIS_JOY1_Z, AXIS_JOY1_R};
    for (int i = 0; i < JKP_PAD_AXES; i++) stdControl_aAxisStates[axes[i]] = s_axes[i];
    stdControl_ReadMouse();
    stdControl_lastReadTime = stdControl_curReadTime;
}
