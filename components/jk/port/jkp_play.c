// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Script commands to play what is hard to reach by walking: every weapon,
// Force power, item and enemy of the two games, and lines in the log that
// show what they did. jkp_tour.c passes its unknown commands on to here.
//
//     at 50 give 140 1        an inventory bin gets this amount (items.dat has the numbers)
//     at 50 arm 140           takes a weapon, as its key does, when the player has it
//     at 50 power 39          chooses a Force power; the key f uses it
//     at 50 item 41           chooses an item; the key u uses it
//     at 50 spawn trooper 2   makes a thing, this far in front of the player; the one before it goes
//     at 60 target NAME       a line with the thing of the last "spawn"
//     at 50 near trooper 1    the player goes to the first thing of this template, and stands this far before it
//     at 50 swim              the player goes to the first room that is full of water
//     at 50 still 1           the enemies stand still (0: they move)
//     at 50 cog s1l3_cameraviewswitch.cog 1 0  the player does this (1: uses it, 14: touches it, 0: only a line; SITH_MESSAGE)
//                             to the first (0) surface or thing of the level's first cog with this script
//     at 50 cog s1l1_endlevel.cog 27 -1 2  the cog itself gets the message (27: user0) with this number; names in small letters
//     at 50 room 3 40         the player goes to the fourth (they count from 0) of 40 rooms, spread over the level
//     at 50 seen NAME         a line with the rooms in view; seen 0, seen 1: without and with the short way (jkp_seen.c)
//     at 50 say COG_61104     a message, from the game's own texts
//     at 60 bins NAME         a line with the bins that are not empty
//     at 60 view NAME         a line with the camera, the colours and the player's rooms and flags
//     at 60 count NAME trooper  a line with how many there are, how many live, and their health
#include <stdlib.h>
#include <string.h>

#include "Cog/sithCog.h"
#include "Devices/sithControl.h"
#include "Engine/sithCamera.h"
#include "Engine/sithCollision.h"
#include "Engine/sithPhysics.h"
#include "Gameplay/sithInventory.h"
#include "Gameplay/sithPlayer.h"
#include "General/stdHashtbl.h"
#include "General/stdPalEffects.h"
#include "General/stdStrTable.h"
#include "Main/jkDev.h"
#include "Primitives/rdMatrix.h"
#include "Primitives/rdVector.h"
#include "World/sithSector.h"
#include "World/sithTemplate.h"
#include "World/sithThing.h"
#include "World/sithWeapon.h"
#include "globals.h"
#include "jk.h"
#include "jkp_internal.h"
#include "jkp_port.h"

static SithThing* template_of(const char* name) {
    SithThing* found = sithTemplate_GetTemplate(name);
    if (!found) jkp_log("script: no template %s", name);
    return found;
}

static void put_player(SithThing* player, const rdVector3* position, SithSector* sector) {
    if (player->attach_flags) sithThing_DetachThing(player);
    player->position = *position;
    rdVector_Zero3(&player->physicsParams.vel);
    sithThing_SetSector(player, sector, 0);
    if (player->physicsParams.flags & SITH_PF_FLOORSTICK) sithPhysics_FindFloor(player, 1);
    sithCamera_Update(sithCamera_g_pCurCamera);
}

static int      s_target = -1;
static uint32_t s_target_is; // another thing can be in its place, or another level

static SithThing* target_there(void) {
    if (s_target < 0 || s_target > sithWorld_g_pCurrentWorld->numThings) return NULL;
    SithThing* thing = &sithWorld_g_pCurrentWorld->aThings[s_target];
    return thing->type && thing->signature == s_target_is ? thing : NULL;
}

static void spawn(SithThing* player, const char* name, float distance) {
    SithThing* kind = template_of(name);
    if (!kind) return;
    if (target_there()) sithThing_DestroyThing(target_there());
    rdVector3   place  = player->position;
    rdVector_ScaleAdd3Acc(&place, &player->orient.lvec, distance);
    SithSector* sector = sithCollision_FindSectorInRadius(player->sector, &player->position, &place, 0);
    SithThing*  made   = sector ? sithThing_CreateThingAtPos(kind, &place, &player->orient, sector, NULL) : NULL;
    s_target           = made ? (int)(made - sithWorld_g_pCurrentWorld->aThings) : -1;
    s_target_is        = made ? made->signature : 0;
    jkp_log("SPAWN %s: %s", name, made ? "made" : "no room");
}

static void target(SithThing* player, const char* label) {
    SithThing* t = target_there();
    if (!t) jkp_log("TARGET %s: type 0 health 0.0 dead 1 gone", label);
    else
        jkp_log("TARGET %s: type %d health %.1f dead %d away %.2f thing %x actor %x ai %x", label, (int)t->type,
                t->type == SITH_THING_ACTOR ? t->actorParams.health : 0.0f, (t->flags & SITH_TF_DEAD) != 0, rdVector_Dist3(&t->position, &player->position),
                (unsigned)t->flags, t->type == SITH_THING_ACTOR ? (unsigned)t->actorParams.flags : 0, t->actor ? (unsigned)t->actor->flags : 0);
}

