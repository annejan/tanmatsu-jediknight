// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The test script's hands on keyboard, mouse and controller, and its eyes on
// the player. The commands become the events that the badge's devices send.
//
//     at 30 down up         press a key and hold it; see s_names
//     at 60 up up           let it go
//     at 60 tap esc         both at once, shorter than a picture
//     at 60 hit esc         down now, up at the next picture
//     at 60 text wamprat    characters, as the keys that make them
//     at 60 char wamprat    characters without keys
//     at 60 mouse -40 10    the mouse moves: right and down
//     at 60 wheel 1         up (or down: -1)
//     at 60 axis lx -32000  a stick of the controller: lx ly rx ry
//     at 60 hurt 200        the player loses this much health
//     at 60 player name     after the picture: a line with where the player is and what he has
//     at 60 leave           as the badge's power button
//     at 60 binds           a line for each control
//
// down, up, tap and hit also take mouse1..3 and pada, padlt and so on.
#include "jkp_port.h"

#include "Devices/sithControl.h"
#include "Gameplay/sithInventory.h"
#include "Gameplay/sithPlayer.h"
#include "Main/jkSmack.h"
#include "Main/jkMain.h"
#include "Primitives/rdMatrix.h"
#include "World/sithActor.h"
#include "globals.h"
#include "jk.h"

static const struct {
    char    name[12];
    uint8_t kind, code;
} s_names[] = {
    {"up", JKP_EV_KEY, DIK_UP}, {"down", JKP_EV_KEY, DIK_DOWN}, {"left", JKP_EV_KEY, DIK_LEFT}, {"right", JKP_EV_KEY, DIK_RIGHT},
    {"fire", JKP_EV_KEY, JKP_KEY_SPACE_LEFT}, {"jump", JKP_EV_KEY, DIK_SPACE}, {"fire2", JKP_EV_KEY, JKP_KEY_SPACE_RIGHT},
    {"use", JKP_EV_KEY, DIK_RETURN}, {"run", JKP_EV_KEY, DIK_LSHIFT}, {"crouch", JKP_EV_KEY, DIK_LCONTROL},
    {"slideleft", JKP_EV_KEY, DIK_A}, {"slideright", JKP_EV_KEY, DIK_D},
    {"esc", JKP_EV_KEY, DIK_ESCAPE}, {"enter", JKP_EV_KEY, DIK_RETURN}, {"space", JKP_EV_KEY, DIK_SPACE},
    {"spacel", JKP_EV_KEY, JKP_KEY_SPACE_LEFT}, {"spacer", JKP_EV_KEY, JKP_KEY_SPACE_RIGHT},
    {"tab", JKP_EV_KEY, DIK_TAB}, {"back", JKP_EV_KEY, DIK_BACK}, {"shift", JKP_EV_KEY, DIK_LSHIFT},
    {"ctrl", JKP_EV_KEY, DIK_LCONTROL}, {"rctrl", JKP_EV_KEY, DIK_RCONTROL}, {"alt", JKP_EV_KEY, DIK_LMENU},
    {"pgup", JKP_EV_KEY, DIK_PRIOR}, {"pgdn", JKP_EV_KEY, DIK_NEXT}, {"home", JKP_EV_KEY, DIK_HOME}, {"end", JKP_EV_KEY, DIK_END},
    {"minus", JKP_EV_KEY, DIK_MINUS}, {"equals", JKP_EV_KEY, DIK_EQUALS}, {"lshift", JKP_EV_KEY, DIK_LSHIFT},
    {"comma", JKP_EV_KEY, DIK_COMMA}, {"period", JKP_EV_KEY, DIK_PERIOD}, {"slash", JKP_EV_KEY, DIK_SLASH},
    {"backslash", JKP_EV_KEY, DIK_BACKSLASH}, {"insert", JKP_EV_KEY, DIK_INSERT}, {"delete", JKP_EV_KEY, DIK_DELETE},
    {"f1", JKP_EV_KEY, DIK_F1}, {"f2", JKP_EV_KEY, DIK_F2}, {"f3", JKP_EV_KEY, DIK_F3}, {"f4", JKP_EV_KEY, DIK_F4},
    {"f5", JKP_EV_KEY, DIK_F5}, {"f6", JKP_EV_KEY, DIK_F6}, {"f7", JKP_EV_KEY, DIK_F7}, {"f8", JKP_EV_KEY, DIK_F8},
    {"f9", JKP_EV_KEY, DIK_F9}, {"f10", JKP_EV_KEY, DIK_F10}, {"f11", JKP_EV_KEY, DIK_F11}, {"f12", JKP_EV_KEY, DIK_F12},
    {"mouse1", JKP_EV_MOUSE_BUTTON, 0}, {"mouse2", JKP_EV_MOUSE_BUTTON, 1}, {"mouse3", JKP_EV_MOUSE_BUTTON, 2},
    {"pada", JKP_EV_PAD_BUTTON, JKP_PAD_A}, {"padb", JKP_EV_PAD_BUTTON, JKP_PAD_B}, {"padx", JKP_EV_PAD_BUTTON, JKP_PAD_X},
    {"pady", JKP_EV_PAD_BUTTON, JKP_PAD_Y}, {"padback", JKP_EV_PAD_BUTTON, JKP_PAD_BACK},
    {"padstart", JKP_EV_PAD_BUTTON, JKP_PAD_START}, {"padl3", JKP_EV_PAD_BUTTON, JKP_PAD_L3},
    {"padr3", JKP_EV_PAD_BUTTON, JKP_PAD_R3}, {"padlb", JKP_EV_PAD_BUTTON, JKP_PAD_LB}, {"padrb", JKP_EV_PAD_BUTTON, JKP_PAD_RB},
    {"padup", JKP_EV_PAD_BUTTON, JKP_PAD_UP}, {"paddown", JKP_EV_PAD_BUTTON, JKP_PAD_DOWN},
    {"padleft", JKP_EV_PAD_BUTTON, JKP_PAD_LEFT}, {"padright", JKP_EV_PAD_BUTTON, JKP_PAD_RIGHT},
    {"padlt", JKP_EV_PAD_BUTTON, JKP_PAD_LT}, {"padrt", JKP_EV_PAD_BUTTON, JKP_PAD_RT},
};

