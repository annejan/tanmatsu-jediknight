// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Script commands for levels and saved games, and the tour: a line "tour" in
// the script visits all levels of the episode in one run. In each level it
// walks, looks around, shoots, saves, walks on, loads and compares. In some
// levels it also dies, or loads a saved game of another level. The log has
// the load time and the memory of each level; the last level is the first
// one again, and the difference is what was lost.
//
//     at 50 save name         player/<player>/name.jks
//     at 60 load name
//     at 70 level 03katarn.jkl
//     at 80 die               after this "fire" loads the last saved game
//     at 90 health 50
//     at 95 cvar hud_scale 3  a setting, and the player's files are written
//     tour                    all levels; "tour 3 5": the third to the fifth
//     tour shots              and a picture of each level
#include <stdlib.h>
#include <string.h>

#include "Dss/sithGamesave.h"
#include "Gameplay/sithPlayer.h"
#include "General/stdMath.h"
#include "Main/jkEpisode.h"
#include "Main/jkMain.h"
#include "Main/jkSmack.h"
#include "Main/sithCvar.h"
#include "World/jkPlayer.h"
#include "World/sithActor.h"
#include "World/sithThing.h"
#include "World/sithWorld.h"
#include "globals.h"
#include "jk.h"
#include "jkp_files.h"
#include "jkp_internal.h"
#include "jkp_port.h"

static void key(const char* name, bool down) { jkp_script_command(down ? "down" : "up", name, false); }

static bool        s_on, s_shots;
static int         s_first = 1, s_last = 999;
static int         s_level, s_time, s_problems, s_quiet, s_load_us;
static uint32_t    s_used_first, s_most;
static char        s_first_name[32];
static rdVector3   s_position;
static float       s_health;
static const char* s_loading; // what the engine loads now

static void save(const char* name) {
    char file[80];
    snprintf(file, sizeof(file), "%s.jks", name);
    // Between two levels there is no player: the engine would read from address 0.
    if (!sithPlayer_g_pLocalPlayerThing || !sithGamesave_Save(file, 1, 1, NULL)) jkp_log("SAVE %s was refused", file);
}

static void load(const char* name) {
    char file[80];
    snprintf(file, sizeof(file), "%s.jks", name);
    bool started = sithGamesave_Restore(file, 0, 1);
    jkp_log("LOAD %s %s", file, started ? "starts" : "was refused");
    if (started) s_loading = "saved game", s_load_us = 0;
    else if (s_on) s_problems++;
}

static void go_to(const char* level) {
    snprintf(jkMain_aLevelJklFname, 128, "%s", level);
    for (int i = 0; i < jkEpisode_mLoad.numSeq && jkEpisode_mLoad.paEntries; i++)
        if (!strcasecmp(jkEpisode_mLoad.paEntries[i].fileName, level)) jkEpisode_mLoad.currentEpisodeEntryIdx = i;
    jkSmack_gameMode     = 0;
    jkSmack_stopTick     = 1;
    jkSmack_nextGuiState = 5;
    s_loading            = "level";
    s_load_us            = 0;
}

static void look(float yaw) {
    rdVector3 turn = {0, yaw, 0};
    if (sithPlayer_g_pLocalPlayerThing) rdMatrix_BuildRotate34(&sithPlayer_g_pLocalPlayerThing->orient, &turn);
}

bool jkp_files_command(const char* command, const char* arg) {
    SithThing* player = sithPlayer_g_pLocalPlayerThing;
    if (!strcmp(command, "save")) save(arg);
    else if (!strcmp(command, "load")) load(arg);
    else if (!strcmp(command, "level")) go_to(arg);
    else if (!strcmp(command, "die")) {
        if (player) sithThing_DamageThing(player, player, 1000.0f, 0x40); // a fall
    } else if (!strcmp(command, "health")) {
        if (player) player->actorParams.health = jkp_atof(arg);
    } else if (!strcmp(command, "cvar")) {
        char name[48], value[32];
        if (sscanf(arg, "%47s %31s", name, value) == 2) sithCvar_SetFromString(name, value);
        jkPlayer_WriteConf(jkPlayer_playerShortName);
        jkp_log("CVAR %s", arg);
    } else return jkp_play_command(command, arg);
    return true;
}

void jkp_tour_line(const char* line) {
    if (strncmp(line, "tour", 4) || s_level) return;
    s_on    = true;
    s_shots = strstr(line, "shots") != NULL;
    sscanf(line, "tour %d %d", &s_first, &s_last);
}

// The number of levels, and the name of level `n`, counted from 1.
static int find_level(int n, const char** name) {
    int count = 0;
    for (int i = 0; i < jkEpisode_mLoad.numSeq && jkEpisode_mLoad.paEntries; i++)
        if (jkEpisode_mLoad.paEntries[i].type == 0 && ++count == n) *name = jkEpisode_mLoad.paEntries[i].fileName;
    return count;
}

static void report(const char* what, int took_us) {
    uint32_t used, peak;
    jkp_heap(&used, &peak);
    if (peak > s_most) s_most = peak;
    jkp_log("TOUR %d %s %s: %d ms, memory %u KB, most %u KB", s_level, jkMain_aLevelJklFname, what, took_us / 1000,
            (unsigned)(used >> 10), (unsigned)(peak >> 10));
    jkp_file_report("since the last report");
}

