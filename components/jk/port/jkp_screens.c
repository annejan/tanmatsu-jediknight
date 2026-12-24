// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The menus on a machine without windows and, mostly, without a mouse: when
// their picture is shown, which item has the focus and what each key does.
// Also the texts for a start that cannot go on.
//
// A menu of the engine is a loop that waits in Window_MessageLoop. That is
// jkp_menu_turn here: events, a new picture when something changed, a rest.
#include "jkp_port.h"

#include <stdlib.h>
#include <sys/stat.h>

#include "Devices/sithConsole.h"
#include "Gameplay/sithInventory.h"
#include "General/stdBitmap.h"
#include "General/stdFont.h"
#include "Gui/jkGUI.h"
#include "Gui/jkGUIDialog.h"
#include "Gui/jkGUIRend.h"
#include "Main/jkDev.h"
#include "Main/jkGame.h"
#include "Main/jkMain.h"
#include "Main/jkSmack.h"
#include "Main/jkStrings.h"
#include "Platform/wuRegistry.h"
#include "Win95/Video.h"
#include "Win95/Window.h"
#include "Win95/stdDisplay.h"
#include "globals.h"
#include "jk.h"
#include "jkp_internal.h"

extern jkGuiMenu* jkGuiRend_activeMenu; // no longer static: patch_jk.py
extern int32_t    jkGuiRend_bNeedPaint;
extern int32_t    jkGuiRend_menuNestDepth;

// DirectInput key codes
enum {
    K_ESC = 0x01, K_MINUS = 0x0C, K_EQUALS = 0x0D, K_BACK = 0x0E, K_TAB = 0x0F, K_W = 0x11, K_R = 0x13, K_O = 0x18,
    K_ENTER = 0x1C, K_A = 0x1E, K_S = 0x1F, K_D = 0x20, K_LSHIFT = 0x2A, K_RSHIFT = 0x36, K_SPACE = 0x39,
    K_PADMINUS = 0x4A, K_PADPLUS = 0x4E, K_PADENTER = 0x9C, K_HOME = 0xC7, K_UP = 0xC8, K_PGUP = 0xC9, K_LEFT = 0xCB,
    K_RIGHT = 0xCD, K_END = 0xCF, K_DOWN = 0xD0, K_PGDN = 0xD1, K_INSERT = 0xD2, K_DELETE = 0xD3
};

// --- The picture ---

static bool    s_dirty;
static int     s_shown_depth;
static int64_t s_shown_us;
static bool    s_pointer;       // a mouse moved: show where it is
static int     s_x = JKP_MENU_WIDTH / 2, s_y = JKP_MENU_HEIGHT / 2;

bool jkp_in_game(void) { return jkGame_isDDraw && jkGuiRend_menuNestDepth == 0; }

// 1 is the edge, 2 the inside.
static const uint8_t arrow[17][12] = {
    {1}, {1, 1}, {1, 2, 1}, {1, 2, 2, 1}, {1, 2, 2, 2, 1}, {1, 2, 2, 2, 2, 1}, {1, 2, 2, 2, 2, 2, 1},
    {1, 2, 2, 2, 2, 2, 2, 1}, {1, 2, 2, 2, 2, 2, 2, 2, 1}, {1, 2, 2, 2, 2, 2, 2, 2, 2, 1},
    {1, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1}, {1, 2, 2, 1, 2, 2, 1}, {1, 2, 1, 0, 1, 2, 2, 1}, {1, 1, 0, 0, 1, 2, 2, 1},
    {1, 0, 0, 0, 0, 1, 2, 2, 1}, {0, 0, 0, 0, 0, 1, 2, 2, 1}, {0, 0, 0, 0, 0, 0, 1, 1},
};

// The palettes differ from menu to menu: take the darkest and the lightest colour.
static void find_colours(const uint8_t* rgb, uint8_t* dark, uint8_t* light) {
    int least = 9999, most = -1;
    for (int i = 0; i < 256; i++, rgb += 3) {
        int sum = rgb[0] + rgb[1] + rgb[2];
        if (sum < least) least = sum, *dark = i;
        if (sum > most) most = sum, *light = i;
    }
}

// What is drawn over the menu's picture, only for the time that it is shown.
typedef struct {
    uint8_t* pixels;
    uint8_t  dark, light;
    int      count;
    struct {
        int     at;
        uint8_t was;
    } under[440];
} overlay_t;

