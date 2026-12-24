// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Smacker films (SMK2), read from the card in pieces. The game's films are
// 640x300, 15 pictures a second, 22050 Hz stereo, up to 55 MB.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct jkp_smk jkp_smk_t;

typedef struct {
    int      width, height, pictures;
    uint32_t us;              // for each picture
    int      rate, channels;  // rate 0: no sound
    int      most_sound;      // frames of sound with one picture, at most
} jkp_smk_info_t;

jkp_smk_t*            jkp_smk_open(const char* path);  // NULL: no film that plays here
const jkp_smk_info_t* jkp_smk_info(const jkp_smk_t* smk);

// Decodes the next picture. A picture is made from the one before it: the
// same memory each time, and none can be left out. False: the end, or a bad file.
bool           jkp_smk_next(jkp_smk_t* smk, uint8_t* picture, int pitch);
const uint8_t* jkp_smk_palette(const jkp_smk_t* smk);                // 256 x r g b
const int16_t* jkp_smk_sound(const jkp_smk_t* smk, int* frames);     // that came with the picture
bool           jkp_smk_text(const jkp_smk_t* smk, uint32_t* number); // a new subtitle came with it
void           jkp_smk_close(jkp_smk_t* smk);
