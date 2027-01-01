// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Jedi Knight (OpenJKDF2) for the Tanmatsu: brings up the badge,
// reports a crash of the previous run, mounts the SD card and hands over to
// the game (components/jk). From tanmatsu-darkforces's main.c (974522a).
//
// The order is the port kit's (examples/minimal/main/main.c): the crash
// record first, then the SD log, the build stamp and the report. A run after
// a crash only reports it and goes back to the launcher. The screens are
// tanmatsu-shadowwarrior's (main/main.c, 11e5f4c): a message closes on a key
// press only.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "bsp/device.h"
#include "bsp/display.h"
#include "bsp/input.h"
#include "bsp/storage.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "jkp_port.h"
#include "jkp_tanmatsu.h"
#include "message.h"
#include "nvs_flash.h"
#include "pax_gfx.h"
#include "tpk_audio.h"
#include "tpk_crashlog.h"
#include "tpk_sdlog.h"

static const char TAG[]   = "main";
static const char TITLE[] = "Jedi Knight / Mysteries of the Sith";

// A message on the whole panel. Only before the game owns the display.
static void show_screen(const char* title, const char* message, const char* footer) {
    pax_buf_t                  fb     = {0};
    size_t                     h_res  = 0, v_res = 0;
    bsp_display_color_format_t format = 0;
    bsp_display_endianness_t   endian = 0;
    if (bsp_display_get_parameters(&h_res, &v_res, &format, &endian) != ESP_OK) {
        return;
    }
    pax_buf_init(&fb, NULL, h_res, v_res, PAX_BUF_16_565RGB);
    pax_buf_reversed(&fb, endian == BSP_DISPLAY_ENDIAN_BIG);
    switch (bsp_display_get_default_rotation()) {
        case BSP_DISPLAY_ROTATION_90:
            pax_buf_set_orientation(&fb, PAX_O_ROT_CCW);
            break;
        case BSP_DISPLAY_ROTATION_180:
            pax_buf_set_orientation(&fb, PAX_O_ROT_HALF);
            break;
        case BSP_DISPLAY_ROTATION_270:
            pax_buf_set_orientation(&fb, PAX_O_ROT_CW);
            break;
        default:
            break;
    }
    message_draw(&fb, title, message, footer);
    bsp_display_blit(0, 0, h_res, v_res, pax_buf_get_pixels(&fb));
    bsp_display_wait(UINT32_MAX);
    pax_buf_destroy(&fb);
}

// Shows a message until a key goes down, then returns to the launcher.
static void fatal_message(const char* message) {
    ESP_LOGE(TAG, "%s", message);
    tpk_sdlog_flush();
    show_screen(TITLE, message, "Press any key to return to the launcher");
    QueueHandle_t queue = NULL;
    if (bsp_input_get_queue(&queue) == ESP_OK) {
        // A key that was down when the game stopped is released about now:
        // that is not an answer. A mouse sends no scancodes.
        vTaskDelay(pdMS_TO_TICKS(500));
        xQueueReset(queue);
        bsp_input_event_t event;
        while (xQueueReceive(queue, &event, portMAX_DELAY) == pdTRUE) {
            if (event.type == INPUT_EVENT_TYPE_SCANCODE &&
                (event.args_scancode.scancode & BSP_INPUT_SCANCODE_RELEASE_MODIFIER) == 0) {
                break;
            }
            if (event.type == INPUT_EVENT_TYPE_ACTION && event.args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON &&
                event.args_action.state) {
                break;
            }
        }
    }
    tpk_sdlog_stop();
    bsp_device_restart_to_launcher();
}