static void put(overlay_t* o, int x, int y, uint8_t colour) {
    if (x < 0 || y < 0 || x >= JKP_MENU_WIDTH || y >= JKP_MENU_HEIGHT || o->count == 440) return;
    int at                 = y * JKP_MENU_WIDTH + x;
    o->under[o->count].at  = at;
    o->under[o->count].was = o->pixels[at];
    o->count++;
    o->pixels[at] = colour;
}

// A triangle, 7 wide and 13 high, that points to the item.
static void marker(overlay_t* o, int tip, int middle, int direction) {
    for (int x = 0; x < 7; x++)
        for (int y = -x; y <= x; y++) put(o, tip - direction * x, middle + y, y == -x || y == x || x == 6 ? o->dark : o->light);
}

static jkGuiElement* focus_of(jkGuiMenu* menu);

// The lighter text of the item with the focus is hard to see: mark it.
static void draw_focus(overlay_t* o) {
    jkGuiMenu*    menu = jkGuiRend_menuNestDepth ? jkGuiRend_activeMenu : NULL;
    jkGuiElement* e    = menu ? focus_of(menu) : NULL;
    if (e && e->type == ELEMENT_PICBUTTON) { // a Force power
        const rdRect* r = &e->rect;
        for (int i = -3; i <= 9; i++) {
            put(o, r->x + i, r->y - 3, o->light);
            put(o, r->x - 3, r->y + i, o->light);
            put(o, r->x + r->width + 2 - i - 3, r->y - 3, o->light);
            put(o, r->x + r->width + 2, r->y + i, o->light);
            put(o, r->x + i, r->y + r->height + 2, o->light);
            put(o, r->x - 3, r->y + r->height + 2 - i - 3, o->light);
            put(o, r->x + r->width + 2 - i - 3, r->y + r->height + 2, o->light);
            put(o, r->x + r->width + 2, r->y + r->height + 2 - i - 3, o->light);
        }
        return;
    }
    if (!e || (e->type != ELEMENT_TEXTBUTTON && e->type != ELEMENT_CHECKBOX && e->type != ELEMENT_SLIDER)) return;
    int middle = e->rect.y + e->rect.height / 2, left = e->rect.x, width = e->rect.width;
    if (e->type == ELEMENT_TEXTBUTTON && e->wstr) {
        int text = stdFont_sub_4355F0(menu->fonts[e->textType], e->wstr);
        if (text > 0 && text < width) {
            if (e->selectedTextEntry & 1) left += (width - text) / 2;
            width = text;
        }
        marker(o, left + width + 5, middle, -1);
    }
    marker(o, left < 12 ? 7 : left - 5, middle, 1); // the first sliders begin at the edge
}

static void picture_out(const char* shot) {
    if (Video_menuBuffer.format.width != JKP_MENU_WIDTH || Video_menuBuffer.format.height != JKP_MENU_HEIGHT) return;
    const uint8_t* rgb = (const uint8_t*)stdDisplay_masterPalette;
    overlay_t      o;
    o.pixels = (uint8_t*)Video_menuBuffer.surface_lock_alloc;
    o.count  = 0;
    if (!o.pixels) return;
    find_colours(rgb, &o.dark, &o.light);
    draw_focus(&o);
    for (int y = 0; s_pointer && y < 17; y++)
        for (int x = 0; x < 12; x++)
            if (arrow[y][x]) put(&o, s_x + x, s_y + y, arrow[y][x] == 1 ? o.dark : o.light);
    if (shot) jkp_shot(shot, o.pixels, JKP_MENU_WIDTH, JKP_MENU_HEIGHT, rgb);
    else jkp_show_menu(o.pixels, JKP_MENU_HEIGHT, rgb);
    while (o.count--) o.pixels[o.under[o.count].at] = o.under[o.count].was;
}

void jkp_menu_shot(const char* name) { picture_out(name); }

void jkp_menu_present(void) {
    if (!s_dirty || jkGame_isDDraw) return;
    s_dirty       = false;
    s_shown_depth = jkGuiRend_menuNestDepth;
    s_shown_us    = jkp_clock_us();
    picture_out(NULL);
}

