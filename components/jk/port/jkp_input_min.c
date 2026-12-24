// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The least input that the menus can be tested with: a test script's tap,
// char, mouse and button, no devices. jkp_input.c takes the place of this
// file.
#include "jkp_port.h"

#include <stdlib.h>
#include <string.h>

#include "Win95/Window.h"
#include "globals.h"
#include "jk.h"
#include "jkp_internal.h"

static jkp_event_t s_events[64];
static unsigned    s_in, s_out;

static void push(jkp_event_t event) {
    if (s_in - s_out < 64) s_events[s_in++ % 64] = event;
}

bool jkp_event_next(jkp_event_t* out) {
    if (s_in == s_out) return false;
    *out = s_events[s_out++ % 64];
    return true;
}

static int key_code(const char* name) {
    static const struct {
        const char* name;
        uint8_t     code;
    } keys[] = {{"esc", 0x01}, {"enter", 0x1C}, {"tab", 0x0F}, {"back", 0x0E}, {"space", 0x39}, {"up", 0xC8}, {"down", 0xD0},
                {"left", 0xCB}, {"right", 0xCD}, {"home", 0xC7}, {"end", 0xCF}, {"pgup", 0xC9}, {"pgdn", 0xD1},
                {"insert", 0xD2}, {"delete", 0xD3}, {"lshift", 0x2A}, {"minus", 0x0C}, {"equals", 0x0D}};
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
        if (!strcmp(keys[i].name, name)) return keys[i].code;
    static const char rows[] = "\0\0" "1234567890\0\0\0\0qwertyuiop\0\0\0\0asdfghjkl\0\0\0\0\0zxcvbnm";
    for (size_t i = 2; i < sizeof(rows) - 1; i++)
        if (rows[i] == name[0] && !name[1]) return (int)i;
    jkp_log("script: no key %s", name);
    return 0;
}

bool jkp_min_command(const char* command, const char* arg) {
    jkp_event_t event = {.kind = JKP_EV_KEY};
    if (!strcmp(command, "tap") && !strcmp(arg, "mouse1")) command = "button", arg = "0";
    if (!strcmp(command, "tap") || !strcmp(command, "press") || !strcmp(command, "release")) {
        event.code = key_code(arg);
        event.down = true;
        if (command[0] != 'r') push(event);
        event.down = false;
        if (command[0] != 'p') push(event);
    } else if (!strcmp(command, "char")) {
        event.kind = JKP_EV_CHAR;
        event.down = true;
        for (; *arg; arg++) {
            event.code = (uint8_t)*arg;
            push(event);
        }
    } else if (!strcmp(command, "mouse")) {
        int x = 0, y = 0;
        sscanf(arg, "%d %d", &x, &y);
        push((jkp_event_t){.kind = JKP_EV_MOUSE_MOVE, .x = x, .y = y});
    } else if (!strcmp(command, "button")) {
        push((jkp_event_t){.kind = JKP_EV_MOUSE_BUTTON, .down = true, .code = atoi(arg)});
        push((jkp_event_t){.kind = JKP_EV_MOUSE_BUTTON, .down = false, .code = atoi(arg)});
    } else return false;
    return true;
}

void jkp_pump(void) {
    jkp_event_t event;
    int         pressed = -1;
    while (s_in != s_out) {
        // The game reads the keys once a picture: a key goes up in a later one.
        if (!s_events[s_out % 64].down && s_events[s_out % 64].code == pressed) break;
        jkp_event_next(&event);
        if (event.kind == JKP_EV_KEY) {
            // Also the keyboard page reads the state of the keys, for the one to bind.
            if (!event.down || jkp_in_game() || jkGuiKeyboard_bOnceIdk) jkp_keys[event.code & 255] = event.down;
            if (event.down) pressed = event.code;
        }
        if (jkp_menu_event(&event) || event.kind != JKP_EV_KEY) continue;
        if (event.down && event.code == 0x01 && jkp_in_game()) Window_msg_main_handler(g_hWnd, WM_KEYFIRST, VK_ESCAPE, 0);
    }
}
