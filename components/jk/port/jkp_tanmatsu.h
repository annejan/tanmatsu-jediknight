// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#define JKP_SD_MOUNT "/sd"
/// The game's folder as the player sees it on the card.
#define JKP_FOLDER   "/jediknight"
#define JKP_GAME_DIR JKP_SD_MOUNT JKP_FOLDER

/// Shows a message, waits for a key and goes back to the launcher.
typedef void (*jkp_fatal_fn)(const char* message);

/// Start the game on a task of its own. Returns at once.
void jkp_tanmatsu_start(jkp_fatal_fn fatal);
