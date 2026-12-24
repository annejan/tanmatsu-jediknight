// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// What the engine side of the port (jkp_engine.c, jkp_platform.c and the
// patched engine files) asks from the machine: the badge (jkp_tanmatsu.c) or
// a PC (tools/host/host.c). Included in front of engine headers, so only
// standard types here.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif

// --- The machine ---
int64_t jkp_clock_us(void);             // real time, to measure with
void    jkp_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void    jkp_fatal(const char* why) __attribute__((noreturn));
void    jkp_show(const uint8_t* pixels, int width, int height, const uint8_t* rgb); // 8 bits, 256 x r g b
void    jkp_shot(const char* name, const uint8_t* pixels, int width, int height, const uint8_t* rgb);
void*   jkp_fast_alloc(size_t size, const char* what); // internal RAM when there is room, else any; zeroed

// --- The engine side ---
typedef struct {
    const char* folder;   // resource/, episode/ and player/ are here
    const char* episode;  // JK1
    const char* level;    // 01narshadda.jkl
    const char* script;   // text of a test script, or NULL
    int         width, height;
    int         step_ms;  // game time for each picture; 0: the real clock
    bool        trace;    // log each file that is opened in an archive
} jkp_config_t;
int  jkp_engine_run(const jkp_config_t* config);
extern jkp_config_t jkp_config;
extern int          jkp_autosave;

uint32_t jkp_time_ms(void);
size_t   jkp_path(char* out, size_t size, const char* path);
bool     jkp_is_loose(const char* path, const char* mode);
void     jkp_error_dialog(const uint16_t* text); // with a script: the end
void     jkp_opened(const char* name);
void     jkp_video_size(uint32_t* width, uint32_t* height);

// Files of an archive up to this size are read at once.
#define JKP_WHOLE_FILE_MAX (4 * 1024 * 1024)

extern int jkp_raster; // 1: port/jkp_ngon.h, 0: upstream's polygons
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define JKP_HOT IRAM_ATTR __attribute__((noinline))
#else
#define JKP_HOT __attribute__((noinline))
#endif

// --- Where the time goes ---
// Each part counts only its own time: a part that starts inside another one
// stops the other's clock.
enum {
    JKP_OTHER, JKP_GAME, JKP_DRAW, JKP_SCENE, JKP_RASTER, JKP_POV, JKP_HUD, JKP_PRESENT, JKP_PARTS
};
void jkp_perf_push(int part);
void jkp_perf_pop(void);

typedef struct {
    uint32_t faces, spans, tested, written;
} jkp_counters_t;
extern jkp_counters_t jkp_counters;
#ifdef JKP_COUNTERS
#define JKP_COUNT(what, n) (jkp_counters.what += (n))
#else
#define JKP_COUNT(what, n) ((void)0)
#endif

// --- Sound, music and films (jkp_audio.h has the inside) ---
void jkp_sound_turn(void);  // machine: after each step of the clock; the PC mixes here, the badge in a task
void jkp_sound_end(void);   // machine: the program ends
void jkp_audio_stop(void);  // machine: silence, before a restart
void jkp_nap(void);         // machine: a few ms for the others
bool jkp_sound_script(const char* command, char* arg); // engine side: commands of the test script
bool jkp_sound_is_file(const char* name);              // for stdGob: the worker reads these
struct jkp_sound;
int  jkp_sound_fetch(struct jkp_sound* sound, int fd, void* buffer, int bytes); // for sithSound

#ifdef __cplusplus
}
#endif
