// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The parts of jkp_files.c and jkp_json.c that only the port's own files use.
// What the patched engine files call is in jkp_port.h.
#pragma once
#include "jkp_port.h"

typedef struct {
    uint32_t opens, reads;
    uint64_t bytes, us;
} jkp_file_stats_t;
extern jkp_file_stats_t jkp_file_stats;

// Writes a new file, reads it back, then takes the place of the old one.
// False: the old file is still there. `path` is a full path.
bool jkp_file_replace(const char* path, const void* data, uint32_t size);

// A whole file in memory, with two zero bytes behind it; free() it. NULL: not there, or it could not be read.
uint8_t* jkp_file_load(const char* path, uint32_t* size);
