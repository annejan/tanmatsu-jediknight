// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The engine's sound calls (stdSound), as DirectSound did them: buffers that
// share their samples, stop and go on at the same place, and know nothing of
// distance. The engine itself works out volume and pan (its 2D way).
//
// The samples of a level are 8 to 14 MB, of which the engine keeps the last
// 2 MB used (sithSound_maxDataLoaded), in PSRAM. A sound that is not there is
// asked from the worker, which reads the archive itself in large pieces; the
// sound starts as soon as its first piece is in, and the game does not wait.
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#include "jkp_port.h"

#include "Gui/jkGUISound.h"
#include "Main/jkRes.h"
#include "Win95/stdGob.h"
#include "Win95/stdSound.h"
#include "globals.h"
#include "jk.h"
#include "jkp_audio.h"
#include "stdPlatform.h"

#define SECTOR 512
#define PIECE  (64 * 1024)

// Samples, shared by the buffers made from one another.
typedef struct sample {
    jkp_pcm_t      pcm;
    uint8_t*       memory;
    int            users;   // buffers; only the game's thread changes it
    int            rate, bytes;
    // For the worker, while `reading`. It frees the sample if nobody has it any more.
    bool           reading, dropped;
    uint32_t       from;    // in the archive, a multiple of SECTOR
    uint32_t       done;    // bytes read
    uint32_t       skip;    // bytes in front of the first sample
    char           archive[128];
    int            size;    // for the count
    struct sample* next;
} sample_t;

struct jkp_sound {
    jkp_voice_t       voice;
    sample_t*         sample;
    struct jkp_sound* next; // free ones
};

static struct {
    int bytes, most_bytes, loads, plays;
    int64_t read;
} s_stats;

// --- Reading in the worker ---

static sample_t *s_first, *s_last; // under the lock
static int       s_file = -1;
static char      s_file_name[128];

static void sample_free(sample_t* s) {
    jkp_big_free(s->memory);
    jkp_big_free(s);
}

// A piece of the first sample in the queue.
bool jkp_sound_work(void) {
    jkp_audio_lock();
    sample_t* s    = s_first;
    bool      drop = s && s->dropped;
    if (drop) s_first = s->next;
    if (!s_first) s_last = NULL;
    jkp_audio_unlock();
    // The archive stays open: it costs 0.8 KB of PSRAM, and to open it again for
    // each sound costs the card a walk through its 58 MB of clusters.
    if (!s) return false;
    if (drop) {
        sample_free(s);
        return true;
    }
    if (s_file < 0 || strcmp(s_file_name, s->archive)) {
        if (s_file >= 0) close(s_file);
        char path[256];
        jkp_path(path, sizeof(path), s->archive);
        s_file = open(path, O_RDONLY);
        strcpy(s_file_name, s->archive);
    }
    const uint32_t all = (s->skip + s->bytes + SECTOR - 1) & ~(SECTOR - 1u);
    uint32_t       now = all - s->done < PIECE ? all - s->done : PIECE;
    int            got = -1;
    if (s_file >= 0 && lseek(s_file, s->from + s->done, SEEK_SET) >= 0) got = read(s_file, s->memory + s->done, now);
    if (got < (int)now) {
        // Bad card: silence, not a sound that never ends. The next piece opens the file again.
        if (got < 0) {
            if (s_file >= 0) close(s_file);
            s_file = -1;
            got    = 0;
        }
        memset(s->memory + s->done + got, 0, now - got);
    }
    // The voices in the archive start at odd places: one byte down.
    uint8_t* piece = s->memory + s->done;
    if (s->skip & 1) {
        if (s->done) memmove(piece - 1, piece, now);
        else memmove(piece, piece + 1, now - 1);
    }
    s->done += now;
    const int frame = s->pcm.both ? 4 : 2;
    int       ready = ((int)s->done - (int)s->skip) & ~(frame - 1);
    if (ready < 0) ready = 0;
    if (ready > s->bytes) ready = s->bytes;
    const bool end = s->done >= all;
    if (end) memcpy((uint8_t*)s->pcm.data + s->bytes, (uint8_t*)s->pcm.data + s->bytes - frame, frame);
    __atomic_store_n(&s->pcm.ready, ready / frame, __ATOMIC_RELEASE);
    if (end) {
        jkp_audio_lock();
        s_first = s->next;
        if (!s_first) s_last = NULL;
        s->reading = false;
        drop       = s->dropped;
        jkp_audio_unlock();
        if (drop) sample_free(s);
    }
    return true;
}

