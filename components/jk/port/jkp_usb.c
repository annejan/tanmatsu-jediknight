// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A USB mouse and a USB game controller through tpk_badge_hid, which keeps
// how far the mouse moved and where the sticks are. What changed since the
// last look becomes events. USB keyboards go into the BSP's input queue
// (jkp_keys.c). From tanmatsu-darkforces (df_usb.c).
#include <string.h>

#include "badge_hid_host.h"
#include "bsp/input.h"
#include "bsp/power.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "jkp_port.h"
#include "jkp_tanmatsu.h"

static const char TAG[] = "jkp-usb";

static volatile bool started;

static void start_task(void* arg) {
    (void)arg;
    // Let the game get through its start first.
    vTaskDelay(pdMS_TO_TICKS(3000));
    esp_err_t err = bsp_power_set_usb_host_boost_enabled(true);
    if (err == ESP_OK) {
        QueueHandle_t queue = NULL;
        bsp_input_get_queue(&queue);
        err = badge_hid_init(queue);
        if (err != ESP_OK) bsp_power_set_usb_host_boost_enabled(false);
    }
    if (err == ESP_OK) {
        started = true;
        ESP_LOGI(TAG, "USB host started");
    } else {
        ESP_LOGW(TAG, "USB host failed: %s", esp_err_to_name(err));
    }
    vTaskDelete(NULL);
}

void jkp_usb_start(void) { xTaskCreatePinnedToCore(start_task, "jkp-usb", 4096, NULL, 4, NULL, 1); }

void jkp_usb_stop(void) {
    if (!started) return;
    started = false;
    if (badge_hid_deinit() == ESP_OK) bsp_power_set_usb_host_boost_enabled(false);
}

// One look at the devices makes 6 + 2 of the mouse and 3 x 17 + 4 of the
// controller at most; the next look is when all of them are taken.
static jkp_event_t events[64];
static int         count, taken;

static void put(jkp_event_t event) {
    if (count < 64) events[count++] = event;
}

static int16_t limit(int v) { return v > 32767 ? 32767 : v < -32767 ? -32767 : v; }

static void look_at_mouse(const badge_hid_state_t* state) {
    static int     x, y, scroll;
    static bool    seen;
    static uint8_t before;
    if (!state->mouse_seen) return;
    if (!seen) {
        seen   = true;
        x      = state->mouse_x;
        y      = state->mouse_y;
        scroll = state->mouse_scroll;
    }
    if (state->mouse_x != x || state->mouse_y != y)
        put((jkp_event_t){.kind = JKP_EV_MOUSE_MOVE, .x = limit(state->mouse_x - x), .y = limit(state->mouse_y - y)});
    if (state->mouse_scroll != scroll) put((jkp_event_t){.kind = JKP_EV_WHEEL, .y = limit(state->mouse_scroll - scroll)});
    const uint8_t now     = state->mouse.buttons.val & 7;
    const uint8_t changed = (state->mouse_pressed | state->mouse_released) & 7;
    // Down and up again since the last look: the other state first.
    const uint8_t missed = changed & (uint8_t) ~(now ^ before);
    for (int i = 0; i < 3; i++) {
        const bool was = before >> i & 1, is = now >> i & 1;
        if (missed >> i & 1) {
            put((jkp_event_t){.kind = JKP_EV_MOUSE_BUTTON, .code = i, .down = !was});
            put((jkp_event_t){.kind = JKP_EV_MOUSE_BUTTON, .code = i, .down = was});
        } else if (was != is) put((jkp_event_t){.kind = JKP_EV_MOUSE_BUTTON, .code = i, .down = is});
    }
    before = now;
    x      = state->mouse_x;
    y      = state->mouse_y;
    scroll = state->mouse_scroll;
}

