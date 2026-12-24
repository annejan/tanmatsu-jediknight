// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The mixer. Integers only in the loops.
//
// Sounds and films are added at 22050 Hz, the rate of nearly every file, then
// doubled with four points; music comes in at 44100 Hz after that.
#include <string.h>

#include "jkp_audio.h"
#include "jkp_port.h"

#define GAIN_BITS 11 // 32 voices at full volume fit in 32 bits
#define STEPS     8  // a volume that changes gets there in 8 steps in a block
#define VOICES    40
#define BUS_BLOCK (JKP_BLOCK / 2)
#define JKP_LOOP  __attribute__((noinline)) // a name in a profile, and in tools/audio

float        jkp_effects_volume = 1.0f;
jkp_stream_t jkp_music_stream, jkp_film_stream;

static jkp_voice_t* s_voices[VOICES];
static int32_t      s_bus[2 * (BUS_BLOCK + 3)]; // the last three frames of the block before come first
static int32_t      s_music[2 * JKP_BLOCK];

// --- Voices ---

bool jkp_voice_start(jkp_voice_t* voice) {
    if (voice->playing) return true;
    for (int i = 0; i < VOICES; i++) {
        if (s_voices[i]) continue;
        s_voices[i]    = voice;
        voice->playing = true;
        voice->left    = -1;
        return true;
    }
    return false;
}

void jkp_voice_stop(jkp_voice_t* voice) {
    if (!voice->playing) return;
    voice->playing = false;
    for (int i = 0; i < VOICES; i++)
        if (s_voices[i] == voice) s_voices[i] = NULL;
}

static int32_t gain(float volume) {
    return volume <= 0 ? 0 : volume >= 1 ? 1 << GAIN_BITS : (int32_t)(volume * (1 << GAIN_BITS) + 0.5f);
}

JKP_LOOP void jkp_mix_mono(int32_t* restrict bus, const int16_t* restrict from, int n, int32_t left, int32_t right) {
    for (const int32_t* end = bus + 2 * n; bus < end; bus += 2) {
        const int32_t s = *from++;
        bus[0] += s * left;
        bus[1] += s * right;
    }
}
JKP_LOOP void jkp_mix_both(int32_t* restrict bus, const int16_t* restrict from, int n, int32_t left, int32_t right) {
    for (const int32_t* end = bus + 2 * n; bus < end; bus += 2, from += 2) {
        bus[0] += from[0] * left;
        bus[1] += from[1] * right;
    }
}
// Between two frames: at another speed.
JKP_LOOP uint32_t jkp_mix_mono_step(int32_t* restrict bus, const int16_t* restrict from, int n, int32_t left, int32_t right,
                                    uint32_t at, uint32_t step) {
    for (const int32_t* end = bus + 2 * n; bus < end; bus += 2, at += step) {
        const int16_t* p = from + (at >> 16);
        const int32_t  s = p[0] + (((p[1] - p[0]) * (int32_t)((at >> 2) & 0x3fff)) >> 14);
        bus[0] += s * left;
        bus[1] += s * right;
    }
    return at;
}
JKP_LOOP uint32_t jkp_mix_both_step(int32_t* restrict bus, const int16_t* restrict from, int n, int32_t left, int32_t right,
                                    uint32_t at, uint32_t step) {
    for (const int32_t* end = bus + 2 * n; bus < end; bus += 2, at += step) {
        const int16_t* p = from + 2 * (at >> 16);
        const int32_t  f = (at >> 2) & 0x3fff;
        bus[0] += (p[0] + (((p[2] - p[0]) * f) >> 14)) * left;
        bus[1] += (p[1] + (((p[3] - p[1]) * f) >> 14)) * right;
    }
    return at;
}