// In place of the read in sithSound_LoadFileData: `fd` is at the first sample.
int jkp_sound_fetch(stdSound_buffer_t* sound, int fd, void* buffer, int bytes) {
    sample_t*      s    = sound->sample;
    jkResFile*     file = &jkRes_aFiles[fd - 1];
    GobFileHandle* gob  = file->useLowLevel ? NULL : file->gobHandle;
    s_stats.loads++;
    s_stats.read += bytes;
    if (!gob || !gob->entry || !gob->parent || gob->bIsMemoryMapped) return pSithHS->fileRead(fd, buffer, bytes);
    const uint32_t at = gob->entry->fileOffset + gob->offset;
    // Not past the end of the file in the archive.
    if (gob->offset >= gob->entry->fileSize) return 0;
    if (bytes > (int)(gob->entry->fileSize - gob->offset)) bytes = gob->entry->fileSize - gob->offset;
    s->skip       = at % SECTOR;
    s->from       = at - s->skip;
    s->done       = 0;
    snprintf(s->archive, sizeof(s->archive), "%s", gob->parent->fpath);
    s->bytes      = bytes & (s->pcm.both ? ~3 : ~1);
    s->pcm.data   = (const int16_t*)(s->memory + (s->skip & ~1u));
    s->pcm.frames = s->bytes / (s->pcm.both ? 4 : 2);
    if (!s->pcm.frames) return 0;
    s->reading    = true;
    s->next       = NULL;
    jkp_audio_lock();
    if (s_last) s_last->next = s;
    else s_first = s;
    s_last = s;
    jkp_audio_unlock();
    jkp_audio_wake();
    return bytes;
}

// The sound files are read by the worker: do not read them when they are opened.
bool jkp_sound_is_file(const char* name) {
    const size_t n = strlen(name);
    return n > 4 && !strcasecmp(name + n - 4, ".wav");
}

// --- Buffers ---

#define POOL 64
static struct jkp_sound* s_free;

static struct jkp_sound* sound_new(sample_t* sample) {
    if (!s_free) {
        // Some 300 of them: too many to take from internal RAM one by one.
        struct jkp_sound* more = jkp_big_alloc(POOL * sizeof(struct jkp_sound));
        if (!more) return NULL;
        for (int i = 0; i < POOL; i++) {
            more[i].next = s_free;
            s_free       = &more[i];
        }
    }
    struct jkp_sound* sound = s_free;
    s_free                  = sound->next;
    memset(sound, 0, sizeof(*sound));
    sound->sample       = sample;
    sound->voice.pcm    = &sample->pcm;
    sound->voice.volume = 1.0f;
    sound->voice.step   = ((uint64_t)sample->rate << 16) / JKP_BUS;
    sample->users++;
    return sound;
}

int stdSound_Startup() {
    jkGuiSound_b3DSound   = 0; // the engine's own distance and pan
    jkGuiSound_b3DSound_3 = 0; // and no choice of it in the menu
    return jkp_audio_start();
}
void stdSound_Shutdown() {}
void jkp_sound_report(void) {
    jkp_log("SOUND %d played, %d read from the archive (%d KB); at most %d KB in memory", s_stats.plays, s_stats.loads,
            (int)(s_stats.read / 1024), s_stats.most_bytes / 1024);
}
void stdSound_SetMenuVolume(flex_t volume) { jkp_effects_volume = stdSound_fMenuVolume = volume; }

stdSound_buffer_t* stdSound_BufferCreate(int both, uint32_t rate, uint16_t bits, int bytes) {
    // All files of the game are 16 bits. 48000 Hz x 8 is more than any pitch asks.
    if (bits != 16 || bytes <= 0 || rate < 1000 || rate > 96000) {
        jkp_log("sound: %d bits, %d Hz, %d bytes: not played", bits, (int)rate, bytes);
        return NULL;
    }
    sample_t* sample = jkp_big_alloc(sizeof(sample_t));
    if (!sample) return NULL;
    sample->rate     = rate;
    sample->pcm.both = both != 0;
    struct jkp_sound* sound = sound_new(sample);
    if (!sound) jkp_big_free(sample);
    return sound;
}

void* stdSound_BufferSetData(stdSound_buffer_t* sound, int bytes, int32_t* most) {
    sample_t* s = sound->sample;
    if (most) *most = 0;
    if (s->memory) return NULL;
    // Room for whole sectors around the samples, and one frame after them.
    s->memory = jkp_big_alloc(bytes + 2 * SECTOR + 8);
    if (!s->memory) {
        jkp_log("sound: no memory for %d bytes", bytes);
        return NULL;
    }
    s->bytes = s->size = bytes;
    s_stats.bytes += bytes;
    if (s_stats.bytes > s_stats.most_bytes) s_stats.most_bytes = s_stats.bytes;
    if (most) *most = bytes;
    return s->memory;
}