// --- The events ---

static jkp_event_t s_queue[128], s_next[16]; // s_next: for the next picture
static unsigned    s_put, s_got, s_next_count;

static void put(jkp_event_t e) {
    if (s_put - s_got < 128) s_queue[s_put++ % 128] = e;
    else jkp_log("script: too many events");
}
static void put_key(int key, bool down) { put((jkp_event_t){.kind = JKP_EV_KEY, .code = key, .down = down}); }

bool jkp_script_event(jkp_event_t* out) {
    if (s_got == s_put) return false;
    *out = s_queue[s_got++ % 128];
    return true;
}

// US keyboard. As jkp_input.c, which makes the character again.
static bool key_of_char(char c, int* key, bool* shift) {
    static const char plain[]   = "1234567890-=\b\tqwertyuiop[]\r\1asdfghjkl;'`\1\\zxcvbnm,./";
    static const char shifted[] = "!@#$%^&*()_+\b\tQWERTYUIOP{}\r\1ASDFGHJKL:\"~\1|ZXCVBNM<>?";
    const char* p = strchr(plain, c);
    *shift        = false;
    *key          = DIK_SPACE;
    if (c == ' ') return true;
    if (!p) {
        *shift = true;
        p      = strchr(shifted, c);
        if (!p) return false;
        *key = p - shifted + 2;
        return true;
    }
    *key = p - plain + 2;
    return true;
}

static void text(const char* p) {
    for (; *p; p++) {
        int  key;
        bool shift;
        if (!key_of_char(*p, &key, &shift)) continue;
        if (shift) put_key(DIK_LSHIFT, true);
        put_key(key, true);
        put_key(key, false);
        if (shift) put_key(DIK_LSHIFT, false);
    }
}

static bool named(const char* name, jkp_event_t* e) {
    for (size_t i = 0; i < sizeof(s_names) / sizeof(s_names[0]); i++) {
        if (strcmp(s_names[i].name, name)) continue;
        *e = (jkp_event_t){.kind = s_names[i].kind, .code = s_names[i].code};
        return true;
    }
    int  key;
    bool shift;
    if (name[0] && !name[1] && key_of_char(name[0], &key, &shift)) {
        *e = (jkp_event_t){.kind = JKP_EV_KEY, .code = key};
        return true;
    }
    jkp_log("script: no key %s", name);
    return false;
}

// --- The state ---

static const char* weapon_name(int bin) { return bin >= 0 && bin < SITHBIN_NUMBINS ? sithInventory_g_aTypes[bin].fpath : "-"; }