// Adds n frames. False: the sound came to its end.
static bool mix_part(jkp_voice_t* v, int32_t* bus, int n, int32_t left, int32_t right) {
    const jkp_pcm_t* pcm = v->pcm;
    while (n) {
        const uint32_t ready = __atomic_load_n(&pcm->ready, __ATOMIC_ACQUIRE);
        if (v->at >= pcm->frames) {
            if (!v->loop) return false;
            v->at -= pcm->frames;
            continue;
        }
        // One frame more is needed to go between two. After the last there is
        // a copy of it in memory.
        const uint32_t last = ready >= pcm->frames ? ready : ready ? ready - 1 : 0;
        if (v->at >= last) return true; // the card is late: silence, and go on from here
        const uint32_t left_over = last - v->at;
        uint32_t       now       = n;
        if (v->step == 65536 && !v->part) {
            if (now > left_over) now = left_over;
            if (pcm->both) jkp_mix_both(bus, pcm->data + 2 * v->at, now, left, right);
            else jkp_mix_mono(bus, pcm->data + v->at, now, left, right);
            v->at += now;
        } else {
            // How many steps start before `last`. At most 32000 frames at once, for 32 bits.
            const uint32_t far  = left_over > 32000 ? 32000 : left_over;
            const uint32_t most = ((far << 16) - v->part + v->step - 1) / v->step;
            if (now > most) now = most;
            const uint32_t at = pcm->both ? jkp_mix_both_step(bus, pcm->data + 2 * v->at, now, left, right, v->part, v->step)
                                          : jkp_mix_mono_step(bus, pcm->data + v->at, now, left, right, v->part, v->step);
            v->at += at >> 16;
            v->part = at & 0xffff;
        }
        bus += 2 * now;
        n -= now;
    }
    return true;
}

static void mix_voice(jkp_voice_t* v, int32_t* bus, int n) {
    // The far side keeps a fifth: silence in one ear is hard to listen to.
    const float   volume = v->volume * jkp_effects_volume, pan = v->pan;
    const int32_t left = gain(volume * (pan > 0 ? 1.0f - 0.8f * pan : 1.0f));
    const int32_t right = gain(volume * (pan < 0 ? 1.0f + 0.8f * pan : 1.0f));
    if (v->left < 0) {
        v->left  = left;
        v->right = right;
    }
    bool go_on = true;
    if (left == v->left && right == v->right) go_on = mix_part(v, bus, n, left, right);
    else {
        for (int i = 1; i <= STEPS && go_on; i++, bus += 2 * (n / STEPS))
            go_on = mix_part(v, bus, n / STEPS, v->left + (left - v->left) * i / STEPS, v->right + (right - v->right) * i / STEPS);
    }
    v->left  = left;
    v->right = right;
    if (!go_on) {
        jkp_voice_stop(v);
        v->at = v->part = 0;
    }
}

// --- Streams ---

bool jkp_stream_open(jkp_stream_t* s, uint32_t frames) {
    if (!s->ring) s->ring = jkp_big_alloc(frames * 4);
    s->mask = frames - 1;
    return s->ring != NULL;
}
void jkp_stream_reset(jkp_stream_t* s, int rate) {
    jkp_audio_lock();
    s->on = false;
    s->in = s->out = s->part = 0;
    s->gain = -1;
    s->step = (uint32_t)(((uint64_t)rate << 16) / (s == &jkp_film_stream ? JKP_BUS : JKP_RATE));
    jkp_audio_unlock();
}
uint32_t jkp_stream_left(const jkp_stream_t* s) {
    return __atomic_load_n(&s->in, __ATOMIC_ACQUIRE) - __atomic_load_n(&s->out, __ATOMIC_ACQUIRE);
}
uint32_t jkp_stream_room(const jkp_stream_t* s) { return s->mask + 1 - jkp_stream_left(s); }

void jkp_stream_put(jkp_stream_t* s, const int16_t* from, int count, int channels) {
    const uint32_t room = jkp_stream_room(s);
    if ((uint32_t)count > room) count = room;
    uint32_t in = s->in;
    for (int i = 0; i < count; i++, in++, from += channels) {
        s->ring[2 * (in & s->mask)]     = from[0];
        s->ring[2 * (in & s->mask) + 1] = from[channels - 1];
    }
    __atomic_store_n(&s->in, in, __ATOMIC_RELEASE);
}

