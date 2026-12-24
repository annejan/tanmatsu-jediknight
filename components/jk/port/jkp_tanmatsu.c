// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The machine side of the port on the badge: the game's task, the panel,
// the way out, the log. From tanmatsu-darkforces (df_tanmatsu.c, df_video.c,
// 974522a). Keys are in jkp_keys.c, mouse and controller in jkp_usb.c.
#include "jkp_tanmatsu.h"

#include <errno.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "bsp/device.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_memory_utils.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "jkp_port.h"
#include "tpk_crashlog.h"
#include "tpk_display.h"
#include "tpk_profiler.h"
#include "tpk_sdlog.h"

static const char TAG[] = "jediknight";

#define GAME_STACK (256 * 1024)  // in PSRAM

static TaskHandle_t game_task_handle;
static jkp_fatal_fn show_error;

const char* jkp_app_dir(void) {
    static char folder[40];
    struct stat info;
    if (folder[0]) return folder;
    snprintf(folder, sizeof(folder), JKP_SD_MOUNT "/%s", jkp_game_folder(JKP_GAME_MOTS));
    const bool mots = stat(folder, &info) == 0;
    char       jk[40];
    snprintf(jk, sizeof(jk), JKP_SD_MOUNT "/%s", jkp_game_folder(JKP_GAME_JK));
    if (stat(jk, &info) == 0 || !mots) {
        memcpy(folder, jk, sizeof(folder));
        mkdir(folder, 0777);
    }
    return folder;
}

const char* jkp_app_file(const char* name) {
    static char path[128];
    snprintf(path, sizeof(path), "%s/%s", jkp_app_dir(), name);
    return path;
}

static void __attribute__((noreturn)) quit_to_launcher(const char* error) {
    static atomic_flag quitting = ATOMIC_FLAG_INIT;
    if (atomic_flag_test_and_set(&quitting)) {
        for (;;) vTaskDelay(portMAX_DELAY);
    }
    tpk_crashlog_pause(true);
    ESP_LOGI(TAG, "Quitting to the launcher");
    jkp_files_close();
    jkp_audio_stop();
#ifndef JKP_RELEASE
    tpk_profiler_stop(jkp_app_file("jediknight-profile.bin"));
#endif
    tpk_display_present_wait_ms(500);
    // The message and the launcher read the badge's keys themselves.
    jkp_keys_stop();
    jkp_usb_stop();
    tpk_sdlog_flush();
    if (error != NULL && show_error != NULL) show_error(error);  // waits for a key
    tpk_sdlog_stop();
    bsp_device_restart_to_launcher();
    for (;;) vTaskDelay(portMAX_DELAY);
}

void __wrap_exit(int status) {
    ESP_LOGI(TAG, "exit(%d)", status);
    quit_to_launcher(NULL);
}

// Longer than the longest load of a level: only its end writes the new level's
// autosave, and then the settings. A second press does not wait.
#define LEAVE_TIMEOUT_MS 20000

static void leave_task(void* arg) {
    // A second press wakes this task early.
    ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(LEAVE_TIMEOUT_MS));
    ESP_LOGW(TAG, "Leaving without waiting for the game");
    quit_to_launcher(NULL);
}

void jkp_tanmatsu_leave(void) {
    static TaskHandle_t leaving;
    if (leaving != NULL) {
        xTaskNotifyGive(leaving);
        return;
    }
    ESP_LOGI(TAG, "Power button: the game stops");
    jkp_input_quit();
    // 8 KB: the quit flushes files and stops USB on this stack.
    xTaskCreatePinnedToCore(leave_task, "jkp-leave", 8192, NULL, 7, &leaving, 1);
}

bool jkp_event_next(jkp_event_t* out) { return jkp_keys_next(out) || jkp_usb_next(out) || jkp_script_event(out); }

int64_t jkp_clock_us(void) { return esp_timer_get_time(); }

void jkp_log(const char* fmt, ...) {
    char    line[400];
    va_list args;
    va_start(args, fmt);
    vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);
    ESP_LOGI(TAG, "%s", line);
}

static bool unattended;

void jkp_fatal(const char* why) {
    ESP_LOGE(TAG, "FATAL %s", why);
    quit_to_launcher(unattended ? NULL : why);
}

void* jkp_fast_alloc(size_t size, const char* what) {
    void* p = heap_caps_aligned_calloc(128, 1, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (p == NULL) p = heap_caps_aligned_calloc(128, 1, size, MALLOC_CAP_SPIRAM);
    ESP_LOGI(TAG, "%s: %u bytes in %s; internal %u free, largest %u", what, (unsigned)size,
             esp_ptr_internal(p) ? "internal RAM" : "PSRAM", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL));
    return p;
}