// A menu that waits is shown once a turn, after all its changes. While a
// level loads nothing takes turns: show at once, but not more often than the
// eye needs, because each picture takes time from the loading.
void jkp_menu_changed(void) {
    if (jkGame_isDDraw) return;
    s_dirty = true;
    if (jkGuiRend_menuNestDepth == 0 && (s_shown_depth != 0 || jkp_clock_us() - s_shown_us > 100000)) jkp_menu_present();
}

// --- The focus ---
// The engine marks the item under the mouse, and lists and text fields also
// have a focus of their own. The keys move both together.

static const char* text_of(const jkGuiElement* e, char* out, int size) {
    int i = 0;
    if (e && (e->type == ELEMENT_TEXT || e->type == ELEMENT_TEXTBUTTON || e->type == ELEMENT_CHECKBOX) && e->wstr)
        for (; e->wstr[i] && i < size - 1; i++) out[i] = e->wstr[i] < 128 ? (char)e->wstr[i] : '?';
    out[i] = 0;
    return out;
}

static bool can_focus(const jkGuiElement* e) {
    if (!e->bIsVisible || e->enableHover || e->rect.width < 2 || e->rect.height < 2) return false;
    switch (e->type) {
        case ELEMENT_TEXTBUTTON:
        case ELEMENT_PICBUTTON:
        case ELEMENT_CHECKBOX:
        case ELEMENT_LISTBOX:
        case ELEMENT_TEXTBOX:
        case ELEMENT_SLIDER: return true;
        default: return false;
    }
}

static jkGuiElement* focus_of(jkGuiMenu* menu) {
    jkGuiElement* e = menu->focusedElement;
    if (e && can_focus(e)) return e;
    e = menu->lastMouseOverClickable;
    return e && can_focus(e) ? e : NULL;
}

static void set_focus(jkGuiMenu* menu, jkGuiElement* e) {
    jkGuiElement* before = menu->focusedElement;
    bool          keys   = e->type == ELEMENT_LISTBOX || e->type == ELEMENT_TEXTBOX;
    menu->focusedElement = keys ? e : NULL;
    if (before && before != e) jkGuiRend_UpdateAndDrawClickable(before, menu, 1);
    jkGuiRend_ClickableMouseover(menu, e);
    if (keys) jkGuiRend_UpdateAndDrawClickable(e, menu, 1);
    if (e->type == ELEMENT_LISTBOX) jkGuiRend_InvokeEvent(e, menu, JKGUI_EVENT_KEYDOWN, VK_SHIFT); // shows the entry's details
    if (e->type == ELEMENT_TEXTBOX) jkGuiRend_InvokeEvent(e, menu, JKGUI_EVENT_KEYDOWN, VK_END);
}

// The nearest item in a direction; items straight ahead win from items aside.
static jkGuiElement* neighbour(jkGuiMenu* menu, jkGuiElement* from, int dx, int dy) {
    jkGuiElement* best = NULL;
    int           cost = 1 << 30;
    for (jkGuiElement* e = menu->paElements; e->type != ELEMENT_END; e++) {
        if (e == from || !can_focus(e)) continue;
        if (!from) {
            best = e;
            break;
        }
        const rdRect *a = &from->rect, *b = &e->rect;
        int           ahead, aside, centre;
        int           ax = 2 * a->x + a->width, ay = 2 * a->y + a->height;
        int           bx = 2 * b->x + b->width, by = 2 * b->y + b->height;
        if (dy) {
            ahead  = dy > 0 ? b->y - (a->y + a->height) : a->y - (b->y + b->height);
            aside  = b->x > a->x + a->width ? b->x - (a->x + a->width) : a->x > b->x + b->width ? a->x - (b->x + b->width) : 0;
            centre = abs(ax - bx) / 2;
            if ((by - ay) * dy <= 0) continue;
        } else {
            ahead  = dx > 0 ? b->x - (a->x + a->width) : a->x - (b->x + b->width);
            aside  = b->y > a->y + a->height ? b->y - (a->y + a->height) : a->y > b->y + b->height ? a->y - (b->y + b->height) : 0;
            centre = abs(ay - by) / 2;
            if ((bx - ax) * dx <= 0) continue;
        }
        // Beside each other is not one below the other: a high list next to its buttons.
        int least = dy ? (a->height < b->height ? a->height : b->height) : (a->width < b->width ? a->width : b->width);
        if (aside > 0 && ahead < -least / 2) continue;
        if (ahead < 0) ahead = 0;
        // A wide text button is much wider than its text: the middle counts too.
        // To the left and right, what is in the same line comes first.
        int c = (dx && !aside ? 1 : 4) * ahead + 8 * aside + centre;
        if (c < cost) cost = c, best = e;
    }
    // From above, OK comes before Cancel or Quit beside it.
    jkGuiElement* ok = menu->pReturnKeyShortcutElement;
    if (best && dy > 0 && best->hoverId == -1 && ok && ok != from && can_focus(ok) && ok->rect.y == best->rect.y) best = ok;
    return best;
}

