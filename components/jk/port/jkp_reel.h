// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Between the film player (jkp_film.c) and its two decoders: jkp_smk.c for the
// films of Jedi Knight, jkp_san.c for those of Mysteries of the Sith. A
// decoder's own structure begins with a jkp_reel_t.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct jkp_reel jkp_reel_t;
struct jkp_reel {
    int      width, height, pictures;
    uint32_t us;             // for each picture
    int      rate, channels; // rate 0: no sound
    uint8_t  palette[768];   // r g b, of the last picture
    uint32_t text;           // the number of its subtitle; 0: none
    // The player's: takes the sound that came with a picture, in one or more calls.
    void (*heard)(const int16_t* sound, int frames, int channels);
    // Decodes the next picture. A picture is made from the one before it: the
    // same memory each time, unchanged, and none can be left out. False: the
    // end, or a bad file.
    bool (*next)(jkp_reel_t* reel, uint8_t* picture, int pitch);
    // While there is time: reads one piece of the file. False: nothing to do. May be NULL.
    bool (*ahead)(jkp_reel_t* reel);
    void (*close)(jkp_reel_t* reel);
};

// NULL: no film that plays here.
jkp_reel_t* jkp_smk_open(const char* path);
jkp_reel_t* jkp_san_open(const char* path);

// --- The file: whole blocks of the card, in memory that the card can write to ---

#define JKP_READER_BLOCK 4096
#define JKP_READER_READ  (64 * 1024)

typedef struct {
    int      file;
    uint8_t* memory;
    size_t   size;     // of memory
    size_t   from, to; // bytes that are there and not used yet
    bool     ended;    // the file has no more
} jkp_reader_t;

uint8_t* jkp_reader_take(jkp_reader_t* r, size_t want);  // the next bytes in one piece, or NULL
bool     jkp_reader_ahead(jkp_reader_t* r, size_t want); // one read, when fewer bytes than that are there