int stdSound_BufferUnlock(stdSound_buffer_t* sound, void* buffer, int bytes) {
    sample_t* s = sound->sample;
    if (s->reading || s->pcm.data) return 1;
    if (bytes <= 0) return 0;
    if (bytes > s->bytes) bytes = s->bytes;
    const int frame = s->pcm.both ? 4 : 2;
    s->pcm.data     = (const int16_t*)s->memory;
    s->pcm.frames   = bytes / frame;
    if (s->pcm.frames) memcpy(s->memory + s->pcm.frames * frame, s->memory + (s->pcm.frames - 1) * frame, frame);
    s->pcm.ready = s->pcm.frames;
    return 1;
}

stdSound_buffer_t* stdSound_BufferDuplicate(stdSound_buffer_t* sound) {
    if (!sound) return NULL;
    struct jkp_sound* copy = sound_new(sound->sample);
    if (copy) {
        copy->voice.volume = sound->voice.volume;
        copy->voice.pan    = sound->voice.pan;
        copy->voice.step   = sound->voice.step;
    }
    return copy;
}

void stdSound_BufferRelease(stdSound_buffer_t* sound) {
    if (!sound || !sound->sample) return;
    sample_t* s = sound->sample;
    jkp_audio_lock();
    jkp_voice_stop(&sound->voice);
    const bool last = --s->users == 0;
    const bool mine = last && !s->reading;
    if (last) s_stats.bytes -= s->size;
    if (last && s->reading) s->dropped = true; // the worker frees it: not ours after the unlock
    jkp_audio_unlock();
    if (mine) sample_free(s);
    sound->sample = NULL;
    sound->next   = s_free;
    s_free        = sound;
}

int stdSound_BufferPlay(stdSound_buffer_t* sound, int loop) {
    if (!sound || !sound->sample->pcm.frames) return 0;
    s_stats.plays++;
    jkp_audio_lock();
    sound->voice.loop = loop != 0;
    const bool plays  = jkp_voice_start(&sound->voice);
    jkp_audio_unlock();
    return plays;
}
int stdSound_BufferStop(stdSound_buffer_t* sound) {
    if (!sound) return 0;
    jkp_audio_lock();
    jkp_voice_stop(&sound->voice);
    jkp_audio_unlock();
    return 1;
}
int stdSound_BufferReset(stdSound_buffer_t* sound) {
    if (!sound) return 0;
    jkp_audio_lock();
    jkp_voice_stop(&sound->voice);
    sound->voice.at = sound->voice.part = 0;
    jkp_audio_unlock();
    return 1;
}
int stdSound_IsPlaying(stdSound_buffer_t* sound, rdVector3* pos) { return sound && sound->voice.playing; }

void stdSound_BufferSetVolume(stdSound_buffer_t* sound, flex_t volume) {
    if (sound) sound->voice.volume = volume;
}
void stdSound_BufferSetPan(stdSound_buffer_t* sound, flex_t pan) {
    if (sound) sound->voice.pan = pan < -1.0f ? -1.0f : pan > 1.0f ? 1.0f : pan;
}
void stdSound_BufferSetFrequency(stdSound_buffer_t* sound, int rate) {
    if (!sound) return;
    if (rate < 100) rate = 100;
    if (rate > 176400) rate = 176400;
    sound->voice.step = ((uint64_t)rate << 16) / JKP_BUS;
}

// Not used: films have their own stream, and there is no 3D hardware.
int  stdSound_BufferQueueAfterAnother(stdSound_buffer_t* before, stdSound_buffer_t* sound) { return 1; }
void stdSound_BufferUnqueueProcessed(stdSound_buffer_t* sound) {}
void stdSound_IA3D_idk(flex_t a) {}
int  stdSound_3DSetMode(stdSound_3dBuffer_t* sound, int mode) { return 1; }
stdSound_3dBuffer_t* stdSound_BufferQueryInterface(stdSound_buffer_t* sound) { return NULL; }
void stdSound_CommitDeferredSettings() {}
void stdSound_SetPositionOrientation(rdVector3* pos, rdVector3* look, rdVector3* up) {}
void stdSound_SetPosition(stdSound_buffer_t* sound, rdVector3* pos) {}
void stdSound_SetVelocity(stdSound_buffer_t* sound, rdVector3* velocity) {}
void stdSound_3DBufferRelease(stdSound_3dBuffer_t* sound) {}