static void move_focus(jkGuiMenu* menu, int dx, int dy) {
    jkGuiElement* to = neighbour(menu, focus_of(menu), dx, dy);
    if (to) set_focus(menu, to);
}

#ifndef ESP_PLATFORM
// A test on the PC: can the arrows alone get to each item of this menu, and does Escape do something?
static void check_arrows(jkGuiMenu* menu, jkGuiElement* from) {
    uint8_t seen[128] = {0};
    int     queue[128], in = 0, out = 0;
    if (from) seen[queue[in++] = (int)(from - menu->paElements)] = 1;
    while (out < in) {
        jkGuiElement* e = &menu->paElements[queue[out++]];
        for (int way = 0; way < 4; way++) {
            if (way >= 2 && (e->type == ELEMENT_TEXTBOX || e->type == ELEMENT_SLIDER)) break; // left and right are its own
            jkGuiElement* to = neighbour(menu, e, way == 2 ? -1 : way == 3, way == 0 ? -1 : way == 1);
            if (to && !seen[to - menu->paElements]) seen[queue[in++] = (int)(to - menu->paElements)] = 1;
        }
    }
    for (jkGuiElement* e = menu->paElements; e->type != ELEMENT_END; e++) {
        char name[64];
        if (can_focus(e) && !seen[e - menu->paElements]) jkp_log("UNREACHABLE item %d %s", (int)(e - menu->paElements), text_of(e, name, sizeof(name)));
    }
    const jkGuiElement* escape = menu->pEscapeKeyShortcutElement;
    if (!escape || !can_focus(escape)) jkp_log("NO ESCAPE from this menu");
}
#endif

static void next_focus(jkGuiMenu* menu, int step) {
    int count = 0;
    while (menu->paElements[count].type != ELEMENT_END) count++;
    jkGuiElement* from = focus_of(menu);
    int           at   = from ? (int)(from - menu->paElements) : (step > 0 ? -1 : 0);
    for (int i = 0; i < count; i++) {
        at = (at + step + count) % count;
        if (can_focus(&menu->paElements[at])) {
            set_focus(menu, &menu->paElements[at]);
            return;
        }
    }
}

// Where the focus was in a menu that opened another one, to come back to it.
// Forgotten when the game goes on.
static struct {
    const jkGuiMenu* menu;
    int              element, state;
} s_left[16];
static int s_left_next, s_state;
void       jkp_menu_forget(void) { s_state++; }

static void remember_focus(jkGuiMenu* menu) {
    jkGuiElement* e = focus_of(menu);
    if (!e) return;
    int i = 0;
    while (i < 16 && s_left[i].menu != menu) i++;
    if (i == 16) i = s_left_next++ % 16;
    s_left[i].menu    = menu;
    s_left[i].element = (int)(e - menu->paElements);
    s_left[i].state   = s_state;
}

static bool is_dialog(const jkGuiMenu* menu) { return menu->pBgBitmap == NULL; }

static bool is_map(const jkGuiMenu* menu) {
    return menu->paElements[1].type == ELEMENT_CUSTOM && menu->paElements[2].type == ELEMENT_PICBUTTON && menu->paElements[2].hoverId == 100;
}

static void release_keys(void);

