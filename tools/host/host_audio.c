// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The sound's machine side on a PC: no threads. After each step of the game's
// clock the mixer makes the blocks that belong to that time, so a run gives
// the same samples each time. JKP_WAV=<file> writes them.
//
// JKP_THREADS=1 is for finding races: a thread for the mixer and one for the
// worker, as on the badge, both as fast as they can. No WAV file then.
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "jkp_audio.h"
#include "jkp_port.h"

static bool     s_on;
static uint32_t s_from_ms;
static int64_t  s_blocks, s_mix_us, s_work_us;
static int      s_worst_us;
static FILE*    s_wav;

void* jkp_big_alloc(size_t size) {
    void* p = aligned_alloc(128, (size + 127) & ~(size_t)127); // counted in host.c
    return p ? memset(p, 0, size) : NULL;
}
void jkp_big_free(void* p) { free(p); }

static bool            s_threads;
static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
void jkp_audio_lock(void) {
    if (s_threads) pthread_mutex_lock(&s_lock);
}
void jkp_audio_unlock(void) {
    if (s_threads) pthread_mutex_unlock(&s_lock);
}
static void* mixer(void* arg) {
    int16_t block[2 * JKP_BLOCK];
    for (;;) jkp_audio_fill(block), usleep(20);
}
static void* worker(void* arg) {
    for (;;)
        if (!jkp_audio_work()) usleep(100);
}
void jkp_audio_wake(void) {}
void jkp_audio_stop(void) {}
void jkp_nap(void) {
    if (s_threads) usleep(100);
}

static void header(uint32_t bytes) {
    const uint32_t h[] = {0x46464952, bytes + 36, 0x45564157, 0x20746d66, 16, 0x00020001, JKP_RATE, JKP_RATE * 4, 0x00100004,
                          0x61746164, bytes};
    fseek(s_wav, 0, SEEK_SET);
    fwrite(h, 1, sizeof(h), s_wav);
    fseek(s_wav, 0, SEEK_END);
}
static void finish(void) {
    if (s_wav) header(s_blocks * JKP_BLOCK * 4), fclose(s_wav);
    if (s_blocks)
        jkp_log("AUDIO %.2f s; mixer %.2f ms for a second, at most %d us for a block; worker %.2f ms for a second",
                s_blocks * JKP_BLOCK / (double)JKP_RATE, s_mix_us / 1000.0 * JKP_RATE / JKP_BLOCK / s_blocks, s_worst_us,
                s_work_us / 1000.0 * JKP_RATE / JKP_BLOCK / s_blocks);
}

bool jkp_audio_start(void) {
    if (s_on) return true;
    s_on      = true;
    s_from_ms = jkp_time_ms();
    if (getenv("JKP_THREADS")) {
        pthread_t thread;
        s_threads = true;
        pthread_create(&thread, NULL, mixer, NULL);
        pthread_create(&thread, NULL, worker, NULL);
        return true;
    }
    const char* name = getenv("JKP_WAV");
    if (name && (s_wav = fopen(name, "wb"))) header(0);
    return true;
}

void jkp_sound_turn(void) {
    if (!s_on || s_threads) return;
    int64_t t = jkp_clock_us();
    while (jkp_audio_work()) {}
    s_work_us += jkp_clock_us() - t;
    const int64_t until = (int64_t)(jkp_time_ms() - s_from_ms) * JKP_RATE / 1000 / JKP_BLOCK;
    while (s_blocks < until) {
        int16_t block[2 * JKP_BLOCK];
        t = jkp_clock_us();
        jkp_audio_fill(block);
        const int took = (int)(jkp_clock_us() - t);
        s_mix_us += took;
        if (took > s_worst_us) s_worst_us = took;
        s_blocks++;
        if (s_wav) fwrite(block, 1, sizeof(block), s_wav);
        while (jkp_audio_work()) {}
    }
}
void jkp_sound_end(void) {
    finish();
    jkp_sound_report();
}
