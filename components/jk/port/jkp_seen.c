// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// What the player sees, found without going the same way again and again.
//
// The engine walks from room to room through the openings in view, and enters
// a room again for every way that leads there. In halls that are cut into
// many rooms (the last level of Mysteries of the Sith) that are ten thousands
// of ways for a hundred rooms: five times the work of all the rest of the picture.
//
// A walk leaves two things behind: the rooms in the order of the first visit,
// and which ones were entered twice (these are drawn without the frame of the
// opening). So the third walk from a room changes nothing, if the first two
// looked through frames at least as big and were not stopped by a room that
// was still being walked then, and is not now. Only such walks are left out:
// the picture is the same, and so is its order.
#include <string.h>

#include "Engine/sithCamera.h"
#include "Main/Main.h"
#include "Primitives/rdMath.h"
#include "globals.h"
#include "jk.h"
#include "jkp_audio.h"
#include "jkp_internal.h"
#include "jkp_port.h"

#define DEEP 512 // rooms on one way
#ifndef KEEP
#define KEEP 4   // walks from each room that are remembered
#endif

typedef struct {
    flex_t left, right, top, bottom;
    int    stop, stop_walk; // the deepest room on the way there that stopped it: its place and walk; -1: none
} walk_t;

typedef struct {
    int    tick, depth, walks;
    walk_t walk[KEEP];
} room_t;

int jkp_seen_on = -1;
int jkp_seen_left_out;

static room_t* s_rooms;
static int     s_size, s_walks;
static int*    s_way;  // the walk at each place of the way
static int*    s_stop; // the deepest that stopped it so far
static int     s_tick;
static int     s_deepest; // since the last report
static bool    s_too_deep;
static SithSector* s_first;

static inline bool on(void) {
    return jkp_seen_on < 0 ? Main_bMotsCompat : jkp_seen_on;
}

static room_t* room_of(const SithSector* sector) {
    return &s_rooms[sector - s_first];
}

static void stopped(int depth, int by) {
    if (by < depth && by > s_stop[depth]) s_stop[depth] = by;
}

// The room that stopped this walk is not on the way now: a new walk could go on there.
static bool gone(const walk_t* w, int depth) {
    return w->stop >= 0 && (w->stop >= depth || s_way[w->stop] != w->stop_walk);
}

static flex_t area(const walk_t* w) {
    return (w->right - w->left) * (w->top - w->bottom);
}

// At the start of a walk: true if it would change nothing.
bool jkp_seen_known(SithSector* sector, const rdClipFrustum* frame, int depth) {
    if (depth > s_deepest) s_deepest = depth;
    if (!on()) return false;
    if (depth >= DEEP) s_too_deep = true; // from here on nothing is written down
    const SithWorld* world = sithWorld_g_pCurrentWorld;
    if (!depth) {
        s_too_deep = false;
        if (sithRender_lastRenderTick <= s_tick && s_rooms) memset(s_rooms, 0, s_size * sizeof(room_t)); // another level: counts from 1 again
        s_tick = sithRender_lastRenderTick;
        if (world->numSectors > s_size) {
            jkp_big_free(s_rooms);
            s_rooms = jkp_big_alloc(world->numSectors * sizeof(room_t) + 2 * DEEP * sizeof(int));
            s_size  = s_rooms ? world->numSectors : 0;
            s_way   = (int*)(s_rooms + s_size);
            s_stop  = s_way + DEEP;
        }
        s_first = world->aSectors;
        s_walks = 0;
        jkp_seen_left_out = 0;
    }
    if (!s_rooms || s_too_deep) return false;
    room_t* room = room_of(sector);
    if (room->tick != sithRender_lastRenderTick) {
        room->tick  = sithRender_lastRenderTick;
        room->walks = 0;
    }
    int as_big = 0, by = -1;
    for (int i = 0; i < room->walks && as_big < 2; i++) {
        const walk_t* w = &room->walk[i];
        if (w->left > frame->farLeft || w->right < frame->right || w->top < frame->farTop || w->bottom > frame->bottom || gone(w, depth)) continue;
        as_big++;
        if (w->stop > by) by = w->stop;
    }
    if (as_big == 2) {
        if (depth) stopped(depth - 1, by);
        jkp_seen_left_out++;
        return true;
    }
    room->depth   = depth;
    s_way[depth]  = ++s_walks;
    s_stop[depth] = -1;
    return false;
}

// The walk did not go on, because this room is on the way already.
void jkp_seen_stopped(const SithSurfaceAdjoin* opening, int depth) {
    if (!on() || s_too_deep || !s_rooms) return;
    const sithSurfaceInfo* info = &opening->surface->surfaceInfo;
    const rdVector3*       at   = &sithWorld_g_pCurrentWorld->aVertices[*info->face.vertexPosIdx];
    // Seen from behind it would have stopped anyway.
    if (rdMath_DistancePointToPlane(&sithCamera_g_pCurCamera->lookPos, &info->face.normal, at) < 0) return;
    stopped(depth, room_of(opening->sector)->depth);
}

void jkp_seen_done(SithSector* sector, const rdClipFrustum* frame, int depth) {
    if (!on() || s_too_deep || !s_rooms) return;
    const int stop = s_stop[depth];
    if (depth) stopped(depth - 1, stop);
    room_t* room = room_of(sector);
    walk_t  now  = {frame->farLeft, frame->right, frame->farTop, frame->bottom, stop, stop < 0 ? 0 : s_way[stop]};
    if (room->walks < KEEP) {
        room->walk[room->walks++] = now;
        return;
    }
    // In the place of one that is of no use any more, or of the smallest.
    walk_t* least = &now;
    for (int i = 0; i < KEEP; i++) {
        walk_t* w = &room->walk[i];
        if (gone(w, depth)) {
            least = w;
            break;
        }
        if (area(w) < area(least)) least = w;
    }
    *least = now;
}

// For the script: a line that is the same with and without this, but for the last three numbers.
extern int sithRender_adjoinSafeguard;
void jkp_seen_report(const char* label) {
    uint32_t sum = 2166136261u;
    int      all = 0;
    for (int i = 0; i < sithRender_g_numVisibleSectors; i++) {
        const SithSector* sector = sithRender_aVisibleSectors[i];
        const bool        whole  = sector->pClipFrustum == rdCamera_g_pCurCamera->pClipFrustum;
        all += whole;
        sum = (sum ^ (uint32_t)(2 * (sector - sithWorld_g_pCurrentWorld->aSectors) + whole)) * 16777619u;
    }
    jkp_log("SEEN %s: rooms %d without a frame %d sum %08x openings %d left out %d deepest %d", label, (int)sithRender_g_numVisibleSectors, all, (unsigned)sum,
            sithRender_adjoinSafeguard, on() ? jkp_seen_left_out : 0, s_deepest);
    s_deepest = 0;
}
