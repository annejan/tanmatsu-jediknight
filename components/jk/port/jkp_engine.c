// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Starts the engine in a level, without menus or films, and runs it: with a
// test script, or until the machine side ends it. Counts where the time goes.
//
// A script has one command on each line. "at" is a picture's number.
//     at 30 down up       press a key (up down left right fire jump use run slideleft slideright)
//     at 60 up up         let it go
//     at 60 shot start    write the picture
//     at 90 look 45 0     turn the player's view to this yaw and pitch
//     at 90 raster 0      upstream's polygons (1: the port's)
//     at 100 quit
//     every 60            write the average times after each 60 pictures
//     set level 03katarn.jkl | set size 320x240 | set step 33 (ms of game time a picture)
#include "jkp_port.h"

#include "Engine/rdroid.h"
#include "Gui/jkGUITitle.h"
#include "Main/Main.h"
#include "Main/jkMain.h"
#include "Main/jkSmack.h"
#include "Raster/rdCache.h"
#include "Win95/Window.h"
#include "World/sithActor.h"
#include "World/sithThing.h"
#include "World/sithWorld.h"
#include "globals.h"
#include "jk.h"
#include "jkp_internal.h"

jkp_config_t   jkp_config;
int            jkp_autosave = 1;
int            jkp_raster = 1;
jkp_counters_t jkp_counters;

extern int jkGuiTitle_bSkipLoadingWait; // Gui/jkGUITitle.c

static uint32_t s_virtual_ms = 1000;

uint32_t jkp_time_ms(void) {
    return jkp_config.step_ms ? s_virtual_ms : (uint32_t)(jkp_clock_us() / 1000) + 1000;
}

void jkp_video_size(uint32_t* width, uint32_t* height) {
    *width  = jkp_config.width;
    *height = jkp_config.height;
}

// The engine's paths start in the folder with the game's data.
size_t jkp_path(char* out, size_t size, const char* path) {
    int n = (path[0] == '/') ? snprintf(out, size, "%s", path) : snprintf(out, size, "%s/%s", jkp_config.folder, path);
    if (n < 0 || (size_t)n >= size) n = (int)size - 1;
    for (int i = 0; i < n; i++)
        if (out[i] == '\\') out[i] = '/';
    return n;
}

bool jkp_is_loose(const char* path, const char* mode) {
    if (mode[0] != 'r') return true;
    static const char* const folders[] = {"player", "controls", "episode", "resource"};
    for (int i = 0; i < 4; i++) {
        size_t n = strlen(folders[i]);
        if (!strncasecmp(path, folders[i], n) && (path[n] == '/' || path[n] == '\\')) return true;
    }
    return false;
}

void jkp_error_dialog(const uint16_t* text) {
    char line[128];
    int  i = 0;
    for (; text && text[i] && i < 127; i++) line[i] = text[i] < 128 ? (char)text[i] : '?';
    line[i] = 0;
    if (jkp_config.script) jkp_fatal(line);
}

void jkp_opened(const char* name) {
    if (jkp_config.trace) jkp_log("OPEN %s", name);
}

// --- Time ---

static const char* const s_part_names[JKP_PARTS] = {"other", "game", "draw", "scene", "raster", "weapon", "hud", "present"};
static int64_t           s_part_us[JKP_PARTS], s_since;
static uint8_t           s_stack[16];
static int               s_depth;

static void account(void) {
    int64_t now = jkp_clock_us();
    s_part_us[s_stack[s_depth]] += now - s_since;
    s_since = now;
}
void jkp_perf_push(int part) {
    account();
    if (s_depth < 15) s_stack[++s_depth] = part;
}
void jkp_perf_pop(void) {
    account();
    if (s_depth) s_depth--;
}

static int s_from, s_worst_us;

static void report(int frame) {
    int n = frame - s_from;
    if (n <= 0) return;
    char    line[320];
    int64_t all = 0;
    for (int i = 0; i < JKP_PARTS; i++) all += s_part_us[i];
    int at = snprintf(line, sizeof(line), "TIME %d-%d all %d worst %d us:", s_from, frame - 1, (int)(all / n), s_worst_us);
    for (int i = 0; i < JKP_PARTS; i++)
        at += snprintf(line + at, sizeof(line) - at, " %s %d", s_part_names[i], (int)(s_part_us[i] / n));
    jkp_log("%s", line);
#ifdef JKP_COUNTERS
    jkp_log("COUNT %d-%d: faces %u spans %u tested %u written %u", s_from, frame - 1, (unsigned)(jkp_counters.faces / n),
            (unsigned)(jkp_counters.spans / n), (unsigned)(jkp_counters.tested / n), (unsigned)(jkp_counters.written / n));
#endif
    memset(s_part_us, 0, sizeof(s_part_us));
    memset(&jkp_counters, 0, sizeof(jkp_counters));
    s_worst_us = 0;
    s_from     = frame;
}

// --- Test script ---

static int key_number(const char* name) {
    static const struct {
        const char* name;
        uint8_t     code;
    } keys[] = {{"up", 0xC8}, {"down", 0xD0}, {"left", 0xCB}, {"right", 0xCD}, {"fire", 0x1D}, {"jump", 0x2D},
                {"use", 0x39}, {"run", 0x2A}, {"slideleft", 0x1E}, {"slideright", 0x20}, {"crouch", 0x2E}};
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
        if (!strcmp(keys[i].name, name)) return keys[i].code;
    jkp_log("script: no key %s", name);
    return 0;
}

