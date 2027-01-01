// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The sound's machine side on the badge. The mixer runs in tpk_audio's task
// (core 1, priority 10), the worker in one of its own (core 1, priority 3;
// its stack is in PSRAM). The game has core 0.
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "jkp_audio.h"
#include "jkp_port.h"
#include "tpk_audio.h"
#include "tpk_crashlog.h"

int wuRegistry_SaveInt(const char* name, int value);
int wuRegistry_GetInt(const char* name, int standard);

static const char TAG[] = "jkp-audio";

#define WORKER_STACK (24 * 1024)

static SemaphoreHandle_t s_lock; // a mutex: the worker is raised when the mixer waits for it
static StaticSemaphore_t s_lock_memory;
static TaskHandle_t      s_worker;
static bool              s_on;
static volatile uint32_t s_mixer_left;
static volatile uint32_t s_blocks, s_us, s_worst_us;

void* jkp_big_alloc(size_t size) { return heap_caps_aligned_calloc(128, 1, size, MALLOC_CAP_SPIRAM); }
void  jkp_big_free(void* p) { heap_caps_free(p); }

// The film is stopped before the first start of the sound, too.
void jkp_audio_lock(void) {
    if (s_lock) xSemaphoreTake(s_lock, portMAX_DELAY);
}
void jkp_audio_unlock(void) {
    if (s_lock) xSemaphoreGive(s_lock);
}
void jkp_audio_wake(void) {
    if (s_worker) xTaskNotifyGive(s_worker);
}
void jkp_nap(void) {
    tpk_crashlog_progress(); // a film that is paused does not hang
    vTaskDelay(pdMS_TO_TICKS(4) ? pdMS_TO_TICKS(4) : 1);
}

static void fill(int16_t* samples, int frames) {
    const int64_t before = esp_timer_get_time();
    jkp_audio_fill(samples);
    const uint32_t took = (uint32_t)(esp_timer_get_time() - before);
    if (took > s_worst_us) s_worst_us = took;
    s_us += took;
    if (!(s_blocks++ & 1023)) s_mixer_left = uxTaskGetStackHighWaterMark(NULL);
}

static void worker(void* arg) {
    for (;;) {
        // The ring of the music holds 1.5 s: looking 20 times a second is enough.
        if (!jkp_audio_work()) ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(50));
        // Written here: the mixer's stack is too small for the log.
        if (s_blocks >= 30 * JKP_RATE / JKP_BLOCK) {
            ESP_LOGI(TAG, "mixer: %u us for a block of %d us, at most %u; stacks: %u and %u bytes left", (unsigned)(s_us / s_blocks),
                     (int)(JKP_BLOCK * 1000000LL / JKP_RATE), (unsigned)s_worst_us, (unsigned)s_mixer_left,
                     (unsigned)uxTaskGetStackHighWaterMark(NULL));
            s_blocks = s_us = s_worst_us = 0;
        }
    }
}

bool jkp_audio_start(void) {
    if (s_on) return true;
    _Static_assert(CONFIG_TPK_AUDIO_BLOCK_FRAMES == JKP_BLOCK && CONFIG_TPK_AUDIO_SAMPLE_RATE == JKP_RATE, "tpk_audio");
    s_lock = xSemaphoreCreateMutexStatic(&s_lock_memory);
    if (xTaskCreatePinnedToCoreWithCaps(worker, "jkp-worker", WORKER_STACK, NULL, 3, &s_worker, 1,
                                        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        ESP_LOGE(TAG, "No memory for the worker");
        s_worker = NULL;
        return false;
    }
    const esp_err_t error = tpk_audio_start(fill);
    if (error != ESP_OK) ESP_LOGE(TAG, "No sound: %s", esp_err_to_name(error));
    s_on = true; // without a codec the game goes on: sounds that never end are the engine's to stop
    ESP_LOGI(TAG, "Sound on; internal %u free", (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    return true;
}

// Before the restart to the launcher: the codec would repeat the last block.
void jkp_audio_stop(void) {
    if (!s_on) return;
    tpk_audio_stop();
    jkp_sound_report();
}

// The volume keys come from the key task; the settings belong to the game's.
static volatile int s_volume = -1, s_saved_volume = -1; // -1: not read yet

void jkp_volume_step(int direction) {
    if (!s_on || s_volume < 0) return;
    tpk_audio_set_volume(tpk_audio_get_volume() + 5 * direction);
    s_volume = tpk_audio_get_volume();
}
void jkp_sound_turn(void) {
    if (!s_on) return;
    if (s_saved_volume < 0) {
        // "playerVolume" is what the player set with the volume keys, -1: nothing, then the launcher's stays (main.c).
        // 0.1.0 had "speakerVolume", and reading it wrote its own 100 there: only another value is the player's.
        int saved = wuRegistry_GetInt("playerVolume", -1);
        int old   = saved < 0 ? wuRegistry_GetInt("speakerVolume", 100) : 100;
        if (saved < 0 && old != 100) saved = old;
        if (saved >= 0) tpk_audio_set_volume(saved);
        s_volume = s_saved_volume = tpk_audio_get_volume(); // from here on the keys work
    }
    if (s_volume != s_saved_volume) wuRegistry_SaveInt("playerVolume", s_saved_volume = s_volume);
}
void jkp_sound_end(void) {}
