// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "jkp_port.h"

#define JKP_SD_MOUNT "/sd"

/// The app's own files on the card, whichever game is played: the log, the
/// profile, autorun.txt and the pictures of a test. That is Jedi Knight's
/// folder, or that of Mysteries of the Sith when only that one is there. The
/// first call looks.
const char* jkp_app_dir(void);
/// `name` in that folder. Good until the next call.
const char* jkp_app_file(const char* name);

/// Shows a message, waits for a key and goes back to the launcher.
typedef void (*jkp_fatal_fn)(const char* message);

/// Start the game on a task of its own. Returns at once. With two games in
/// `data` the player chooses first.
void jkp_tanmatsu_start(jkp_fatal_fn fatal, const jkp_data_t data[2]);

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
