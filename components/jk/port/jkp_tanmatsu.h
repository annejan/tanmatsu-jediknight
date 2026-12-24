// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "jkp_port.h"

#define JKP_SD_MOUNT "/sd"
/// The game's folder as the player sees it on the card.
#define JKP_FOLDER   "/jediknight"
#define JKP_GAME_DIR JKP_SD_MOUNT JKP_FOLDER

/// Shows a message, waits for a key and goes back to the launcher.
typedef void (*jkp_fatal_fn)(const char* message);

/// Start the game on a task of its own. Returns at once.
void jkp_tanmatsu_start(jkp_fatal_fn fatal);

/// The power button: the game stops and saves its settings, then the
/// launcher. A second press does not wait for the game.
void jkp_tanmatsu_leave(void);

// jkp_keys.c, jkp_usb.c
void jkp_keys_start(void);
void jkp_keys_stop(void);
void jkp_usb_start(void);
void jkp_usb_stop(void);
bool jkp_keys_next(jkp_event_t* out);  // false when there is none
bool jkp_usb_next(jkp_event_t* out);