void jkp_menu_opened(jkGuiMenu* menu) {
    jkGuiElement *first = NULL, *control = NULL, *back = NULL, *page = NULL;
    release_keys();
    for (jkGuiElement* e = menu->paElements; e->type != ELEMENT_END; e++) {
        // The badge has one display mode: no page for it.
        if (e->hoverId == 102 && e->type == ELEMENT_TEXTBUTTON && e->bIsVisible) {
            e->bIsVisible = 0;
            jkGuiRend_UpdateAndDrawClickable(e, menu, 1);
        }
        if (!can_focus(e)) continue;
        if (!first) first = e;
        // The setup's buttons to its pages: 100 to 104, those below "controls" from 105.
        if (e->type == ELEMENT_TEXTBUTTON && e->hoverId >= 100 && e->hoverId <= 108 && (!page || (page->hoverId < 105 && e->hoverId >= 105))) page = e;
        // Force powers with a "reset": there are stars to give.
        if (e->type == ELEMENT_TEXTBUTTON && e->hoverId == 0 && first->type == ELEMENT_PICBUTTON) page = first;
        if (!control && (e->type == ELEMENT_CHECKBOX || e->type == ELEMENT_SLIDER)) control = e;
    }
    for (int i = 0; i < 16 && !is_dialog(menu); i++)
        if (s_left[i].menu == menu && s_left[i].state == s_state && can_focus(&menu->paElements[s_left[i].element]))
            back = &menu->paElements[s_left[i].element];
    jkGuiElement* e = menu->focusedElement;
    if (e && (!can_focus(e) || (e->type != ELEMENT_LISTBOX && e->type != ELEMENT_TEXTBOX))) menu->focusedElement = e = NULL;
    if (!e) e = back;
    if (!e) e = control ? control : page;
    if (!e) e = menu->pReturnKeyShortcutElement;
    if (!e || !can_focus(e)) e = first;
    if (e) set_focus(menu, e);

    char title[64] = "", focus[64];
    for (jkGuiElement* t = menu->paElements; t->type != ELEMENT_END && !title[0]; t++)
        if (t->bIsVisible) text_of(t, title, sizeof(title));
    jkp_log("MENU %s: %s%s", title, e ? text_of(e, focus, sizeof(focus)) : "no focus", e == menu->focusedElement ? " (field)" : "");
#ifndef ESP_PLATFORM
    if (!is_map(menu)) check_arrows(menu, e);
#endif
    if (is_map(menu)) {
        static const char16_t help[] = u"Arrows turn, WASD move, + - zoom, O orbit, R reset";
        menu->paElements[0].wstr = help;
        jkGuiRend_UpdateAndDrawClickable(&menu->paElements[0], menu, 1);
    }
}

// --- Keys ---

static uint8_t s_repeat_key;
static uint32_t s_repeat_at;
static bool    s_shift;

static void release_keys(void) { s_repeat_key = 0; }

static void message(UINT msg, WPARAM w, LPARAM l) { Window_msg_main_handler(g_hWnd, msg, w, l); }

static int windows_key(int dik) {
    switch (dik) {
        case K_ESC: return VK_ESCAPE;
        case K_BACK: return VK_BACK;
        case K_TAB: return VK_TAB;
        case K_ENTER:
        case K_PADENTER: return VK_RETURN;
        case K_SPACE: return VK_SPACE;
        case K_HOME: return VK_HOME;
        case K_END: return VK_END;
        case K_PGUP: return VK_PRIOR;
        case K_PGDN: return VK_NEXT;
        case K_UP: return VK_UP;
        case K_DOWN: return VK_DOWN;
        case K_LEFT: return VK_LEFT;
        case K_RIGHT: return VK_RIGHT;
        case K_INSERT: return VK_INSERT;
        case K_DELETE: return VK_DELETE;
        default: return 0;
    }
}

// The engine's own Enter presses the menu's OK whatever has the focus.
static void press(jkGuiMenu* menu) {
    jkGuiElement* e = focus_of(menu);
    if (e && (e->type == ELEMENT_TEXTBUTTON || e->type == ELEMENT_PICBUTTON || e->type == ELEMENT_CHECKBOX)) {
        remember_focus(menu);
        jkGuiRend_InvokeClicked(e, menu, e->rect.x + 1, e->rect.y + 1, 0);
    } else if (e && e->type == ELEMENT_LISTBOX && e->clickHandlerFunc) {
        jkGuiRend_InvokeEvent(e, menu, JKGUI_EVENT_KEYDOWN, VK_RETURN);
    } else {
        message(WM_KEYFIRST, VK_RETURN, 0);
    }
}

static void slide(jkGuiMenu* menu, jkGuiElement* e, int direction) {
    int most = (int)(intptr_t)e->unistr, step = most > 40 ? most / 20 : 1;
    int now  = e->selectedTextEntry + direction * step;
    e->selectedTextEntry = now < 0 ? 0 : now > most ? most : now;
    jkGuiRend_UpdateAndDrawClickable(e, menu, 1);
}