void jkp_heap(uint32_t* used, uint32_t* peak) {
    static bool started;
    size_t      total = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    *used             = total - heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    *peak             = started ? total - heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM) : *used;
    if (started) heap_caps_monitor_local_minimum_free_size_stop();
    started = heap_caps_monitor_local_minimum_free_size_start() == ESP_OK;
}

// --- The panel ---

#define MAX_WIDTH  400
#define MAX_HEIGHT 240

// One block in PSRAM: three pictures of the game, or one of a menu (640x480).
static uint16_t*          pictures[3];
static unsigned           next_picture;
static DRAM_ATTR uint16_t lut[256];
static int                shown_width, shown_height;

static void IRAM_ATTR __attribute__((noinline)) convert(uint16_t* restrict dst, const uint8_t* restrict src, uint32_t n) {
    const uint32_t* s = (const uint32_t*)src;
    uint32_t*       d = (uint32_t*)dst;
    for (uint32_t i = 0; i < n / 4; i++) {
        const uint32_t p = s[i];
        d[2 * i]         = lut[p & 0xff] | ((uint32_t)lut[(p >> 8) & 0xff] << 16);
        d[2 * i + 1]     = lut[(p >> 16) & 0xff] | ((uint32_t)lut[p >> 24] << 16);
    }
}

static void make_lut(const uint8_t* rgb) {
    for (int i = 0; i < 256; i++, rgb += 3) lut[i] = ((rgb[0] & 0xf8) << 8) | ((rgb[1] & 0xfc) << 3) | (rgb[2] >> 3);
}

void jkp_show(const uint8_t* pixels, int width, int height, const uint8_t* rgb) {
    tpk_crashlog_progress();
    if (width > MAX_WIDTH || height > MAX_HEIGHT || (width & 3)) return;
    static int shown_as = -1;
    if (width != shown_width || height != shown_height || jkp_picture != shown_as) {
        const bool stretched = jkp_picture == JKP_STRETCHED && width == 320;
        tpk_display_present_wait_ms(500);
        tpk_display_set_pixel_aspect(height != 200 ? 1.0f : stretched ? 0.96f : 1.2f); // 800x480 is 2.5 by 2.4
        shown_as = jkp_picture;
        tpk_display_set_picture_size(width, height);
        shown_width  = width;
        shown_height = height;
    }
    make_lut(rgb);
    for (;;) {
        for (int i = 0; i < 3; i++) {
            uint16_t* p = pictures[(next_picture + i) % 3];
            if (!tpk_display_picture_busy(p)) {
                next_picture = (next_picture + i + 1) % 3;
                convert(p, pixels, width * height);
                tpk_display_present_async(p);
                return;
            }
        }
        vTaskDelay(1);
    }
}

// Nothing is drawn while a menu waits, so one picture is enough: wait until
// the panel has the last one.
void jkp_show_menu(const uint8_t* pixels, int height, const uint8_t* rgb) {
    tpk_crashlog_progress();
    tpk_display_present_wait_ms(500);
    if (shown_width != JKP_MENU_WIDTH || shown_height != height) {
        tpk_display_set_pixel_aspect(1.0f);
        tpk_display_set_picture_size(JKP_MENU_WIDTH, height);
        shown_width  = JKP_MENU_WIDTH;
        shown_height = height;
    }
    make_lut(rgb);
    convert(pictures[0], pixels, JKP_MENU_WIDTH * height);
    tpk_display_present_async(pictures[0]);
}

// The choice of the game, before the first picture of a game.
uint16_t* jkp_picture_new(int width, int height) { return tpk_display_alloc_buffer(width, height); }
void      jkp_picture_free(uint16_t* picture) {
    tpk_display_present_wait_ms(500);
    heap_caps_free(picture);
}
void jkp_show_picture(const uint16_t* picture, int width, int height) {
    tpk_crashlog_progress();
    tpk_display_present_wait_ms(500);
    tpk_display_present_async_sized(picture, width, height, 0);
    tpk_display_present_wait_ms(500);
}

void jkp_rest(int ms) {
    tpk_crashlog_progress(); // a menu that waits does not hang
    vTaskDelay(pdMS_TO_TICKS(ms) + 1);
}

void jkp_shot(const char* name, const uint8_t* pixels, int width, int height, const uint8_t* rgb) {
    char path[128];
    snprintf(path, sizeof(path), "%s/%s.ppm", jkp_app_dir(), name);
    FILE* f = fopen(path, "wb");
    if (f == NULL) return;
    fprintf(f, "P6\n%d %d\n255\n", width, height);
    static uint8_t row[128 * 3];
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x += 128) { // a menu's line would take 2 KB of internal RAM
            int n = width - x < 128 ? width - x : 128;
            for (int i = 0; i < n; i++) memcpy(row + 3 * i, rgb + 3 * pixels[y * width + x + i], 3);
            fwrite(row, 3, n, f);
        }
    }
    fclose(f);
}

// --- Tasks ---

static jkp_data_t games[2];

