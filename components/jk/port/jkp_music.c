// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The music (stdMci): the CD's tracks as Ogg Vorbis files. The worker opens,
// reads and decodes them, a second and a half ahead, so neither the game nor
// a card that is busy with a level is heard. Without the files: silence.
//
// The decoder is stb_vorbis, with its file functions pointed at a reader that
// takes 64 KB at a time from the card.
#include <assert.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "jkp_audio.h"
#include "jkp_port.h"

// --- The file, for the decoder ---

#define READ (64 * 1024)

typedef struct {
    int      file;
    int      size, start, in; // of the file; the place of the buffer in it, and the bytes there
    int      at;              // in the file
    uint8_t* buffer;
} reader_t;
static reader_t s_reader = {.file = -1};

static bool fill(reader_t* r) {
    if (r->at >= r->size) return false;
    r->start = r->at & ~(READ - 1);
    r->in    = 0;
    if (lseek(r->file, r->start, SEEK_SET) < 0) return false;
    const int got = read(r->file, r->buffer, READ);
    if (got > 0) r->in = got;
    return r->at < r->start + r->in;
}
static inline int reader_get(reader_t* r) {
    if ((unsigned)(r->at - r->start) >= (unsigned)r->in && !fill(r)) return -1;
    return r->buffer[r->at++ - r->start];
}
static size_t reader_read(void* to, size_t size, size_t count, reader_t* r) {
    size_t left = size * count, done = 0;
    while (left) {
        if ((unsigned)(r->at - r->start) >= (unsigned)r->in && !fill(r)) break;
        size_t now = r->start + r->in - r->at;
        if (now > left) now = left;
        memcpy((uint8_t*)to + done, r->buffer + r->at - r->start, now);
        r->at += now;
        done += now;
        left -= now;
    }
    return done / size;
}
static int reader_seek(reader_t* r, long to, int from) {
    r->at = from == SEEK_SET ? to : from == SEEK_CUR ? r->at + to : r->size + to;
    return 0;
}

#define FILE      reader_t
#define fopen(a, b) NULL
#define fgetc     reader_get
#define fread     reader_read
#define fseek     reader_seek
#define ftell(r)  ((r)->at)
#define fclose(r) ((void)0)
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_MAX_CHANNELS 2
#include "stb_vorbis.c"
#undef FILE
#undef fopen
#undef fgetc
#undef fread
#undef fseek
#undef ftell
#undef fclose

#include "Main/Main.h"
#include "Main/jkMain.h"
#include "Win95/stdMci.h"
#include "globals.h"
#include "jk.h"

// --- What the game wants; under the lock ---

#define RING (64 * 1024) // frames: 1.5 s, 256 KB

static struct {
    int  request;   // counts them
    int  from, to, cd;
    bool gog, mots;
} s_want;
static bool  s_playing;  // until the last track was heard, or for ever without files
static float s_volume = 1.0f;

// --- The worker ---

static struct {
    int            request, track;
    bool           ended, none;
    stb_vorbis*    decoder;
    int            channels, rate;
    char*          memory; // for the decoder: 220 KB for the game's files
    int            memory_size;
} s_work;

static void close_track(void) {
    if (s_work.decoder) stb_vorbis_close(s_work.decoder);
    s_work.decoder = NULL;
    if (s_reader.file >= 0) close(s_reader.file);
    s_reader.file = -1;
}

static bool open_file(const char* name) {
    char path[256];
    jkp_path(path, sizeof(path), name);
    int file = open(path, O_RDONLY);
    if (file < 0) return false;
    if (!s_reader.buffer) s_reader.buffer = jkp_big_alloc(READ);
    if (!s_work.memory) s_work.memory = jkp_big_alloc(s_work.memory_size = 288 * 1024);
    if (!s_reader.buffer || !s_work.memory) return close(file), false;
    s_reader = (reader_t){.file = file, .buffer = s_reader.buffer, .size = lseek(file, 0, SEEK_END)};
    for (int i = 0; i < 2; i++) {
        int              error = 0;
        stb_vorbis_alloc memory = {s_work.memory, s_work.memory_size};
        s_reader.at = 0;
        s_work.decoder = stb_vorbis_open_file(&s_reader, 0, &error, &memory);
        if (s_work.decoder) {
            stb_vorbis_info info = stb_vorbis_get_info(s_work.decoder);
            if (info.sample_rate >= 4000 && info.sample_rate <= 48000 && info.channels <= 2) {
                s_work.channels = info.channels;
                s_work.rate     = info.sample_rate;
                jkp_log("MUSIC %s: %d Hz, %u KB for the decoder", name, info.sample_rate,
                        (info.setup_memory_required + info.temp_memory_required) / 1024);
                return true;
            }
            break;
        }
        if (error != VORBIS_outofmem || i) {
            jkp_log("music: %s: error %d", name, error);
            break;
        }
        // Somebody's own files, with bigger tables.
        jkp_big_free(s_work.memory);
        s_work.memory_size = 1024 * 1024;
        if (!(s_work.memory = jkp_big_alloc(s_work.memory_size))) break;
    }
    close_track();
    return false;
}

