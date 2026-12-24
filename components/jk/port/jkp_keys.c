// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The badge's keys, and a USB keyboard's, for jkp_input.c. From
// tanmatsu-darkforces (df_keys.c). The badge has no F7 to F12, Page Up, Page
// Down, Home, End, Delete or Caps Lock: Fn makes them.
//
//   Fn + F1..F6        F7..F12
//   Fn + Up, Down      Page Up, Page Down
//   Fn + Left, Right   Home, End
//   Fn + Backspace     Delete
//   Fn + C             Caps Lock
//
// The three space bars come as navigation events. The volume keys change the
// volume; the power button leaves.
#include <stdatomic.h>
#include <string.h>

#include "bsp/input.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "jkp_port.h"
#include "jkp_tanmatsu.h"

typedef struct {
    uint8_t key;  // DIK_ code
    bool    down;
} key_event_small_t;

static QueueHandle_t bsp_queue, game_queue;
static atomic_bool   lost;

// The part with the sound makes the real one.
void __attribute__((weak)) jkp_volume_step(int direction) { (void)direction; }

static void send(uint8_t key, bool down) {
    const key_event_small_t event = {key, down};
    if (key != 0 && xQueueSend(game_queue, &event, 0) != pdTRUE) atomic_store(&lost, true);
}

// DirectInput's codes are the BSP's PC scancodes (set 1); the 0xe0 before a
// code is bit 7 there. 0: not a key for the game.
static uint8_t dik_of(uint32_t code) {
    switch (code) {
        case BSP_INPUT_SCANCODE_SPACE: return 0;  // comes as a navigation event, also from a USB keyboard
        case BSP_INPUT_SCANCODE_ESCAPED_GREY_KPSLASH: return 0xB5;
        case BSP_INPUT_SCANCODE_ESCAPED_FAKE_LSHIFT:
        case BSP_INPUT_SCANCODE_ESCAPED_FAKE_RSHIFT: return 0;
        default: break;
    }
    if (code < 0x80) return code;
    return (code & 0xff80) == 0xe000 ? 0x80 | (code & 0x7f) : 0;
}

static uint8_t with_fn(uint8_t dik) {
    static const uint8_t keys[][2] = {
        {0x3B, 0x41}, {0x3C, 0x42}, {0x3D, 0x43}, {0x3E, 0x44}, {0x3F, 0x57}, {0x40, 0x58},  // F1..F6: F7..F12
        {0xC8, 0xC9}, {0xD0, 0xD1}, {0xCB, 0xC7}, {0xCD, 0xCF},                              // arrows
        {0x0E, 0xD3}, {0x2E, 0x3A},                                                          // Backspace, C
    };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); i++)
        if (keys[i][0] == dik) return keys[i][1];
    return dik;
}

static void on_scancode(uint32_t code) {
    // What each key sent when it went down: it lets go of the same, whatever
    // Fn does meanwhile.
    static uint8_t sent[256];
    static bool    fn;
    const bool     down = (code & BSP_INPUT_SCANCODE_RELEASE_MODIFIER) == 0;
    code &= ~(uint32_t)BSP_INPUT_SCANCODE_RELEASE_MODIFIER;
    if (code == BSP_INPUT_SCANCODE_FN) {
        fn = down;
        return;
    }
    const uint8_t dik = dik_of(code);
    if (dik == 0) return;
    if (!down) {
        send(sent[dik], false);
        sent[dik] = 0;
    } else if (sent[dik] == 0) {  // else the keyboard's own repeat
        sent[dik] = fn ? with_fn(dik) : dik;
        send(sent[dik], true);
    }
}

static void on_navigation(const bsp_input_event_args_navigation_t* nav) {
    enum { SPACE = 0x39 };
    switch (nav->key) {
        case BSP_INPUT_NAVIGATION_KEY_SPACE_L: send(JKP_KEY_SPACE_LEFT, nav->state); break;
        case BSP_INPUT_NAVIGATION_KEY_SPACE_M: send(SPACE, nav->state); break;
        case BSP_INPUT_NAVIGATION_KEY_SPACE_R: send(JKP_KEY_SPACE_RIGHT, nav->state); break;
        case BSP_INPUT_NAVIGATION_KEY_VOLUME_UP:
            if (nav->state) jkp_volume_step(1);
            break;
        case BSP_INPUT_NAVIGATION_KEY_VOLUME_DOWN:
            if (nav->state) jkp_volume_step(-1);
            break;
        default: break;
    }
}

// The BSP's queue has 32 places and loses what does not fit: this task
// empties it at once, also while a level loads.
static void drain_task(void* arg) {
    (void)arg;
    bsp_input_event_t event;
    for (;;) {
        if (xQueueReceive(bsp_queue, &event, portMAX_DELAY) != pdTRUE) continue;
        switch (event.type) {
            case INPUT_EVENT_TYPE_SCANCODE: on_scancode(event.args_scancode.scancode); break;
            case INPUT_EVENT_TYPE_NAVIGATION: on_navigation(&event.args_navigation); break;
            case INPUT_EVENT_TYPE_ACTION:
                if (event.args_action.type == BSP_INPUT_ACTION_TYPE_POWER_BUTTON && event.args_action.state) jkp_tanmatsu_leave();
                break;
            default: break;
        }
    }
}

static TaskHandle_t task;

void jkp_keys_start(void) {
    game_queue = xQueueCreate(128, sizeof(key_event_small_t));  // 256 bytes of internal RAM
    if (game_queue != NULL && bsp_input_get_queue(&bsp_queue) == ESP_OK && bsp_queue != NULL)
        xTaskCreatePinnedToCore(drain_task, "jkp-keys", 4096, NULL, 6, &task, 1);
}

void jkp_keys_stop(void) {
    if (task != NULL && task != xTaskGetCurrentTaskHandle()) {
        vTaskDelete(task);
        task = NULL;
    }
}

bool jkp_keys_next(jkp_event_t* out) {
    static uint8_t held[32];  // one bit for each key: down for the game
    static int     letting_go = 256;
    if (game_queue == NULL) return false;
    if (atomic_exchange(&lost, false)) {
        // Nobody knows which key went up: let go of all of them.
        xQueueReset(game_queue);
        letting_go = 0;
    }
    for (; letting_go < 256; letting_go++) {
        if (!(held[letting_go >> 3] & (1 << (letting_go & 7)))) continue;
        held[letting_go >> 3] &= ~(1 << (letting_go & 7));
        *out = (jkp_event_t){.kind = JKP_EV_KEY, .down = false, .code = letting_go++};
        return true;
    }
    key_event_small_t event;
    if (xQueueReceive(game_queue, &event, 0) != pdTRUE) return false;
    if (event.down) held[event.key >> 3] |= 1 << (event.key & 7);
    else held[event.key >> 3] &= ~(1 << (event.key & 7));
    *out = (jkp_event_t){.kind = JKP_EV_KEY, .down = event.down, .code = event.key};
    return true;
}