#ifdef JKP_RELEASE
static char* read_script(void) { return NULL; } // test scripts are not for players
#else
static char* read_script(void) {
    FILE* f = fopen(jkp_app_file("autorun.txt"), "rb");
    if (f == NULL) return NULL;
    char*  text = calloc(1, 16384);
    size_t n    = fread(text, 1, 16383, f);
    fclose(f);
    // Renamed, so that the next start is a normal one.
    char done[128];
    snprintf(done, sizeof(done), "%s", jkp_app_file("autorun-done.txt"));
    remove(done);
    rename(jkp_app_file("autorun.txt"), done);
    ESP_LOGI(TAG, "Running autorun.txt, %u bytes", (unsigned)n);
    unattended = true;
    return text;
}
#endif

// The game of a test script's "set game", the only one there is, or the player's choice.
static int choose_game(const char* script) {
    int game = script ? jkp_script_game(script) : -1;
    if (game >= 0 && games[game].state != JKP_DATA_WHOLE) jkp_fatal("The files of the script's game are not on the SD card.");
    if (game >= 0) return game;
    if (script) return games[JKP_GAME_JK].state == JKP_DATA_WHOLE ? JKP_GAME_JK : JKP_GAME_MOTS;
    if (games[JKP_GAME_MOTS].state == JKP_DATA_NONE) return JKP_GAME_JK;
    if (games[JKP_GAME_JK].state == JKP_DATA_NONE) return JKP_GAME_MOTS;
    return jkp_choose(JKP_SD_MOUNT, games);
}

static void game_task(void* arg) {
    jkp_config_t config = {.width = 400, .height = 200, .step_ms = 0};
    config.script = read_script();
    const int game = choose_game(config.script);
    if (game < 0) quit_to_launcher(NULL);
    static char folder[40];
    snprintf(folder, sizeof(folder), JKP_SD_MOUNT "/%s", jkp_game_folder(game));
    ESP_LOGI(TAG, "The game is in %s", folder);
    config.folder  = folder;
    config.mots    = game == JKP_GAME_MOTS;
    config.episode = config.mots ? "JKM" : "JK1";
    if (config.script) config.players = "player-test";
    // Or its own "set level"; without a script: the menus.
    if (config.script) config.level = config.mots ? "s1l1_rebelbase.jkl" : "01narshadda.jkl";
    jkp_engine_run(&config);
    ESP_LOGI(TAG, "The game ended");
    quit_to_launcher(NULL);
}

static void alloc_failed(size_t size, uint32_t caps, const char* function) {
    static int lines;
    if (++lines <= 20) {
        ESP_LOGW(TAG, "Allocation of %u bytes (caps 0x%x) failed in %s; internal %u free, PSRAM %u free", (unsigned)size,
                 (unsigned)caps, function ? function : "?", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    }
}

#ifndef JKP_RELEASE
static void heartbeat_task(void* arg) {
    uint32_t last_shown = 0;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(4000));
        tpk_display_stats_t display;
        tpk_display_get_stats(&display);
        ESP_LOGI(TAG, "alive: %.1f shown/s; memory: internal %u free (least %u), PSRAM %u free, game stack %u left",
                 (float)(display.presented - last_shown) / 4.0f, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)uxTaskGetStackHighWaterMark(game_task_handle));
        last_shown = display.presented;
        tpk_sdlog_sync();
    }
}
#endif

void jkp_tanmatsu_start(jkp_fatal_fn fatal, const jkp_data_t data[2]) {
    show_error = fatal;
    memcpy(games, data, sizeof(games));
    heap_caps_register_failed_alloc_callback(alloc_failed);
    pictures[0] = tpk_display_alloc_buffer(JKP_MENU_WIDTH, JKP_MENU_HEIGHT);
    if (pictures[0] == NULL) quit_to_launcher("Not enough memory for the display.");
    _Static_assert(MAX_WIDTH * MAX_HEIGHT % 64 == 0 && 3 * MAX_WIDTH * MAX_HEIGHT <= JKP_MENU_WIDTH * JKP_MENU_HEIGHT,
                   "three aligned pictures in one of a menu");
    for (int i = 1; i < 3; i++) pictures[i] = pictures[0] + i * MAX_WIDTH * MAX_HEIGHT;
    tpk_display_init(320, 240);
    jkp_keys_start();
    jkp_usb_start();
    if (xTaskCreatePinnedToCoreWithCaps(game_task, "jkp-game", GAME_STACK, NULL, 5, &game_task_handle, 0,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        quit_to_launcher("Not enough memory to start the game.");
    }
#ifndef JKP_RELEASE
    xTaskCreatePinnedToCore(heartbeat_task, "jkp-heartbeat", 6144, NULL, 2, NULL, 1);
    tpk_profiler_start(game_task_handle, 0);
#endif
    tpk_crashlog_watch();
}