static void check(const char* what) {
    SithThing* p = sithPlayer_g_pLocalPlayerThing;
    if (!p) return;
    float x = p->position.x - s_position.x, y = p->position.y - s_position.y;
    float health = p->actorParams.health - s_health;
    // A few pictures were played since then: lifts and wind move the player a little.
    if (x * x + y * y > 0.25f || health * health > 100.0f) {
        jkp_log("TOUR PROBLEM %s: not where the game was saved, or not as healthy", what);
        s_problems++;
    }
}

// After each picture. False: the tour is over.
bool jkp_tour_turn(int took_us) {
    // Mysteries of the Sith shows a film after some levels are loaded: the longest turn was the load.
    if (s_loading && took_us > s_load_us) s_load_us = took_us;
    if (s_loading && jkSmack_currentGuiState == JK_GAMEMODE_GAMEPLAY && !jkSmack_stopTick && sithWorld_g_pCurrentWorld) {
        if (s_on) report(s_loading, s_load_us);
        else jkp_log("LOADED %s in %d ms", s_loading, s_load_us / 1000);
        if (s_on && !strcmp(s_loading, "level")) s_time = 0;
        s_loading = NULL;
    }
    if (!s_on) return true;
    if (jkSmack_currentGuiState == JK_GAMEMODE_MOTS_CUTSCENE && s_level) {
        static int s_film;
        if (++s_film % 10 == 0) jkp_script_command("tap", "esc", false);
        return true;
    }
    if (!s_level) {
        s_level           = s_first;
        const char* name  = NULL;
        find_level(s_level, &name);
        if (name) go_to(name);
        return true;
    }
    if (jkSmack_currentGuiState != JK_GAMEMODE_GAMEPLAY && ++s_quiet > 100) {
        jkp_log("TOUR PROBLEM %s: the game left the level, state %d", jkMain_aLevelJklFname, jkSmack_currentGuiState);
        s_problems++;
        s_time = 1000;
    }
    if (jkSmack_currentGuiState == JK_GAMEMODE_GAMEPLAY) s_quiet = 0;
    if (s_loading && s_time < 1000) return true;
    SithThing* player = sithPlayer_g_pLocalPlayerThing;
    int        t      = s_time++;
    if (t == 0 && !s_first_name[0]) {
        uint32_t peak;
        jkp_heap(&s_used_first, &peak);
        snprintf(s_first_name, sizeof(s_first_name), "%s", jkMain_aLevelJklFname);
    } else if (t == 0 && s_level > s_last) {
        uint32_t used, peak;
        jkp_heap(&used, &peak);
        jkp_log("TOUR END: %d problems, most memory %u KB, lost %d KB", s_problems, (unsigned)(s_most >> 10),
                (int)(used - s_used_first) / 1024);
        return false;
    }
    if (t == 5 || t == 60) key("up", true);
    if (t == 35 || t == 80) key("up", false);
    if (t >= 10 && t < 50 && t % 5 == 0) look(45);
    if (t == 38) key("fire", true);
    if (t == 45) key("fire", false);
    if (t == 46) key("use", true);
    if (t == 48) {
        key("use", false);
        if (s_shots) jkp_screenshot(jkMain_aLevelJklFname);
    }
    if (t == 50 && player) {
        s_position = player->position;
        s_health   = player->actorParams.health;
        save("tour"); // written in the next picture
    }
    if (t == 51 && s_level == s_first) save("tour0");
    if (t == 85) load("tour");
    if (t == 87) check("saved game");
    if (s_level % 3 == 2) {
        static uint32_t died;
        if (t == 90) {
            jkp_files_command("die", "");
            died = jkp_time_ms();
        }
        if (t == 95 && player && !(player->flags & SITH_TF_DEAD)) {
            jkp_log("TOUR PROBLEM the player lives on");
            s_problems++;
        }
        if (t == 200 && jkp_time_ms() - died < 3500) { // the engine takes no key for 3 s
            s_time = t;
            return true;
        }
        if (t == 200 || t == 202) key("fire", t == 200);
        if (t == 204) {
            if (player && (player->flags & SITH_TF_DEAD)) {
                jkp_log("TOUR PROBLEM still dead");
                s_problems++;
            }
            check("load after death");
        }
        if (t < 206) return true;
    }
    if (s_level % 6 == 4 && s_level > s_first) {
        if (t == 90) load("tour0");
        if (t == 95 && strcasecmp(sithWorld_g_pCurrentWorld->map_jkl_fname, s_first_name)) {
            jkp_log("TOUR PROBLEM the saved game of %s gave %s", s_first_name, sithWorld_g_pCurrentWorld->map_jkl_fname);
            s_problems++;
        }
        if (t < 100) return true;
    }
    if (t >= 89) {
        const char* name  = s_first_name;
        int         count = find_level(0, &name);
        if (s_last > count) s_last = count;
        if (++s_level <= s_last) find_level(s_level, &name);
        go_to(name);
    }
    return true;
}