static void go_near(SithThing* player, const char* name, float distance) {
    SithThing* kind = template_of(name);
    for (int i = 0; kind && i <= sithWorld_g_pCurrentWorld->numThings; i++) {
        SithThing* thing = &sithWorld_g_pCurrentWorld->aThings[i];
        if (!thing->type || thing->pTemplate != kind || !thing->sector || thing == player) continue;
        // On that side of it that has the most room, and the player looks at it.
        for (int turn = 0; turn < 8; turn++) {
            rdVector3 to = {0, turn * 45.0f, 0}, place = thing->position;
            rdMatrix34 look;
            rdMatrix_BuildRotate34(&look, &to);
            rdVector_ScaleAdd3Acc(&place, &look.lvec, -distance);
            place.z += 0.08f; // a thing on the floor can be lower than the player is high
            SithSector* sector = sithCollision_FindSectorInRadius(thing->sector, &thing->position, &place, 0.05f);
            if (!sector || !sithSector_FindSectorAtPos(sithWorld_g_pCurrentWorld, &place)) continue;
            put_player(player, &place, sector);
            rdMatrix_BuildRotate34(&player->orient, &to);
            jkp_log("NEAR %s: thing %d", name, i);
            return;
        }
    }
    jkp_log("NEAR %s: none", name);
}

static void swim(SithThing* player) {
    SithWorld* world = sithWorld_g_pCurrentWorld;
    for (int i = 0; i < world->numSectors; i++) {
        SithSector* sector = &world->aSectors[i];
        rdVector3   middle = sector->center;
        if (!(sector->flags & SITH_SECTOR_UNDERWATER) || sithSector_FindSectorAtPos(world, &middle) != sector) continue;
        put_player(player, &middle, sector);
        jkp_log("SWIM: sector %d of %d", i, world->numSectors);
        return;
    }
    jkp_log("SWIM: no water in this level");
}

// The rooms that a player fits in, spread over the level: to look for the slowest places.
static void room(SithThing* player, int number, int of) {
    SithWorld* world = sithWorld_g_pCurrentWorld;
    int        fit   = 0;
    for (int pass = 0; pass < 2; pass++) {
        int seen = 0;
        for (int i = 0; i < world->numSectors; i++) {
            SithSector* sector = &world->aSectors[i];
            rdVector3   middle = sector->center;
            if (sector->radius < 0.3f || sithSector_FindSectorAtPos(world, &middle) != sector) continue;
            if (pass && seen == (int)((long long)fit * number / (of > 0 ? of : 1))) {
                put_player(player, &middle, sector);
                jkp_log("ROOM %d: sector %d, %d of %d", number, i, seen, fit);
                return;
            }
            seen++;
        }
        fit = seen;
    }
}

static void bins(SithThing* player, const char* label) {
    char line[900];
    int  at = 0;
    for (int i = 0; i < SITHBIN_NUMBINS && at < (int)sizeof(line) - 24; i++) {
        float amount = sithInventory_GetInventory(player, i);
        if (amount) at += snprintf(line + at, sizeof(line) - at, " %d=%.4g%s", i, amount, sithInventory_IsInventoryActivated(player, i) ? "+" : "");
    }
    jkp_log("BINS %s:%s", label, at ? line : " none");
}

static void view(SithThing* player, const char* label) {
    const stdPalEffect* e = &stdPalEffects_state.effect;
    const SithCamera*   c = sithCamera_g_pCurCamera;
    jkp_log("VIEW %s: camera %d focus %d fov %.2f filter %d,%d,%d tint %.2f,%.2f,%.2f add %d,%d,%d fade %.2f sector %x thing %x actor %x "
            "physics %x speed %.3f things %d",
            label, c->type, c->pPrimaryFocusThing ? c->pPrimaryFocusThing->type : -1, c->rdCamera.fov, (int)e->filter.x, (int)e->filter.y, (int)e->filter.z,
            e->tint.x, e->tint.y, e->tint.z, (int)e->add.x, (int)e->add.y, (int)e->add.z, e->fade, player->sector ? (unsigned)player->sector->flags : 0,
            (unsigned)player->flags, (unsigned)player->actorParams.flags, (unsigned)player->physicsParams.flags,
            rdVector_Len3(&player->physicsParams.vel), sithWorld_g_pCurrentWorld->numThings);
}

