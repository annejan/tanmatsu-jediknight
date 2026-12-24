// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Between the parts of the sound: the mixer (jkp_audio_mix.c), the sound
// effects (jkp_sound.c), the music (jkp_music.c), the films (jkp_film.c) and
// the machine (jkp_audio_tanmatsu.c, or tools/host/host_audio.c).
//
// Three threads on the badge. The game (core 0) starts and stops sounds. The
// mixer (tpk_audio, core 1, high priority) makes 512 frames every 11.6 ms. The
// worker (core 1, low priority) reads sounds and decodes music, so the game
// never waits for the card. On the PC all three are one thread.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define JKP_RATE  44100 // of the output
#define JKP_BUS   22050 // of the effects: nearly all files are that, so most need no interpolation
#define JKP_BLOCK 512   // frames of output made at once

// --- The machine ---
void* jkp_big_alloc(size_t size); // PSRAM, zeroed, on a 128-byte boundary: the card can write to it
void  jkp_big_free(void* p);
bool  jkp_audio_start(void);      // mixer and worker; may be called again
void  jkp_audio_wake(void);       // there is something for the worker
void  jkp_audio_lock(void);       // held for less than a millisecond, never while reading or decoding
void  jkp_audio_unlock(void);

// --- For the machine ---
void jkp_audio_fill(int16_t* out); // the next JKP_BLOCK frames, stereo
bool jkp_audio_work(void);         // one piece of work; false: nothing to do
bool jkp_sound_work(void);
bool jkp_music_work(void);
void jkp_sound_report(void);       // in the log: how much was loaded

// --- Sounds that play from memory ---
// The memory belongs to jkp_sound.c. All but the volumes and the step is
// changed under the lock.
typedef struct {
    const int16_t* data;
    uint32_t       frames;
    uint32_t       ready; // frames that were read from the card so far
    uint8_t        both;  // stereo
} jkp_pcm_t;

typedef struct {
    const jkp_pcm_t* pcm;
    uint32_t         at, part;    // frame, and 1/65536 of a frame
    uint32_t         step;        // frames for each frame of the bus, x 65536
    float            volume, pan; // 0 to 1, -1 to 1
    bool             playing, loop;
    int32_t          left, right; // the gains of the last block; -1: not played yet
} jkp_voice_t;

extern float jkp_effects_volume;
bool         jkp_voice_start(jkp_voice_t* voice); // under the lock
void         jkp_voice_stop(jkp_voice_t* voice);  // under the lock; keeps its place

// --- Sound that is made while it plays: music and films ---
typedef struct {
    int16_t* ring;     // stereo
    uint32_t mask;     // frames - 1
    uint32_t in, out;  // counters: one side writes `in`, the mixer `out`
    uint32_t step, part;
    float    volume;
    int32_t  gain;     // of the last block
    bool     on;       // the mixer takes from it
} jkp_stream_t;
extern jkp_stream_t jkp_music_stream, jkp_film_stream;

bool     jkp_stream_open(jkp_stream_t* s, uint32_t frames); // a power of two
void     jkp_stream_reset(jkp_stream_t* s, int rate);       // empty, off
uint32_t jkp_stream_room(const jkp_stream_t* s);
uint32_t jkp_stream_left(const jkp_stream_t* s);
void     jkp_stream_put(jkp_stream_t* s, const int16_t* frames, int count, int channels);