// Down and up again since the last look: the state has those only by the
// controller's own numbers. The name of a number is known after the first
// time that it was seen down alone.
static void missed_taps(const badge_hid_state_t* state, uint32_t before, uint32_t now) {
    static uint32_t name_of[32], own_before;
    const uint32_t  own = state->gamepad.usage_buttons, fresh = own & ~own_before, named = now & ~before;
    const uint32_t  missed = state->gamepad_pressed & ~own & ~own_before;
    own_before = own;
    if (!state->gamepad_seen) memset(name_of, 0, sizeof(name_of)); // the next one can have other numbers
    if (__builtin_popcount(fresh) == 1 && __builtin_popcount(named) == 1) name_of[__builtin_ctz(fresh)] = named;
    uint32_t taps = 0;
    for (int i = 0; i < 32; i++)
        if (missed >> i & 1) taps |= name_of[i];
    taps &= ~(now | before);
    for (int i = 0; i < JKP_PAD_BUTTONS; i++) {
        if (!(taps >> i & 1)) continue;
        put((jkp_event_t){.kind = JKP_EV_PAD_BUTTON, .code = i, .down = true});
        put((jkp_event_t){.kind = JKP_EV_PAD_BUTTON, .code = i, .down = false});
    }
}

static void look_at_pad(const badge_hid_state_t* state) {
    static uint32_t buttons;
    static int16_t  axes[JKP_PAD_AXES];
    uint32_t        now               = 0;  // unplugged: everything is up
    int16_t         at[JKP_PAD_AXES] = {0};
    // Not device_connected: that is false after any device was unplugged.
    if (state->gamepad_seen) {
        const gamepad_report_t* g = &state->gamepad;
        if (!g->valid) return;
        at[JKP_PAD_LX] = limit((g->lx - 128) * 258);
        at[JKP_PAD_LY] = limit((g->ly - 128) * 258);
        at[JKP_PAD_RX] = limit((g->rx - 128) * 258);
        at[JKP_PAD_RY] = limit((g->ry - 128) * 258);
        // A trigger is down at a third and up at a fifth.
        const int  lt_on = buttons >> JKP_PAD_LT & 1 ? 51 : 85, rt_on = buttons >> JKP_PAD_RT & 1 ? 51 : 85;
        const bool lt = g->lt ? g->lt > lt_on : g->buttons.l2, rt = g->rt ? g->rt > rt_on : g->buttons.r2;
        now = (uint32_t)g->buttons.a << JKP_PAD_A | (uint32_t)g->buttons.b << JKP_PAD_B | (uint32_t)g->buttons.x << JKP_PAD_X |
              (uint32_t)g->buttons.y << JKP_PAD_Y | (uint32_t)g->buttons.select << JKP_PAD_BACK |
              (uint32_t)g->buttons.home << JKP_PAD_GUIDE | (uint32_t)g->buttons.start << JKP_PAD_START |
              (uint32_t)g->buttons.l3 << JKP_PAD_L3 | (uint32_t)g->buttons.r3 << JKP_PAD_R3 |
              (uint32_t)g->buttons.l1 << JKP_PAD_LB | (uint32_t)g->buttons.r1 << JKP_PAD_RB | (uint32_t)g->dpad_up << JKP_PAD_UP |
              (uint32_t)g->dpad_down << JKP_PAD_DOWN | (uint32_t)g->dpad_left << JKP_PAD_LEFT |
              (uint32_t)g->dpad_right << JKP_PAD_RIGHT | (uint32_t)lt << JKP_PAD_LT | (uint32_t)rt << JKP_PAD_RT;
    }
    missed_taps(state, buttons, now);
    for (int i = 0; i < JKP_PAD_AXES; i++) {
        if (at[i] != axes[i]) put((jkp_event_t){.kind = JKP_EV_PAD_AXIS, .code = i, .x = at[i]});
        axes[i] = at[i];
    }
    for (int i = 0; i < JKP_PAD_BUTTONS; i++)
        if ((now ^ buttons) >> i & 1) put((jkp_event_t){.kind = JKP_EV_PAD_BUTTON, .code = i, .down = now >> i & 1});
    buttons = now;
}

static void look(void) {
    static uint32_t   sequence;
    static bool       connected;
    badge_hid_state_t state;
    badge_hid_get_state(&state);
    if (state.sequence == sequence && state.device_connected == connected) return;
    // Again, now with the presses and releases, which this clears.
    badge_hid_take_state(&state, true, true);
    if (state.device_connected && !connected) ESP_LOGI(TAG, "Connected: %s %s (%s)", state.manufacturer, state.product, state.protocol);
    sequence  = state.sequence;
    connected = state.device_connected;
    look_at_mouse(&state);
    look_at_pad(&state);
}

bool jkp_usb_next(jkp_event_t* out) {
    if (!started) return false;
    if (taken == count) {
        taken = count = 0;
        look();
        if (count == 0) return false;
    }
    *out = events[taken++];
    return true;
}