static void player(const char* label) {
    SithThing* p        = sithPlayer_g_pLocalPlayerThing;
    if (!p || !p->actorParams.pPlayer) {
        jkp_log("PLAYER %s: gui %d, no player", label, jkSmack_currentGuiState);
        return;
    }
    rdVector3 pyr;
    rdMatrix_ExtractAngles34(&p->orient, &pyr);
    jkp_log("PLAYER %s: gui %d %s pos %.3f %.3f %.3f yaw %.1f pitch %.1f health %.0f weapon %d %s energy %.1f power %d %s item %d %s "
            "mana %.0f crouch %d map %d camera %d dead %d",
            label, jkSmack_currentGuiState, jkp_in_game() ? "play" : "menu", p->position.x, p->position.y, p->position.z, pyr.y, p->actorParams.headPYR.x,
            p->actorParams.health, sithInventory_GetCurrentWeapon(p), weapon_name(sithInventory_GetCurrentWeapon(p)),
            sithPlayer_GetInvItemAmount(SITHBIN_ENERGY), sithInventory_GetCurPower(p), weapon_name(sithInventory_GetCurPower(p)),
            sithInventory_GetCurrentItem(p), weapon_name(sithInventory_GetCurrentItem(p)), sithPlayer_GetInvItemAmount(SITHBIN_FORCEMANA),
            (p->physicsParams.flags & SITH_PF_CROUCHING) != 0, sithOverlayMap_bMapVisible, sithCamera_g_pCurCamera ? sithCamera_g_pCurCamera->type : -1,
            (p->flags & SITH_TF_DEAD) != 0);
}

static void binds(void) {
    for (int f = 0; f < INPUT_FUNC_MAX; f++) {
        const stdControlKeyInfo* info = &sithControl_aInputFuncToKeyinfo[f];
        char                     line[200];
        int                      at = 0;
        for (uint32_t i = 0; i < info->numEntries; i++)
            at += snprintf(line + at, sizeof(line) - at, " %s%d/%x/%.2f", info->aEntries[i].flags & 1 ? "axis" : "", (int)info->aEntries[i].dxKeyNum,
                           (unsigned)info->aEntries[i].flags, info->aEntries[i].binaryAxisVal);
        if (at) jkp_log("BIND %d%s", f, line);
    }
}

// --- The commands ---

bool jkp_script_command(const char* command, const char* arg, bool after) {
    jkp_event_t e;
    int         x = 0, y = 0;
    if (after) {
        if (!strcmp(command, "player")) player(arg);
        else if (!strcmp(command, "binds")) binds();
        else return false;
        return true;
    }
    const bool hit = !strcmp(command, "hit"), tap = !strcmp(command, "tap"), up = !strcmp(command, "up");
    if (hit || tap || up || !strcmp(command, "down")) {
        if (!named(arg, &e)) return true;
        e.down = !up;
        put(e);
        e.down = false;
        if (tap) put(e);
        if (hit && s_next_count < 16) s_next[s_next_count++] = e;
    } else if (!strcmp(command, "text")) text(arg);
    else if (!strcmp(command, "char"))
        for (; *arg; arg++) put((jkp_event_t){.kind = JKP_EV_CHAR, .down = true, .code = (uint8_t)*arg});
    else if (!strcmp(command, "mouse") && sscanf(arg, "%d %d", &x, &y) == 2) put((jkp_event_t){.kind = JKP_EV_MOUSE_MOVE, .x = x, .y = y});
    else if (!strcmp(command, "wheel")) put((jkp_event_t){.kind = JKP_EV_WHEEL, .y = atoi(arg)});
    else if (!strcmp(command, "axis") && arg[0] && arg[1]) {
        put((jkp_event_t){.kind = JKP_EV_PAD_AXIS, .code = (arg[0] == 'r' ? JKP_PAD_RX : JKP_PAD_LX) + (arg[1] == 'y'), .x = atoi(arg + 2)});
    } else if (!strcmp(command, "hurt")) {
        SithThing* p = sithPlayer_g_pLocalPlayerThing;
        if (p) sithActor_DamageActor(p, p, atoi(arg), 1);
    } else if (!strcmp(command, "leave")) jkp_input_quit();
    else return !strcmp(command, "player") || !strcmp(command, "binds");
    return true;
}

// Before the commands of a new picture: what "hit" left over.
void jkp_script_turn(void) {
    for (unsigned i = 0; i < s_next_count; i++) put(s_next[i]);
    s_next_count = 0;
}
