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

// --- Files, settings, saved games (jkp_files.c, jkp_json.c, jkp_parse.c) ---
struct HostServices;
typedef enum { JKP_SAVE_GOOD, JKP_SAVE_MISSING, JKP_SAVE_DAMAGED } jkp_save_state_t;

void             jkp_files_start(void);                      // once, before the engine
const char*      jkp_data_missing(void);                     // the first of the game's archives that is not there, or NULL
void             jkp_file_report(const char* what);          // what was read since the last report, in the log
bool             jkp_write_ok(void);                         // did the last written file reach the card?
jkp_save_state_t jkp_save_check(const char* path);           // reads the whole file
intptr_t         jkp_open_save_header(const char* path);     // like fileOpen, but only the header is there
void             jkp_settings_turn(void);                    // each picture and menu turn: writes changed settings
void             jkp_settings_write(void);                   // now: before the end
void             jkp_files_close(void);                      // any task, before a restart: waits for a write that is busy
void             jkp_settings_forget(const char* folder);    // a player who is deleted
bool             jkp_files_command(const char* command, const char* arg); // script: save, load, level, die (jkp_tour.c)
void             jkp_tour_line(const char* line);                         // script: "tour"
bool             jkp_tour_turn(int took_us);                              // after each picture; false: the end
void             jkp_heap(uint32_t* used, uint32_t* peak);                // the machine: bytes; peak since the last call

// For the patched engine files.
void        jkp_file_services(struct HostServices* services);
void        jkp_file_damaged(const char* path, const char* what) __attribute__((noreturn));
void        jkp_message_box(const uint16_t* text) __attribute__((noreturn));
void        jkp_archive_unopened(const char* path);
void        jkp_archive_entry(intptr_t file, uint32_t offset, int32_t size, char* name, size_t room);
bool        jkp_archive_holds(intptr_t file, uint32_t offset, uint32_t count, uint32_t size);
void*       jkp_archive_whole(intptr_t file, uint32_t position, uint32_t size, void** base);
void*       jkp_text_handle(intptr_t file);
const char* jkp_text_here(void* handle, size_t* left);
void        jkp_text_skip(void* handle, size_t bytes);
size_t      jkp_text_line(void* handle, char* out, size_t room, int* lines);
int         jkp_split(char* line, char** args, int most);
void        jkp_lower(char* text);

#ifdef __cplusplus
}
#endif
