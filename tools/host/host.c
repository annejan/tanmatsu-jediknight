// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The port on a PC, without a window: a script plays, pictures go to files.
//     jediknight <data folder> <script> [level] [WxH] [ms a picture]
// The level "none" starts in the menus.
#include <unistd.h>
#include <malloc.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "jkp_port.h"

static uint32_t s_checksum = 2166136261u;
static int      s_pictures, s_menu_pictures; // the menus are not in the checksum
static bool     s_write_menus; // JKP_MENUS=1 writes each of them: the loading screens take no turns for a script

int64_t jkp_clock_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    int64_t us = t.tv_sec * 1000000LL + t.tv_nsec / 1000;
    return s_write_menus ? us * 200 : us; // as slow as the badge: the loading screens show all their steps
}
void jkp_log(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);
    putchar('\n');
    fflush(stdout);
}
void jkp_fatal(const char* why) {
    jkp_log("FATAL %s", why);
    exit(3);
}
// All of the program's memory (the linker sends its calls here), to see what the badge needs.
static uint32_t s_heap, s_heap_most;
void*           __real_malloc(size_t size);
void*           __real_calloc(size_t n, size_t size);
void*           __real_realloc(void* p, size_t size);
void*           __real_aligned_alloc(size_t align, size_t size);
void            __real_free(void* p);
void            heap_start(void); // heap.c: who holds it
void            heap_note(void* p, size_t size);
void            heap_forget(void* p);
void            heap_report(void);
static void*    count(void* p) {
    if (p) s_heap += malloc_usable_size(p) + 8, heap_note(p, malloc_usable_size(p) + 8);
    if (s_heap > s_heap_most) s_heap_most = s_heap;
    return p;
}
static void uncount(void* p) {
    if (p) s_heap -= malloc_usable_size(p) + 8, heap_forget(p);
}
void* __wrap_malloc(size_t size) { return count(__real_malloc(size)); }
void* __wrap_calloc(size_t n, size_t size) { return count(__real_calloc(n, size)); }
void* __wrap_aligned_alloc(size_t align, size_t size) { return count(__real_aligned_alloc(align, size)); }
void* __wrap_realloc(void* p, size_t size) {
    uncount(p);
    return count(__real_realloc(p, size));
}
void __wrap_free(void* p) {
    uncount(p);
    __real_free(p);
}
void jkp_heap(uint32_t* used, uint32_t* peak) {
    *used       = s_heap;
    *peak       = s_heap_most;
    s_heap_most = s_heap;
    heap_report();
}
void* jkp_fast_alloc(size_t size, const char* what) { return calloc(1, size); }
void  jkp_show(const uint8_t* pixels, int width, int height, const uint8_t* rgb) {
    for (int i = 0; i < width * height; i++) s_checksum = (s_checksum ^ pixels[i]) * 16777619u;
    for (int i = 0; i < 768; i++) s_checksum = (s_checksum ^ rgb[i]) * 16777619u;
    s_pictures++;
}
void jkp_rest(int ms) {}
void jkp_shot(const char* name, const uint8_t* pixels, int width, int height, const uint8_t* rgb) {
    char path[512];
    snprintf(path, sizeof(path), "%s.ppm", name);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", width, height);
    for (int i = 0; i < width * height; i++) fwrite(rgb + 3 * pixels[i], 1, 3, f);
    fclose(f);
}

void jkp_show_menu(const uint8_t* pixels, int height, const uint8_t* rgb) {
    char name[24];
    snprintf(name, sizeof(name), "menu%04d", s_menu_pictures++);
    if (s_write_menus) jkp_shot(name, pixels, JKP_MENU_WIDTH, height, rgb);
}
bool jkp_event_next(jkp_event_t* out) { return jkp_script_event(out); }

int main(int argc, char** argv) {
    if (argc < 3) return fprintf(stderr, "jediknight <data folder> <script> [level] [WxH] [ms a picture]\n"), 2;
    s_write_menus = getenv("JKP_MENUS") != NULL;
    heap_start();
    static char script[65536];
    FILE*       f = fopen(argv[2], "rb");
    if (!f) return perror(argv[2]), 2;
    script[fread(script, 1, sizeof(script) - 1, f)] = 0;
    fclose(f);
    jkp_config_t config = {.folder = argv[1], .episode = "JK1", .level = argc > 3 ? argv[3] : "01narshadda.jkl",
                           .script = script, .width = 320, .height = 200, .step_ms = 33};
    if (!strcmp(config.level, "none")) config.level = NULL;
    if (argc > 4) sscanf(argv[4], "%dx%d", &config.width, &config.height);
    if (argc > 5) config.step_ms = atoi(argv[5]);
    static char missing[1024];
    char goo[512];
    snprintf(goo, sizeof(goo), "%s/resource/JKMRES.GOO", config.folder);
    if (access(goo, R_OK) == 0) config.mots = true, config.episode = "JKM";
    if (jkp_missing_data(config.folder, config.mots, missing, sizeof(missing))) jkp_fatal(missing);
    config.trace   = getenv("JKP_TRACE") != NULL;
    config.players = getenv("JKP_PLAYERS");
    int result = jkp_engine_run(&config);
    jkp_sound_end();
#ifdef JKP_CHECK_PARSE
    extern uint32_t jkp_text_sum, jkp_text_count;
    jkp_log("TEXT %u lines, sum %08x", (unsigned)jkp_text_count, (unsigned)jkp_text_sum);
#endif
    jkp_log("END pictures %d checksum %08x, menu pictures %d", s_pictures, s_checksum, s_menu_pictures);
    fflush(stdout);
    _Exit(result);
}