static void count(const char* label, const char* name) {
    SithThing* kind   = template_of(name);
    int        all    = 0, alive = 0;
    float      health = 0;
    SithThing* first  = NULL;
    for (int i = 0; kind && i <= sithWorld_g_pCurrentWorld->numThings; i++) {
        SithThing* thing = &sithWorld_g_pCurrentWorld->aThings[i];
        if (!thing->type || thing->pTemplate != kind) continue;
        if (!all) first = thing;
        all++;
        if (thing->type != SITH_THING_ACTOR || (thing->flags & SITH_TF_DEAD)) continue;
        alive++;
        health += thing->actorParams.health;
    }
    jkp_log("COUNT %s: %s all %d alive %d health %.1f", label, name, all, alive, health);
    if (first)
        jkp_log("FIRST %s: thing %d pos %.3f %.3f %.3f look %.2f %.2f %.2f flags %x attach %x to %d light %.2f move %d", label, (int)first->idx,
                first->position.x, first->position.y, first->position.z, first->orient.lvec.x, first->orient.lvec.y, first->orient.lvec.z, (unsigned)first->flags,
                (unsigned)first->attach_flags, (first->attach_flags & SITH_ATTACH_THING) ? (int)first->attachedThing->idx : -1,
                first->light, (int)first->moveType);
}

static void act(SithThing* player, const char* name, int message, int skip, float number) {
    const SithCogScript* script = stdHashtbl_Find(sithCog_g_pHashtable, name);
    SithWorld*           world  = sithWorld_g_pCurrentWorld;
    sithCog*             cog    = NULL;
    for (int i = 0; i < world->numCogs && !cog; i++)
        if (script && world->aCogs[i].pScript == script) cog = &world->aCogs[i];
    if (cog && skip < 0) {
        jkp_log("COG %s: message %d with %g", name, message, number);
        sithCog_SendMessageEx(cog, message, SENDERTYPE_THING, player->idx, SENDERTYPE_THING, player->idx, 0, number, 0, 0, 0);
        return;
    }
    for (int i = 0; cog && i < sithCog_numSurfaceLinks; i++) {
        if (sithCog_aSurfaceLinks[i].cog != cog || skip-- > 0) continue;
        jkp_log("COG %s: message %d from surface %d", name, message, (int)(sithCog_aSurfaceLinks[i].surface - world->surfaces));
        if (message) sithCog_SurfaceSendMessage(sithCog_aSurfaceLinks[i].surface, player, message);
        return;
    }
    for (int i = 0; cog && i < sithCog_numThingLinks; i++) {
        SithThing* thing = sithCog_aThingLinks[i].thing;
        if (sithCog_aThingLinks[i].cog != cog || !thing || skip-- > 0) continue;
        jkp_log("COG %s: message %d from thing %d pos %.3f %.3f %.3f frame %d to %d", name, message, (int)thing->idx, thing->position.x,
                thing->position.y, thing->position.z, (int)thing->curframe, (int)thing->goalframe);
        if (message) sithCog_ThingSendMessage(thing, player, message);
        return;
    }
    jkp_log("COG %s: %s", name, cog ? "nothing to use" : "not in this level");
}

static void say(const char* name) {
    const char16_t* text = stdStrTable_GetValue(&jkCog_strings, name);
    if (text) jkDev_PrintUniString(text);
    else jkp_log("script: no text %s", name);
}

bool jkp_play_command(const char* command, const char* arg) {
    static const char* const names[] = {"give", "arm", "power", "item", "spawn", "near", "swim", "bins", "view", "count", "still", "target", "say", "cog", "room", "seen"};
    size_t                   n       = 0;
    while (n < sizeof(names) / sizeof(names[0]) && strcmp(command, names[n])) n++;
    if (n == sizeof(names) / sizeof(names[0])) return false;
    SithThing* player = sithPlayer_g_pLocalPlayerThing;
    if (!player || !player->actorParams.pPlayer || !sithWorld_g_pCurrentWorld) {
        jkp_log("script: no game for %s", command);
        return true;
    }
    char  first[40] = "", second[40] = "";
    int   link = 0, number = 0;
    sscanf(arg, "%39s %39s %d %d", first, second, &link, &number);
    const int   bin   = atoi(first);
    const float value = second[0] ? jkp_atof(second) : 1.0f;
    if (n < 4 && (bin < 0 || bin >= SITHBIN_NUMBINS)) return true;
    switch (n) {
    case 0:
        sithInventory_SetInventory(player, bin, value);
        if (value > 0) sithInventory_SetInventoryAvailable(player, bin, 1); // as the cogs of the things to find do
        break;
    case 1: sithWeapon_SelectWeapon(player, bin, 0); break;
    case 2: sithInventory_SetCurPower(player, bin); break;
    case 3: sithInventory_SetCurrentItem(player, bin); break;
    case 4: spawn(player, first, value); break;
    case 5: go_near(player, first, value); break;
    case 6: swim(player); break;
    case 7: bins(player, first); break;
    case 8: view(player, first); break;
    case 9: count(first, second); break;
    case 15:
        if (first[1] || (first[0] != '0' && first[0] != '1')) jkp_seen_report(first);
        else jkp_seen_on = bin;
        break;
    case 14: room(player, bin, value); break;
    case 13: act(player, first, second[0] ? atoi(second) : SITH_MESSAGE_ACTIVATE, link, number); break;
    case 12: say(first); break;
    case 11: target(player, first); break;
    case 10: g_debugmodeFlags = bin ? g_debugmodeFlags | DEBUGFLAG_NO_AI : g_debugmodeFlags & ~DEBUGFLAG_NO_AI; break;
    }
    return true;
}
