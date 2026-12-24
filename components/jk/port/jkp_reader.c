// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The films' file, read from the card in whole blocks and never as a whole.
#include <string.h>
#include <unistd.h>

#include "jkp_reel.h"

#define BLOCK JKP_READER_BLOCK
#define READ  JKP_READER_READ

// What is left goes to the front, so that it ends where a block begins.
static void to_front(jkp_reader_t* r) {
    const size_t left = r->to - r->from, start = (BLOCK - left % BLOCK) % BLOCK;
    memmove(r->memory + start, r->memory + r->from, left);
    r->from = start;
    r->to   = start + left;
}

uint8_t* jkp_reader_take(jkp_reader_t* r, size_t want) {
    if (want > r->size) return NULL;
    if (r->to - r->from < want) {
        size_t left = r->to - r->from, start = (BLOCK - left % BLOCK) % BLOCK;
        if (start + left + ((want - left + BLOCK - 1) / BLOCK) * BLOCK > r->size) return NULL;
        to_front(r);
        while (r->to - r->from < want) {
            size_t room = (r->size - r->to) / BLOCK * BLOCK;
            int    got  = room ? (int)read(r->file, r->memory + r->to, room < READ ? room : READ) : 0;
            if (got <= 0) return NULL;
            r->to += got;
            if (got % BLOCK && r->to - r->from < want) return NULL; // the end of the file
        }
    }
    uint8_t* p = r->memory + r->from;
    r->from += want;
    return p;
}

bool jkp_reader_ahead(jkp_reader_t* r, size_t want) {
    if (r->ended || r->to - r->from >= want) return false;
    if (r->size - r->to < READ) to_front(r);
    if (r->size - r->to < READ) return false;
    const int got = (int)read(r->file, r->memory + r->to, READ);
    if (got > 0) r->to += got;
    // After a part of a block the next one would not begin on a block of the card.
    // After a fault jkp_reader_take() tries again, when the bytes are needed.
    if (got < READ) r->ended = true;
    return got > 0;
}