static int s_every;

// "set" lines, before the engine starts.
static void script_settings(void) {
    static char level[64];
    for (const char* p = jkp_config.script; p && *p;) {
        char name[16], value[64];
        if (sscanf(p, "set %15s %63s", name, value) == 2) {
            if (!strcmp(name, "autosave")) jkp_autosave = atoi(value);
            if (!strcmp(name, "size")) sscanf(value, "%dx%d", &jkp_config.width, &jkp_config.height);
            if (!strcmp(name, "raster")) jkp_raster = atoi(value);
            if (!strcmp(name, "step")) jkp_config.step_ms = atoi(value);
            if (!strcmp(name, "level")) {
                snprintf(level, sizeof(level), "%s", value);
                jkp_config.level = level;
            }
        }
        jkp_tour_line(p);
        p = strchr(p, '\n');
        if (p) p++;
    }
}

// Before picture `frame`. False: the script ends here.
static bool script(int frame, bool after) {
    bool go_on = true;
    for (const char* p = jkp_config.script; p && *p;) {
        char        line[96];
        const char* end = strchr(p, '\n');
        size_t      n   = end ? (size_t)(end - p) : strlen(p);
        snprintf(line, sizeof(line), "%.*s", (int)(n < 95 ? n : 95), p);
        p += n + (end != NULL);
        int  at;
        char command[16] = "", arg[64] = "";
        if (sscanf(line, "every %d", &s_every) == 1) continue;
        if (sscanf(line, "at %d %15s %63[^\r]", &at, command, arg) < 2 || at != frame) continue;
        if (after) {
            if (!strcmp(command, "shot")) jkp_screenshot(arg);
        } else if (jkp_files_command(command, arg)) {
        } else if (!strcmp(command, "down")) jkp_keys[key_number(arg)] = 1;
        else if (!strcmp(command, "up")) jkp_keys[key_number(arg)] = 0;
        else if (!strcmp(command, "raster")) jkp_raster = atoi(arg);
        else if (!strcmp(command, "quit")) go_on = false;
        else if (!strcmp(command, "look")) {
            rdVector3  pyr   = {0};
            SithThing* thing = sithPlayer_g_pLocalPlayerThing;
            if (thing && sscanf(arg, "%f %f", &pyr.y, &pyr.x) >= 1) {
                rdVector3 pitch = {pyr.x, 0, 0};
                pyr.x           = 0;
                rdMatrix_BuildRotate34(&thing->orient, &pyr);
                sithActor_SetHeadPYR(thing, &pitch);
            }
        }
    }
    return go_on;
}

// --- Start and loop ---

int jkp_engine_run(const jkp_config_t* config) {
    static char command[160]; // the engine cuts it in pieces
    jkp_config = *config;
    script_settings();
    config = &jkp_config;
    snprintf(command, sizeof(command), "-autostart -sp -episode %s -map %s", config->episode, config->level);

    int64_t begin = jkp_clock_us();
    s_since       = begin;
    const char* missing = jkp_data_missing();
    if (missing) {
        static char text[160];
        snprintf(text, sizeof(text), "The game file %s is missing or empty.\n\nCopy it to the SD card, as\n%s/%s", missing, config->folder, missing);
        jkp_fatal(text);
    }
    jkp_files_start();
    OpenJKDF2_Globals_Reset();
    jkGuiTitle_bSkipLoadingWait    = 1;
    openjkdf2_bIsLowMemoryPlatform = 1;
    Window_xSize = config->width;
    Window_ySize = config->height;
    if (!Main_Startup(command)) jkp_fatal("Main_Startup failed");
    if (jkSmack_nextGuiState != JK_GAMEMODE_GAMEPLAY) jkp_fatal("the level did not start");
    jkp_log("START engine %d ms", (int)((jkp_clock_us() - begin) / 1000));
    jkp_file_report("start");

    sithInventory_g_bInitInventory = 1; // as the menu's "new game" does
    rdroid_bSoftwareRenderer       = 1;
    g_window_not_destroyed         = 1;
    Window_msg_main_handler(g_hWnd, WM_CREATE, 0, 0);
    Window_msg_main_handler(g_hWnd, WM_ACTIVATE, 2, 0);
    Window_msg_main_handler(g_hWnd, WM_ACTIVATEAPP, 1, 0);
    Window_msg_main_handler(g_hWnd, WM_SHOWWINDOW, 0, 0);

    for (int frame = 0; !g_should_exit; frame++) {
        if (!script(frame, false)) {
            report(frame);
            break;
        }
        int64_t before = jkp_clock_us();
        s_virtual_ms += jkp_config.step_ms;
        jkp_perf_push(JKP_GAME);
        jkMain_GuiAdvance();
        jkp_perf_pop();
        int took = (int)(jkp_clock_us() - before);
        if (frame == 0) {
            jkp_log("LEVEL %s in %d ms, state %d", config->level, took / 1000, jkSmack_currentGuiState);
            jkp_file_report("level");
            report(1);
        } else if (took > s_worst_us) s_worst_us = took;
        script(frame, true);
        jkp_settings_turn();
        if (!jkp_tour_turn(took)) break;
        if (s_every && frame && frame % s_every == 0) report(frame + 1);
    }
    jkp_settings_write();
    return 0;
}