// The map's buttons work as long as they are held. The keys hold them.
static bool map_key(jkGuiMenu* menu, int dik, bool down) {
    static const uint8_t held[][2] = {{K_LEFT, 102}, {K_RIGHT, 103}, {K_UP, 104}, {K_DOWN, 105}, {K_A, 106}, {K_D, 107},
                                      {K_W, 108}, {K_S, 109}, {K_EQUALS, 100}, {K_PADPLUS, 100}, {K_PGUP, 100},
                                      {K_MINUS, 101}, {K_PADMINUS, 101}, {K_PGDN, 101}};
    for (size_t i = 0; i < sizeof(held) / 2; i++) {
        if (held[i][0] != dik) continue;
        jkGuiElement* e = jkGuiRend_MenuGetClickableById(menu, held[i][1]);
        if (down) menu->lastMouseDownClickable = e;
        else if (menu->lastMouseDownClickable == e) menu->lastMouseDownClickable = NULL;
        return true;
    }
    if (dik != K_O && dik != K_R) return false;
    if (down) jkGuiRend_InvokeClicked(jkGuiRend_MenuGetClickableById(menu, dik == K_O ? 110 : 111), menu, 0, 0, 0);
    return true;
}

static void key_down(jkGuiMenu* menu, int dik) {
    jkGuiElement* e = focus_of(menu);
    int           type = e ? e->type : -1, key = windows_key(dik);
    switch (dik) {
        case K_UP:
        case K_DOWN:
            if (type == ELEMENT_LISTBOX) {
                int before = e->selectedTextEntry;
                jkGuiRend_InvokeEvent(e, menu, JKGUI_EVENT_KEYDOWN, key);
                if (before != e->selectedTextEntry) return;
            }
            move_focus(menu, 0, dik == K_UP ? -1 : 1);
            return;
        case K_LEFT:
        case K_RIGHT:
            if (type == ELEMENT_TEXTBOX) jkp_offered(e->wstr), jkGuiRend_InvokeEvent(e, menu, JKGUI_EVENT_KEYDOWN, key);
            else if (type == ELEMENT_SLIDER) slide(menu, e, dik == K_LEFT ? -1 : 1);
            else move_focus(menu, dik == K_LEFT ? -1 : 1, 0);
            return;
        case K_TAB: next_focus(menu, s_shift ? -1 : 1); return;
        case K_BACK:
            if (type == ELEMENT_TEXTBOX) message(WM_CHAR, VK_BACK, 0);
            return;
        case K_SPACE:
            if (type != ELEMENT_TEXTBOX) press(menu);
            return;
        case K_ENTER:
        case K_PADENTER: press(menu); return;
        case K_ESC:
            remember_focus(menu);
            message(WM_KEYFIRST, VK_ESCAPE, 0);
            return;
        default:
            if (key) message(WM_KEYFIRST, key, 0);
    }
}

// The keyboard page waits for the key to bind: it reads the keys as the game does.
static bool is_binding(void) { return jkGuiKeyboard_bOnceIdk != 0; }

void jkp_menu_key(int dik, bool down) {
    jkGuiMenu* menu = jkGuiRend_menuNestDepth ? jkGuiRend_activeMenu : NULL;
    // Here: a gamepad's buttons come without an event. Not over a film: its picture has other colours than a menu's.
    if (down && s_pointer) s_pointer = false, s_dirty |= menu != NULL;
    if (dik == K_LSHIFT || dik == K_RSHIFT) s_shift = down;
    if (!menu) {
        // A film or the credits: they know Escape (the end) and Space (wait).
        if (down && !jkGame_isDDraw && windows_key(dik)) {
            message(WM_KEYFIRST, windows_key(dik), 0);
            if (dik == K_ESC || dik == K_SPACE) message(WM_CHAR, windows_key(dik), 0);
            else if (dik == K_ENTER) message(WM_CHAR, VK_ESCAPE, 0);
        }
        return;
    }
    if (is_binding()) return;
    if (is_map(menu) && map_key(menu, dik, down)) return;
    if (!down) {
        if (s_repeat_key == dik) s_repeat_key = 0;
        return;
    }
    if (dik == K_UP || dik == K_DOWN || dik == K_LEFT || dik == K_RIGHT || dik == K_BACK) {
        s_repeat_key = dik;
        s_repeat_at  = jkp_time_ms() + 400;
    }
    key_down(menu, dik);
}