// Upstream's rules (stdMci.c): folders of the two CDs, or GOG's one folder,
// where CD 1 is 11 to 18 and CD 2 is 21 to 32.
static bool open_track(int track, int cd, bool gog, bool mots) {
    char name[48];
    snprintf(name, sizeof(name), "MUSIC/%d/Track%d.ogg", cd, track);
    if (open_file(name)) return true;
    snprintf(name, sizeof(name), "MUSIC/%d/Track%02d.ogg", cd, track);
    if (track < 10 && open_file(name)) return true;
    for (int i = 0; i < 2; i++) {
        if (i == 0 ? gog : !gog) {
            snprintf(name, sizeof(name), "MUSIC/Track%d.ogg", track);
            if (open_file(name)) return true;
            snprintf(name, sizeof(name), "MUSIC/Track%02d.ogg", track);
            if (track < 10 && open_file(name)) return true;
        }
        if (i == 0 && track <= 12 && !mots) {
            snprintf(name, sizeof(name), "MUSIC/Track%d.ogg", track + (cd == 1 ? 10 : cd == 2 ? 20 : 0));
            if (open_file(name)) return true;
        }
    }
    return false;
}

bool jkp_music_work(void) {
    jkp_stream_t* s = &jkp_music_stream;
    jkp_audio_lock();
    const int  request = s_want.request, from = s_want.from, to = s_want.to, cd = s_want.cd;
    const bool gog = s_want.gog, mots = s_want.mots;
    jkp_audio_unlock();
    if (request != s_work.request) {
        close_track();
        s_work.request = request;
        s_work.track   = from;
        s_work.ended   = from == 0;
        s_work.none    = true;
        jkp_stream_reset(s, JKP_RATE);
    }
    if (s_work.ended) {
        // Heard to the end: the engine asks and starts it again.
        if (s_playing && !s_work.none && jkp_stream_left(s) < 2) {
            jkp_audio_lock();
            if (s_want.request == request) s_playing = false;
            jkp_audio_unlock();
        }
        return false;
    }
    if (!s_work.decoder) {
        if (s_work.track > to) return s_work.ended = true, true;
        if (!jkp_stream_open(s, RING)) return s_work.ended = true, false;
        if (!open_track(s_work.track++, cd, gog, mots)) return true;
        if (s_work.none) jkp_stream_reset(s, s_work.rate); // the others of a CD have the same rate
        s_work.none = false;
        return true;
    }
    const uint32_t place = s->in & s->mask, end = s->mask + 1 - place;
    uint32_t       room = jkp_stream_room(s);
    if (room < 4096) return false;
    if (room > end) room = end;
    if (room > 4096) room = 4096;
    int got = stb_vorbis_get_samples_short_interleaved(s_work.decoder, 2, s->ring + 2 * place, room * 2);
    if (got <= 0) {
        close_track();
        return true;
    }
    __atomic_store_n(&s->in, s->in + got, __ATOMIC_RELEASE);
    if (!s->on && jkp_stream_left(s) >= 8192) {
        // Only for the request that this is: the game may have stopped it by now.
        jkp_audio_lock();
        s->volume = s_volume;
        if (s_want.request == request) s->on = true;
        jkp_audio_unlock();
    }
    return true;
}

// --- The engine's calls ---

static void ask(int from, int to, bool playing) {
    int cd = 1;
    if (jkMain_pEpisodeEnt) cd = jkMain_pEpisodeEnt->cdNum;
    else if (jkMain_pEpisodeEnt2) cd = jkMain_pEpisodeEnt2->cdNum;
    if (cd > 1) stdMci_bIsGOG = 0;
    if (from > 12) stdMci_bIsGOG = 1;
    jkp_audio_lock();
    s_want.request++;
    s_want.from         = from;
    s_want.to           = to;
    s_want.cd           = cd;
    s_want.gog          = stdMci_bIsGOG;
    s_want.mots         = Main_bMotsCompat;
    s_playing           = playing;
    jkp_music_stream.on = false;
    jkp_audio_unlock();
    jkp_audio_wake();
}

int stdMci_Startup() {
    stdMci_bInitted = 1;
    stdMci_bIsGOG   = 1;
    stdMci_SetVolume(sithSoundMixer_globalVolume); // the credits play without setting it
    return jkp_audio_start();
}
void stdMci_Shutdown() {
    stdMci_Stop();
    stdMci_bInitted = 0;
}
int stdMci_Play(uint8_t from, uint8_t to) {
    if (!from) return stdMci_Stop(), 1;
    ask(from, to < from ? from : to, true);
    return 1;
}
void stdMci_Stop() {
    if (s_want.from) ask(0, 0, false);
}
void stdMci_SetVolume(flex_t volume) { jkp_music_stream.volume = s_volume = volume; }
int  stdMci_CheckStatus() { return s_playing; }
flex_d_t stdMci_GetTrackLength(int track) { return 0; }
