// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The least that the menus need to be used with keys. jkp_screens.c has the
// same functions and takes the place of this file.
#include "jkp_port.h"

#include "Gui/jkGUIRend.h"
#include "Win95/Window.h"
#include "globals.h"
#include "jk.h"
#include "stdPlatform.h"

extern jkGuiMenu* jkGuiRend_activeMenu; // no longer static: patch_input.py

static int        s_x = 320, s_y = 240;
static jkGuiMenu* s_menu; // the last key was for it

static int clamp(int v, int most) { return v < 0 ? 0 : v > most ? most : v; }

static void message(UINT msg, WPARAM w, LPARAM l) { Window_msg_main_handler(g_hWnd, msg, w, l); }

bool jkp_in_game(void) {
    if (!jkGuiRend_activeMenu) s_menu = NULL;
    return jkGame_isDDraw && !jkGuiRend_activeMenu;
}

void jkp_menu_key(int dik, bool down) {
    jkGuiMenu* menu = jkGuiRend_activeMenu;
    if (!down) return;
    // The first choice is the way back.
    if (menu && menu != s_menu && menu->pEscapeKeyShortcutElement) menu->lastMouseOverClickable = menu->pEscapeKeyShortcutElement;
    s_menu = menu;
    jkGuiElement* e = menu ? menu->lastMouseOverClickable : NULL;
    switch (dik) {
        case DIK_LEFT: if (menu) jkGuiRend_FocusElementDir(menu, FOCUS_LEFT); break;
        case DIK_RIGHT: if (menu) jkGuiRend_FocusElementDir(menu, FOCUS_RIGHT); break;
        case DIK_UP: if (menu) jkGuiRend_FocusElementDir(menu, FOCUS_UP); break;
        case DIK_DOWN: if (menu) jkGuiRend_FocusElementDir(menu, FOCUS_DOWN); break;
        case DIK_SPACE:
            if (menu && menu->focusedElement && menu->focusedElement->type == ELEMENT_TEXTBOX) break; // a character
        case DIK_RETURN:
            if (!menu) message(WM_CHAR, VK_ESCAPE, 0); // a film
            else if (e && e->type != ELEMENT_TEXTBOX) jkGuiRend_InvokeClicked(e, menu, e->rect.x + 1, e->rect.y + 1, 0);
            else message(WM_KEYFIRST, VK_RETURN, 0);
            break;
        case DIK_ESCAPE:
            message(WM_KEYFIRST, VK_ESCAPE, 0);
            message(WM_CHAR, VK_ESCAPE, 0);
            break;
        case DIK_BACK: message(WM_CHAR, VK_BACK, 0); break;
    }
}

bool jkp_menu_event(const jkp_event_t* event) {
    if (jkp_in_game()) return false;
    if (event->kind == JKP_EV_KEY) jkp_menu_key(event->code, event->down);
    if (event->kind == JKP_EV_CHAR && jkGuiRend_activeMenu) message(WM_CHAR, event->code, 0);
    if (event->kind == JKP_EV_MOUSE_MOVE) {
        s_x = clamp(s_x + event->x, 639);
        s_y = clamp(s_y + event->y, 479);
        message(WM_MOUSEMOVE, 0, s_y << 16 | s_x);
    }
    if (event->kind == JKP_EV_MOUSE_BUTTON && event->code == 0) message(event->down ? WM_LBUTTONDOWN : WM_LBUTTONUP, 0, s_y << 16 | s_x);
    return true;
}

int jkp_menu_turn(void) {
    if (!jkp_next_turn() || g_should_exit) jkp_leave();
    jkp_pump();
    return 0;
}