// The engine keeps its archives open. The BSP owns the SD card. A card that was busy in the launcher a moment ago
// can need a second try.
static esp_err_t mount_sd_card(void) {
    esp_err_t err = ESP_FAIL;
    for (int attempt = 0; attempt < 3; attempt++) {
        err = bsp_storage_mount_advanced(BSP_STORAGE_TYPE_SDCARD, JKP_SD_MOUNT, 20, false);
        if (err == ESP_OK) {
            return ESP_OK;
        }
        ESP_LOGW(TAG, "SD mount attempt %d failed: %s", attempt + 1, esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(300));
    }
    return err;
}

void app_main(void) {
    const bool crashed = tpk_crashlog_pending();

    // Never erase NVS here: the launcher's settings (WiFi) live in it.
    nvs_flash_init();

    const bsp_configuration_t bsp_configuration = {
        .display =
            {
                .requested_color_format = BSP_DISPLAY_COLOR_FORMAT_16_565RGB,
                .num_fbs                = 2,  // the PPA draws into one while the other is on screen
            },
    };
    esp_err_t res = bsp_device_initialize(&bsp_configuration);
    if (res != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize the BSP: %s", esp_err_to_name(res));
        bsp_device_restart_to_launcher();
        return;
    }

    // The volume that the player set in the launcher. One that they set in the
    // game comes later, with its settings (jkp_audio_tanmatsu.c). Here
    // and not in the game's task: it reads the flash chip, which a task with its
    // stack in PSRAM must not do.
    tpk_audio_set_volume(tpk_audio_launcher_volume());

    if (mount_sd_card() != ESP_OK) {
        if (crashed) {
            bsp_device_restart_to_launcher();
        }
        fatal_message("No SD card found.\n\nThe files of Jedi Knight go into the folder /jediknight on\nthe card, those of Mysteries of the Sith into\n/jediknight-mots.");
        return;
    }

#ifndef JKP_RELEASE
    // No serial console on the Tanmatsu: the log goes to the card.
    static char log_file[64], old_log_file[64];
    snprintf(log_file, sizeof(log_file), "%s", jkp_app_file("jediknight-log.txt"));
    snprintf(old_log_file, sizeof(old_log_file), "%s", jkp_app_file("jediknight-log.old.txt"));
    tpk_sdlog_start(log_file, old_log_file);
#endif
#ifdef JKP_TEST
    esp_log_level_set("*", ESP_LOG_INFO);
#endif
    esp_log_level_set("BADGE_HID_HOST", ESP_LOG_WARN);  // a line for each report of a controller

    // The build stamp changes at every link: it names the build of this log.
    const esp_app_desc_t* app = esp_app_get_description();
    char                  elf[17];
    esp_app_get_elf_sha256(elf, sizeof(elf));
    ESP_LOGI(TAG, "Jedi Knight for Tanmatsu %s, ELF %s", app->version, elf);

    // A crash early in start-up must not take its own report with it.
    tpk_crashlog_report();
    tpk_crashlog_report_stall();
    tpk_sdlog_flush();
    if (crashed) {
        // This run only reports the crash of the previous one.
        tpk_sdlog_stop();
        bsp_device_restart_to_launcher();
        return;
    }

    jkp_data_t data[2];
    if (jkp_data_look(JKP_SD_MOUNT, data) == 0) {
        enum { ROOM = 1400 };
        char* missing = malloc(ROOM);  // in PSRAM; internal RAM is for the game
        if (missing != NULL) jkp_data_text(data, missing, ROOM);
        fatal_message(missing != NULL ? missing : "Game data not found.");
        return;
    }

    // With files of both, the choice between them is the first screen.
    const char* only = data[JKP_GAME_MOTS].state == JKP_DATA_NONE ? "Jedi Knight: Dark Forces II (OpenJKDF2)"
                       : data[JKP_GAME_JK].state == JKP_DATA_NONE ? "Mysteries of the Sith (OpenJKDF2)"
                                                                  : NULL;
    if (only != NULL) show_screen(only, "Loading...", "Power button: leave the game");
    tpk_sdlog_flush();
    jkp_tanmatsu_start(fatal_message, data);
}
