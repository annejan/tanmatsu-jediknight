// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#pragma once
#include <stdbool.h>
#include <stdint.h>
void           jkp_screenshot(const char* name);
bool           jkp_play_command(const char* command, const char* arg); // script: weapons, powers, things (jkp_play.c)
void jkp_seen_report(const char* label); // jkp_seen.c
