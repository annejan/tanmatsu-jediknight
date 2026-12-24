// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
#pragma once
#include <stdbool.h>
#include <stdint.h>
extern uint8_t jkp_keys[256]; // DirectInput key codes, 1 is down
void           jkp_screenshot(const char* name);
bool           jkp_min_command(const char* command, const char* arg); // jkp_input_min.c
