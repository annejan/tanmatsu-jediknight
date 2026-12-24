// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The port on a PC, without a window: a script plays, pictures go to files.
//     jediknight <data folder> <script> [level] [WxH] [ms a picture]
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "jkp_port.h"

static uint32_t s_checksum = 2166136261u;
static int      s_pictures;

int64_t jkp_clock_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000000LL + t.tv_nsec / 1000;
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
    _Exit(3);
}
void* jkp_fast_alloc(size_t size, const char* what) { return calloc(1, size); }
void  jkp_show(const uint8_t* pixels, int width, int height, const uint8_t* rgb) {
    for (int i = 0; i < width * height; i++) s_checksum = (s_checksum ^ pixels[i]) * 16777619u;
    for (int i = 0; i < 768; i++) s_checksum = (s_checksum ^ rgb[i]) * 16777619u;
    s_pictures++;
}
void jkp_shot(const char* name, const uint8_t* pixels, int width, int height, const uint8_t* rgb) {
    char path[512];
    snprintf(path, sizeof(path), "%s.ppm", name);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", width, height);
    for (int i = 0; i < width * height; i++) fwrite(rgb + 3 * pixels[i], 1, 3, f);
    fclose(f);
}

bool jkp_event_next(jkp_event_t* out) { return jkp_script_event(out); }

// Also when the engine calls exit(), from the loop of a menu.
static void end(void) { jkp_log("END pictures %d checksum %08x", s_pictures, s_checksum); }

int main(int argc, char** argv) {
    if (argc < 3) return fprintf(stderr, "jediknight <data folder> <script> [level] [WxH] [ms a picture]\n"), 2;
    static char script[65536];
    FILE*       f = fopen(argv[2], "rb");
    if (!f) return perror(argv[2]), 2;
    script[fread(script, 1, sizeof(script) - 1, f)] = 0;
    fclose(f);
    jkp_config_t config = {.folder = argv[1], .episode = "JK1", .level = argc > 3 ? argv[3] : "01narshadda.jkl",
                           .script = script, .width = 320, .height = 200, .step_ms = 33};
    if (argc > 4) sscanf(argv[4], "%dx%d", &config.width, &config.height);
    if (argc > 5) config.step_ms = atoi(argv[5]);
    config.trace = getenv("JKP_TRACE") != NULL;
    atexit(end);
    int result = jkp_engine_run(&config);
    end();
    _Exit(result);
}