// --- Events and turns ---

bool jkp_menu_event(const jkp_event_t* event) {
    if (jkp_in_game()) return false;
    jkGuiMenu* menu = jkGuiRend_menuNestDepth ? jkGuiRend_activeMenu : NULL;
    switch (event->kind) {
        case JKP_EV_KEY:
            jkp_menu_key(event->code, event->down);
            break;
        case JKP_EV_CHAR:
            if (menu && !is_binding() && event->code >= 32) message(WM_CHAR, event->code, 0);
            break;
        case JKP_EV_MOUSE_MOVE:
        case JKP_EV_MOUSE_BUTTON:
            if (event->kind == JKP_EV_MOUSE_MOVE) {
                s_x += event->x;
                s_y += event->y;
                if (s_x < 0) s_x = 0;
                if (s_y < 0) s_y = 0;
                if (s_x >= JKP_MENU_WIDTH) s_x = JKP_MENU_WIDTH - 1;
                if (s_y >= JKP_MENU_HEIGHT) s_y = JKP_MENU_HEIGHT - 1;
            }
            if (!menu) break;
            s_pointer = s_dirty = true;
            message(WM_MOUSEMOVE, 0, s_y << 16 | s_x);
            if (event->kind == JKP_EV_MOUSE_BUTTON && event->code == 0) {
                if (event->down) remember_focus(menu);
                message(event->down ? WM_LBUTTONDOWN : WM_LBUTTONUP, 0, s_y << 16 | s_x);
            }
            break;
        case JKP_EV_WHEEL:
            if (menu && menu->focusedElement) key_down(menu, event->y > 0 ? K_UP : K_DOWN);
            break;
        default: break; // a gamepad: jkp_input.c makes keys of its buttons
    }
    return true;
}

int jkp_menu_turn(void) {
    if (!jkp_next_turn()) jkp_leave();
    jkp_pump();
    jkGuiMenu* menu = jkGuiRend_activeMenu;
    if (s_repeat_key && menu && !is_binding() && (int32_t)(jkp_time_ms() - s_repeat_at) >= 0) {
        s_repeat_at = jkp_time_ms() + 80;
        key_down(menu, s_repeat_key);
    }
    if (jkGuiRend_bNeedPaint && menu && !menu->lastClicked) jkGuiRend_Paint(menu);
    bool idle = !s_dirty;
    jkp_menu_present();
    if (idle) jkp_rest(15);
    return 0;
}

// --- Names that are there before the player types one ---

static void put_text(uint16_t* out, int size, const char* text) {
    int i = 0;
    for (; text[i] && i < size - 1; i++) out[i] = (uint8_t)text[i];
    out[i] = 0;
}

static const uint16_t* s_offered;
bool jkp_offered(const uint16_t* text) {
    bool offered = s_offered && text == s_offered;
    s_offered    = NULL;
    return offered;
}

void jkp_default_player(uint16_t* name, int size) {
    put_text(name, size, "Player");
    s_offered = name;
}

void jkp_last_player(uint16_t* name, int size) {
    char last[32] = "";
    if (name[0]) return;
    wuRegistry_GetStr("playerShortName", last, sizeof(last), "");
    put_text(name, size, last);
}

void jkp_player_chosen(const uint16_t* name) {
    char text[32];
    int  i = 0;
    for (; name[i] && i < 31; i++) text[i] = (char)name[i];
    text[i] = 0;
    if (i) wuRegistry_SaveStr("playerShortName", text);
}

void jkp_default_save(uint16_t* name, int size, int saves) {
    char text[24];
    s_offered = name;
    // The first number from there that no saved game has: some may have been deleted.
    for (int n = saves + 1, i = -1; i < saves; n++) {
        snprintf(text, sizeof(text), "Save %d", n);
        put_text(name, size, text);
        for (i = 0; i < saves && __wcscmp(jkGuiRend_GetString(&jkGuiSaveLoad_DarrayEntries, i), name); i++) {
        }
    }
}

// The status display writes an item's name when it is chosen, but the engine
// kept only 7 letters of it. The numbers are those of misc/items.dat.
const char* jkp_item_name(int type) {
    static const char* const names[] = {"Bacta tank", "IR goggles", "Field light", "Imperial key", "Wrench", "Data disk",
                                        "Red key", "Blue key", "Yellow key", "Blue wrench", "Yellow wrench", "Green key"};
    return type >= 40 && type < 52 ? names[type - 40] : sithInventory_g_aTypes[type].fpath;
}