static void mix_stream(jkp_stream_t* s, int32_t* to, int n) {
    if (!s->on) return;
    const int32_t wanted = gain(s->volume);
    if (s->gain < 0) s->gain = wanted;
    const int part = s->gain == wanted ? n : n / STEPS;
    for (int i = 1, all = n / part; i <= all; i++) {
        const int32_t g    = s->gain + (wanted - s->gain) * i / all;
        int           want = part;
        while (want) {
            const uint32_t place = s->out & s->mask, end = s->mask + 1 - place, left = jkp_stream_left(s);
            uint32_t       now = want, used;
            if (s->step == 65536) {
                if (now > left) now = left;
                if (now > end) now = end;
                if (!now) return;
                jkp_mix_both(to, s->ring + 2 * place, now, g, g);
                used = now;
            } else {
                // Another rate: one frame at a time, near the end of the ring too. Rare.
                if (left < 2) return;
                const int16_t *a = s->ring + 2 * place, *b = s->ring + 2 * ((place + 1) & s->mask);
                const int32_t  f = s->part >> 2;
                to[0] += (a[0] + (((b[0] - a[0]) * f) >> 14)) * g;
                to[1] += (a[1] + (((b[1] - a[1]) * f) >> 14)) * g;
                const uint32_t at = s->part + s->step;
                s->part           = at & 0xffff;
                used              = at >> 16;
                if (used > left) used = left;
                now = 1;
            }
            __atomic_store_n(&s->out, s->out + used, __ATOMIC_RELEASE);
            to += 2 * now;
            want -= now;
        }
    }
    s->gain = wanted;
}

// --- The output ---

static inline int16_t clamp(int32_t v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }

// Two frames for each one of the bus: the one itself, and one between it and
// the next: (9 (b + c) - (a + d)) / 16.
JKP_LOOP void jkp_mix_out(int16_t* restrict out, const int32_t* restrict bus, const int32_t* restrict music, int n) {
    for (const int32_t* end = bus + 2 * n; bus < end; bus += 2, music += 4, out += 4) {
        const int32_t bl = bus[2] >> 4, br = bus[3] >> 4, cl = bus[4] >> 4, cr = bus[5] >> 4;
        out[0] = clamp((bl + (music[0] >> 4)) >> (GAIN_BITS - 4));
        out[1] = clamp((br + (music[1] >> 4)) >> (GAIN_BITS - 4));
        out[2] = clamp((((9 * (bl + cl) - (bus[0] >> 4) - (bus[6] >> 4)) >> 4) + (music[2] >> 4)) >> (GAIN_BITS - 4));
        out[3] = clamp((((9 * (br + cr) - (bus[1] >> 4) - (bus[7] >> 4)) >> 4) + (music[3] >> 4)) >> (GAIN_BITS - 4));
    }
}

void jkp_audio_fill(int16_t* out) {
    const int frames = JKP_BLOCK, n = BUS_BLOCK;
    memmove(s_bus, s_bus + 2 * BUS_BLOCK, 6 * sizeof(int32_t));
    int32_t* bus = s_bus + 6;
    memset(bus, 0, 2 * n * sizeof(int32_t));
    memset(s_music, 0, 2 * frames * sizeof(int32_t));
    jkp_audio_lock();
    for (int i = 0; i < VOICES; i++)
        if (s_voices[i]) mix_voice(s_voices[i], bus, n);
    mix_stream(&jkp_film_stream, bus, n);
    mix_stream(&jkp_music_stream, s_music, frames);
    jkp_audio_unlock();
    jkp_mix_out(out, s_bus, s_music, n);
}

bool jkp_audio_work(void) {
    // Sounds first: somebody waits for them. Music has a second and a half in its ring.
    const bool sound = jkp_sound_work(), music = jkp_music_work();
    return sound || music;
}