// --- When something is wrong ---

static void narrow(char* out, size_t size, const uint16_t* text) {
    size_t i = 0;
    for (; text && text[i] && i < size - 1; i++) out[i] = text[i] < 128 ? (char)text[i] : '?';
    out[i] = 0;
}

// Before the menus work a message can only be the last thing.
void jkp_message_box(const uint16_t* text, const uint16_t* caption) {
    char line[256];
    narrow(line, sizeof(line), text);
    jkp_log("ERROR %s", line);
    if (jkp_config.level || !jkGuiRend_activeMenu && !jkGui_stdFonts[0]) jkp_fatal(line);
    jkGuiDialog_ErrorDialog((char16_t*)caption, (char16_t*)text);
}

void jkp_film_missing(const char* path) {
    char16_t    text[128];
    char        line[128];
    const char* name = strrchr(path, '\\');
    snprintf(line, sizeof(line), "This film is not on the SD card: resource/video/%s", name ? name + 1 : path);
    put_text(text, 128, line);
    jkGuiDialog_ErrorDialog(jkStrings_GetUniStringWithFallback("GUI_VIEWCUTSCENES"), text);
}

void jkp_engine_error(const char* text) {
    static char      line[400];
    static const char load[] = "ERR_CANNOT_LOAD_FILE ";
    if (!strncmp(text, load, sizeof(load) - 1))
        snprintf(line, sizeof(line), "The game cannot load this file:\n%s\n\nCopy the files of the game to the card again.", text + sizeof(load) - 1);
    else if (!strncmp(text, "ERR_OUT_OF_MEMORY", 17)) snprintf(line, sizeof(line), "The memory is full. The game cannot go on.");
    else snprintf(line, sizeof(line), "The game cannot go on:\n%s", text);
    jkp_fatal(line);
}

bool jkp_missing_data(const char* folder, bool mots, char* text, size_t size) {
    static const char* const jk[]   = {"resource/Res1hi.gob", "resource/Res2.gob", "episode/JK1.gob"};
    static const char* const goo[]  = {"resource/JKMRES.GOO", "resource/JKMsndLO.goo", "episode/JKM.goo"};
    const char* const*       files  = mots ? goo : jk;
    size_t                   at      = 0;
    struct stat              st;
    for (int i = 0; i < 3; i++) {
        char path[256];
        snprintf(path, sizeof(path), "%s/%s", folder, files[i]);
        if (stat(path, &st) == 0 && st.st_size > 0) continue;
        if (at == 0) at = snprintf(text, size, "Game data not found.\n\nThese files of %s are not on the SD card:\n", mots ? "Mysteries of the Sith" : "Jedi Knight");
        if (at < size) at += snprintf(text + at, size - at, "    %s\n", path);
    }
    if (at && at < size)
        snprintf(text + at, size - at, "\nCopy the folders \"resource\" and \"episode\" of an installed\ngame to the folder %s.", folder);
    return at != 0;
}

// --- Test script ---

bool jkp_screens_command(const char* command, const char* arg) {
    if (!strcmp(command, "console")) { // a cheat or command as in the game: kill, endlevel, red5
        char line[64];
        snprintf(line, sizeof(line), "%s", arg);
        if (!sithPlayer_g_pLocalPlayerThing) jkp_log("script: no game for %s", line);
        else if (!jkDev_TryCommand(line)) sithConsole_ExeCommand(line);
        return true;
    }
    if (strcmp(command, "state")) return false;
    char          name[64] = "";
    jkGuiMenu*    menu = jkGuiRend_menuNestDepth ? jkGuiRend_activeMenu : NULL;
    jkGuiElement* e    = menu ? focus_of(menu) : NULL;
    if (e && e->type == ELEMENT_TEXTBOX) narrow(name, sizeof(name), e->wstr);
    else text_of(e, name, sizeof(name));
    jkp_log("STATE %s: gui %d depth %d focus %d '%s' value %d level %s", arg, jkSmack_currentGuiState, jkGuiRend_menuNestDepth,
            e ? (int)(e - menu->paElements) : -1, name, e ? (int)e->selectedTextEntry : 0,
            sithWorld_g_pCurrentWorld ? sithWorld_g_pCurrentWorld->map_jkl_fname : "-");
    return true;
}
