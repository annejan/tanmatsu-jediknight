// SPDX-FileCopyrightText: 2022 Max Thomas <mtinc2@gmail.com>
// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Decoder for the films of Mysteries of the Sith (.san): LucasArts' SMUSH,
// "ANIM" version 2 with pictures in codec 48. What the bytes mean, and the
// table of motions, are from libsmusher (MIT, OpenJKDF2/src/external), which
// reads the file twice, with a malloc() for each part, and copies each picture
// two times more. The films: 640x300 and 640x350, 12 pictures a second, 22050 Hz
// stereo, with the sound 2.2 seconds ahead of the picture.
//
// A picture is made of blocks of 8x8 out of the one before it, in two buffers
// in turn. Three quarters of the blocks do not move at all: they cost nothing
// here once both buffers and the shown picture have them (`same`).
//
// All memory is PSRAM (jkp_big_alloc). No size from the file is trusted.
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#include "jkp_audio.h"
#include "jkp_port.h"
#include "jkp_reel.h"

#define TAG(a, b, c, d) ((uint32_t)(a) << 24 | (b) << 16 | (c) << 8 | (d))
#define MOST_CHUNK      (1024 * 1024) // of a picture with its sound; the largest in the game is 381 KB
#define PITCH           640
#define MIXES           (256 * 257 / 2) // bytes in the file for the table of mixed colours
#define SOUND_FRAMES    1024            // in each piece of sound
#define SOUND_BYTES     (2 + 1 + 3 * 2 * SOUND_FRAMES)

typedef struct {
    jkp_reel_t   info; // must be the first
    jkp_reader_t reader;
    size_t       most; // the largest chunk
    int          next;
    // Pictures. Before each buffer is a row of zeros: blocks at the top and left look there.
    int            size; // of a buffer: whole blocks
    uint8_t*       buffers;
    uint8_t*       buffer[2];
    int            now;    // the buffer of the last picture
    uint16_t       number; // of the last picture
    const uint8_t* shown;  // what the player's picture is a copy of, or NULL
    uint8_t*       kept;   // STOR; memory only when a film has it
    int32_t        motion[256];
    int            motion_table;
    uint8_t        same[PITCH / 8 * 480 / 8]; // this block is the same in both buffers
    uint8_t*       mix;                       // [a << 8 | b]: the colour between two
    int16_t        fade[768];
    // Sound: a piece may go on in the next picture's chunk.
    uint8_t piece[SOUND_BYTES + 1];
    int     have;
    int16_t sound[2 * SOUND_FRAMES];
} san_t;

static uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint32_t le32(const uint8_t* p) { return (uint32_t)p[3] << 24 | p[2] << 16 | p[1] << 8 | p[0]; }
static int      le16(const uint8_t* p) { return p[1] << 8 | p[0]; }

// --- Blocks ---

// Two tables of 255 motions, x and y. The films use the second.
static const int8_t s_motions[2][255][2] = {
    {
        {0, 0}, {-1, -43}, {6, -43}, {-9, -42}, {13, -41}, {-16, -40}, {19, -39}, {-23, -36}, {26, -34}, {-2, -33},
        {4, -33}, {-29, -32}, {-9, -32}, {11, -31}, {-16, -29}, {32, -29}, {18, -28}, {-34, -26}, {-22, -25}, {-1, -25},
        {3, -25}, {-7, -24}, {8, -24}, {24, -23}, {36, -23}, {-12, -22}, {13, -21}, {-38, -20}, {0, -20}, {-27, -19},
        {-4, -19}, {4, -19}, {-17, -18}, {-8, -17}, {8, -17}, {18, -17}, {28, -17}, {39, -17}, {-12, -15}, {12, -15},
        {-21, -14}, {-1, -14}, {1, -14}, {-41, -13}, {-5, -13}, {5, -13}, {21, -13}, {-31, -12}, {-15, -11}, {-8, -11},
        {8, -11}, {15, -11}, {-2, -10}, {1, -10}, {31, -10}, {-23, -9}, {-11, -9}, {-5, -9}, {4, -9}, {11, -9}, {42, -9},
        {6, -8}, {24, -8}, {-18, -7}, {-7, -7}, {-3, -7}, {-1, -7}, {2, -7}, {18, -7}, {-43, -6}, {-13, -6}, {-4, -6},
        {4, -6}, {8, -6}, {-33, -5}, {-9, -5}, {-2, -5}, {0, -5}, {2, -5}, {5, -5}, {13, -5}, {-25, -4}, {-6, -4}, {-3, -4},
        {3, -4}, {9, -4}, {-19, -3}, {-7, -3}, {-4, -3}, {-2, -3}, {-1, -3}, {0, -3}, {1, -3}, {2, -3}, {4, -3}, {6, -3},
        {33, -3}, {-14, -2}, {-10, -2}, {-5, -2}, {-3, -2}, {-2, -2}, {-1, -2}, {0, -2}, {1, -2}, {2, -2}, {3, -2}, {5, -2},
        {7, -2}, {14, -2}, {19, -2}, {25, -2}, {43, -2}, {-7, -1}, {-3, -1}, {-2, -1}, {-1, -1}, {0, -1}, {1, -1}, {2, -1},
        {3, -1}, {10, -1}, {-5, 0}, {-3, 0}, {-2, 0}, {-1, 0}, {1, 0}, {2, 0}, {3, 0}, {5, 0}, {7, 0}, {-10, 1}, {-7, 1},
        {-3, 1}, {-2, 1}, {-1, 1}, {0, 1}, {1, 1}, {2, 1}, {3, 1}, {-43, 2}, {-25, 2}, {-19, 2}, {-14, 2}, {-5, 2}, {-3, 2},
        {-2, 2}, {-1, 2}, {0, 2}, {1, 2}, {2, 2}, {3, 2}, {5, 2}, {7, 2}, {10, 2}, {14, 2}, {-33, 3}, {-6, 3}, {-4, 3},
        {-2, 3}, {-1, 3}, {0, 3}, {1, 3}, {2, 3}, {4, 3}, {19, 3}, {-9, 4}, {-3, 4}, {3, 4}, {7, 4}, {25, 4}, {-13, 5},
        {-5, 5}, {-2, 5}, {0, 5}, {2, 5}, {5, 5}, {9, 5}, {33, 5}, {-8, 6}, {-4, 6}, {4, 6}, {13, 6}, {43, 6}, {-18, 7},
        {-2, 7}, {0, 7}, {2, 7}, {7, 7}, {18, 7}, {-24, 8}, {-6, 8}, {-42, 9}, {-11, 9}, {-4, 9}, {5, 9}, {11, 9}, {23, 9},
        {-31, 10}, {-1, 10}, {2, 10}, {-15, 11}, {-8, 11}, {8, 11}, {15, 11}, {31, 12}, {-21, 13}, {-5, 13}, {5, 13},
        {41, 13}, {-1, 14}, {1, 14}, {21, 14}, {-12, 15}, {12, 15}, {-39, 17}, {-28, 17}, {-18, 17}, {-8, 17}, {8, 17},
        {17, 18}, {-4, 19}, {0, 19}, {4, 19}, {27, 19}, {38, 20}, {-13, 21}, {12, 22}, {-36, 23}, {-24, 23}, {-8, 24},
        {7, 24}, {-3, 25}, {1, 25}, {22, 25}, {34, 26}, {-18, 28}, {-32, 29}, {16, 29}, {-11, 31}, {9, 32}, {29, 32},
        {-4, 33}, {2, 33}, {-26, 34}, {23, 36}, {-19, 39}, {16, 40}, {-13, 41}, {9, 42}, {-6, 43}, {1, 43}, {0, 0}, {0, 0},
        {0, 0}
    },
    {
        {0, 0}, {1, 0}, {2, 0}, {3, 0}, {5, 0}, {8, 0}, {13, 0}, {21, 0}, {-1, 0}, {-2, 0}, {-3, 0}, {-5, 0}, {-8, 0},
        {-13, 0}, {-17, 0}, {-21, 0}, {0, 1}, {1, 1}, {2, 1}, {3, 1}, {5, 1}, {8, 1}, {13, 1}, {21, 1}, {-1, 1}, {-2, 1},
        {-3, 1}, {-5, 1}, {-8, 1}, {-13, 1}, {-17, 1}, {-21, 1}, {0, 2}, {1, 2}, {2, 2}, {3, 2}, {5, 2}, {8, 2}, {13, 2},
        {21, 2}, {-1, 2}, {-2, 2}, {-3, 2}, {-5, 2}, {-8, 2}, {-13, 2}, {-17, 2}, {-21, 2}, {0, 3}, {1, 3}, {2, 3}, {3, 3},
        {5, 3}, {8, 3}, {13, 3}, {21, 3}, {-1, 3}, {-2, 3}, {-3, 3}, {-5, 3}, {-8, 3}, {-13, 3}, {-17, 3}, {-21, 3}, {0, 5},
        {1, 5}, {2, 5}, {3, 5}, {5, 5}, {8, 5}, {13, 5}, {21, 5}, {-1, 5}, {-2, 5}, {-3, 5}, {-5, 5}, {-8, 5}, {-13, 5},
        {-17, 5}, {-21, 5}, {0, 8}, {1, 8}, {2, 8}, {3, 8}, {5, 8}, {8, 8}, {13, 8}, {21, 8}, {-1, 8}, {-2, 8}, {-3, 8},
        {-5, 8}, {-8, 8}, {-13, 8}, {-17, 8}, {-21, 8}, {0, 13}, {1, 13}, {2, 13}, {3, 13}, {5, 13}, {8, 13}, {13, 13},
        {21, 13}, {-1, 13}, {-2, 13}, {-3, 13}, {-5, 13}, {-8, 13}, {-13, 13}, {-17, 13}, {-21, 13}, {0, 21}, {1, 21},
        {2, 21}, {3, 21}, {5, 21}, {8, 21}, {13, 21}, {21, 21}, {-1, 21}, {-2, 21}, {-3, 21}, {-5, 21}, {-8, 21}, {-13, 21},
        {-17, 21}, {-21, 21}, {0, -1}, {1, -1}, {2, -1}, {3, -1}, {5, -1}, {8, -1}, {13, -1}, {21, -1}, {-1, -1}, {-2, -1},
        {-3, -1}, {-5, -1}, {-8, -1}, {-13, -1}, {-17, -1}, {-21, -1}, {0, -2}, {1, -2}, {2, -2}, {3, -2}, {5, -2}, {8, -2},
        {13, -2}, {21, -2}, {-1, -2}, {-2, -2}, {-3, -2}, {-5, -2}, {-8, -2}, {-13, -2}, {-17, -2}, {-21, -2}, {0, -3},
        {1, -3}, {2, -3}, {3, -3}, {5, -3}, {8, -3}, {13, -3}, {21, -3}, {-1, -3}, {-2, -3}, {-3, -3}, {-5, -3}, {-8, -3},
        {-13, -3}, {-17, -3}, {-21, -3}, {0, -5}, {1, -5}, {2, -5}, {3, -5}, {5, -5}, {8, -5}, {13, -5}, {21, -5}, {-1, -5},
        {-2, -5}, {-3, -5}, {-5, -5}, {-8, -5}, {-13, -5}, {-17, -5}, {-21, -5}, {0, -8}, {1, -8}, {2, -8}, {3, -8},
        {5, -8}, {8, -8}, {13, -8}, {21, -8}, {-1, -8}, {-2, -8}, {-3, -8}, {-5, -8}, {-8, -8}, {-13, -8}, {-17, -8},
        {-21, -8}, {0, -13}, {1, -13}, {2, -13}, {3, -13}, {5, -13}, {8, -13}, {13, -13}, {21, -13}, {-1, -13}, {-2, -13},
        {-3, -13}, {-5, -13}, {-8, -13}, {-13, -13}, {-17, -13}, {-21, -13}, {0, -17}, {1, -17}, {2, -17}, {3, -17},
        {5, -17}, {8, -17}, {13, -17}, {21, -17}, {-1, -17}, {-2, -17}, {-3, -17}, {-5, -17}, {-8, -17}, {-13, -17},
        {-17, -17}, {-21, -17}, {0, -21}, {1, -21}, {2, -21}, {3, -21}, {5, -21}, {8, -21}, {13, -21}, {21, -21}, {-1, -21},
        {-2, -21}, {-3, -21}, {-5, -21}, {-8, -21}, {-13, -21}, {-17, -21}
    }
};

static bool make_motions(san_t* s, int table) {
    if (table == s->motion_table) return true;
    if (table < 0 || table > 1) return false;
    for (int i = 0; i < 255; i++) s->motion[i] = s_motions[table][i][1] * PITCH + s_motions[table][i][0];
    s->motion[255]  = -1;
    s->motion_table = table;
    return true;
}

// `to` is on a 4-byte boundary, `from` need not be. The badge's compiler makes
// single bytes of an unaligned word: here whole words are read and shifted.
static inline __attribute__((always_inline)) void copy(uint8_t* to, const uint8_t* from, int words, int rows) {
    const int       shift = 8 * ((uintptr_t)from & 3);
    const uint32_t* f     = (const uint32_t*)((uintptr_t)from & ~(uintptr_t)3);
    uint32_t*       t     = (uint32_t*)to;
    if (!shift) {
        for (; rows; rows--, t += PITCH / 4, f += PITCH / 4) {
            t[0] = f[0];
            if (words == 2) t[1] = f[1];
        }
        return;
    }
    for (; rows; rows--, t += PITCH / 4, f += PITCH / 4) {
        const uint32_t b = f[1];
        t[0]             = f[0] >> shift | b << (32 - shift);
        if (words == 2) t[1] = b >> shift | f[2] << (32 - shift);
    }
}
static __attribute__((noinline)) void copy8(uint8_t* to, const uint8_t* from) { copy(to, from, 2, 8); }
static __attribute__((noinline)) void copy4(uint8_t* to, const uint8_t* from) { copy(to, from, 1, 4); }

// A square out of the picture before: `at` is its place there. What is outside is 0.
static void outside(const san_t* s, uint8_t* to, const uint8_t* old, int at, int side) {
    for (int y = 0; y < side; y++, to += PITCH, at += PITCH)
        for (int x = 0; x < side; x++) to[x] = (unsigned)(at + x) < (unsigned)s->size ? old[at + x] : 0;
}
static inline void move(const san_t* s, uint8_t* to, const uint8_t* old, int at, int side) {
    if ((unsigned)at > (unsigned)(s->size - (side - 1) * PITCH - side)) return outside(s, to, old, at, side);
    const uint8_t* from = old + at;
    if (side == 8) copy8(to, from);
    else if (side == 4) copy4(to, from);
    else {
        to[0]         = from[0];
        to[1]         = from[1];
        to[PITCH]     = from[PITCH];
        to[PITCH + 1] = from[PITCH + 1];
    }
}

// 4x4 colours, each two wide and two high.
static void doubled(uint8_t* to, const uint8_t* c) {
    for (int y = 0; y < 4; y++, c += 4, to += 2 * PITCH) {
        uint32_t *a = (uint32_t*)to, *b = (uint32_t*)(to + PITCH);
        a[0] = b[0] = (c[0] | (uint32_t)c[1] << 16) * 0x101;
        a[1] = b[1] = (c[2] | (uint32_t)c[3] << 16) * 0x101;
    }
}

// One colour or four; the others are between them and the blocks above and to the left.
static void mixed(const san_t* s, uint8_t* to, const uint8_t* p, bool four) {
    const uint8_t *mix = s->mix, *above = to - PITCH;
    uint8_t        c[16];
#define MIX(a, b) mix[(a) << 8 | (b)]
    if (four) {
        c[5]  = p[0];
        c[7]  = p[1];
        c[13] = p[2];
        c[15] = p[3];
        c[1]  = MIX(above[3], c[5]);
        c[3]  = MIX(above[7], c[7]);
        c[11] = MIX(c[15], c[7]);
        c[9]  = MIX(c[13], c[5]);
    } else {
        c[15] = p[0];
        c[7]  = MIX(above[7], c[15]);
        c[3]  = MIX(above[7], c[7]);
        c[11] = MIX(c[15], c[7]);
    }
    for (int y = 0; y < 4; y++) {
        // The point beside the row itself, as in JKM.EXE and ScummVM. libsmusher
        // takes those beside rows 0, 2, 3 and 4: a fault, it leaves specks.
        const int left = to[2 * y * PITCH - 1];
        uint8_t*  row  = c + 4 * y;
        if (!four) row[1] = MIX(left, row[3]);
        row[0] = MIX(left, row[1]);
        row[2] = MIX(row[3], row[1]);
    }
#undef MIX
    doubled(to, c);
}

// The bytes behind the codes 0xF7 to 0xFF.
static const uint8_t s_bytes[9] = {64, 32, 16, 16, 8, 4, 4, 2, 1};

// All blocks of a picture, out of `old` in `new`. What changed goes to the player's picture too.
static void blocks(san_t* s, const uint8_t* p, const uint8_t* end, uint8_t* new, const uint8_t* old, uint8_t* picture, int pitch) {
    const int across = s->info.width / 8, down = s->size / PITCH / 8;
    uint8_t*  same = s->same;
    for (int by = 0; by < down; by++, new += 7 * PITCH) {
        const int rows = s->info.height - 8 * by < 8 ? s->info.height - 8 * by : 8;
        for (int bx = 0; bx < across; bx++, new += 8, same++) {
            if (p >= end) return;
            const int code = *p++;
            int       at   = 8 * by * PITCH + 8 * bx;
            if (code < 0xF7) {
                const int motion = s->motion[code];
                if (!motion) { // the player has it, and the other buffer often too
                    if (!*same) copy8(new, old + at);
                    *same = true;
                    continue;
                }
                move(s, new, old, at + motion, 8);
            } else {
                if (end - p < s_bytes[code - 0xF7]) return;
                switch (code) {
                    case 0xFF: mixed(s, new, p, false); break;
                    case 0xFE: move(s, new, old, at + (int16_t)le16(p), 8); break;
                    case 0xFD: mixed(s, new, p, true); break;
                    case 0xFC:
                    case 0xFB:
                        for (int i = 0; i < 4; i++) {
                            const int place = (i >> 1) * 4 * PITCH + (i & 1) * 4;
                            move(s, new + place, old, at + place + (code == 0xFC ? s->motion[p[i]] : (int16_t)le16(p + 2 * i)), 4);
                        }
                        break;
                    case 0xFA: doubled(new, p); break;
                    case 0xF9:
                    case 0xF8:
                        for (int i = 0; i < 16; i++) {
                            const int place = (i >> 2) * 2 * PITCH + (i & 3) * 2;
                            move(s, new + place, old, at + place + (code == 0xF9 ? s->motion[p[i]] : (int16_t)le16(p + 2 * i)), 2);
                        }
                        break;
                    default:
                        for (int y = 0; y < 8; y++) memcpy(new + y * PITCH, p + 8 * y, 8);
                }
                p += s_bytes[code - 0xF7];
            }
            *same = false;
            if (picture) {
                uint8_t* to = picture + 8 * by * pitch + 8 * bx;
                for (int y = 0; y < rows; y++) {
                    ((uint32_t*)(to + y * pitch))[0] = ((const uint32_t*)(new + y * PITCH))[0];
                    ((uint32_t*)(to + y * pitch))[1] = ((const uint32_t*)(new + y * PITCH))[1];
                }
            }
        }
    }
    s->shown = picture ? s->buffer[s->now] : NULL;
}

// Runs of one colour, and bytes as they are.
static void runs(uint8_t* to, int room, const uint8_t* p, const uint8_t* end) {
    while (room > 0 && p < end) {
        const int code = *p++;
        int       n    = (code >> 1) + 1;
        if (n > room) n = room;
        if (code & 1) {
            if (p < end) memset(to, *p++, n);
        } else {
            if (n > end - p) n = end - p;
            memcpy(to, p, n);
            p += n;
        }
        to += n;
        room -= n;
    }
}

// A picture in codec 48. False: the film is damaged.
static bool video(san_t* s, const uint8_t* p, const uint8_t* end, uint8_t* picture, int pitch) {
    if (end - p < 16 || !make_motions(s, (int8_t)p[1])) return false;
    const int      kind = p[0];
    const uint16_t number = le16(p + 2);
    const uint32_t whole = le32(p + 4), packed = le32(p + 8), flags = le32(p + 12);
    p += 16;
    if (!number) {
        // A new scene. libsmusher and ScummVM start it in black as well.
        memset(s->buffers, 0, 2 * (PITCH + s->size));
        memset(s->same, true, sizeof(s->same));
        s->shown = NULL;
    }
    if (flags & 8) {
        if (end - p < MIXES) return false;
        for (int i = 0; i < 256; i++)
            for (int k = i; k < 256; k++) s->mix[i << 8 | k] = s->mix[k << 8 | i] = *p++;
    }
    uint8_t* to = s->buffer[s->now];
    switch (kind) {
        case 0:
        case 2: {
            int n = whole < (uint32_t)s->size ? whole : s->size;
            if (kind == 2) runs(to, n, p, packed < (size_t)(end - p) ? p + packed : end);
            else memcpy(to, p, n < end - p ? n : end - p);
            memset(s->same, false, sizeof(s->same));
            s->shown = NULL;
            break;
        }
        case 3: {
            // After a hole the picture stays as it is.
            if (number && number != (uint16_t)(s->number + 1)) break;
            const uint8_t* old = s->buffer[s->now ^ 1];
            // Only what changes goes to the player, when he has the picture that this one is made of.
            bool part = false;
            if ((number & 1) || !(flags & 1) || (flags & 16)) {
                part = s->shown == to;
                old  = to;
                s->now ^= 1;
                to = s->buffer[s->now];
            }
            s->shown = NULL;
            blocks(s, p, packed < (size_t)(end - p) ? p + packed : end, to, old, part ? picture : NULL, pitch);
            break;
        }
        default: break; // not in these films
    }
    s->number = number;
    return true;
}

// --- Sound: pieces of 1024 frames, each with its length in front ---

static void piece(san_t* s) {
    // A byte with a shift for each side, then a byte for each value; 0x80 comes before a value in full.
    const uint8_t* p        = s->piece + 3;
    const int      shift[2] = {s->piece[2] >> 4, s->piece[2] & 15};
    for (int i = 0; i < 2 * SOUND_FRAMES; i++) {
        const int v = (int8_t)*p++;
        if (v != -128) s->sound[i] = v * (1 << shift[i & 1]);
        else {
            s->sound[i] = p[0] << 8 | p[1];
            p += 2;
        }
    }
    if (s->info.heard) s->info.heard(s->sound, SOUND_FRAMES, 2);
}

static void sound(san_t* s, const uint8_t* p, const uint8_t* end) {
    if (end - p < 18 || le16(p) != 8 || le16(p + 2) != 46 || le16(p + 6)) return; // no other kind in these films
    p += 18;
    while (p < end) {
        if (s->have < 2) {
            s->piece[s->have++] = *p++;
            continue;
        }
        const int all = (s->piece[0] << 8 | s->piece[1]) + 2;
        if (all > SOUND_BYTES) { // damaged: silence, until the lengths fit again
            s->have = 0;
            return;
        }
        int n = all - s->have;
        if (n > end - p) n = end - p;
        memcpy(s->piece + s->have, p, n);
        p += n;
        s->have += n;
        if (s->have < all) return;
        if (all > 2) piece(s);
        s->have = 0;
    }
}

// --- Colours ---

static void colours(san_t* s, const uint8_t* p, size_t n) {
    uint8_t* c = s->info.palette;
    if (n < 4) return;
    if (be32(p) == 2 && n >= 4 + 3 * 768) { // colours, and the steps of a fade
        for (int i = 0; i < 768; i++) s->fade[i] = le16(p + 4 + 2 * i);
        memcpy(c, p + 4 + 2 * 768, 768);
    } else if (be32(p) == 1) {
        for (int i = 0; i < 768; i++) {
            const int v = (c[i] * 129 + s->fade[i]) / 128;
            c[i]        = v < 0 ? 0 : v > 255 ? 255 : v;
        }
    }
}

// --- One picture ---

static bool san_next(jkp_reel_t* reel, uint8_t* picture, int pitch) {
    san_t* s     = (san_t*)reel;
    s->info.text = 0;
    if (s->next >= s->info.pictures) return false;
    const uint8_t* p;
    uint32_t       tag, size;
    do {
        if (!(p = jkp_reader_take(&s->reader, 8))) return false;
        tag  = be32(p);
        size = be32(p + 4);
        if (size > s->most || !(p = jkp_reader_take(&s->reader, size))) return false;
    } while (tag != TAG('F', 'R', 'M', 'E'));
    s->next++;
    const uint8_t *end = p + size, *now = NULL;
    bool           keep = false;
    while (end - p >= 8) {
        tag  = be32(p);
        size = be32(p + 4);
        p += 8;
        if (size > (size_t)(end - p)) return false;
        const uint8_t* after = p + size;
        switch (tag) {
            case TAG('F', 'O', 'B', 'J'):
                // One film has a few pictures in codec 1 as well, each below one in codec 48.
                if (size < 14 || p[0] != 48) break;
                if (le16(p + 6) != s->info.width || le16(p + 8) != s->info.height) return false;
                if (!video(s, p + 14, after, picture, pitch)) return false;
                now = s->buffer[s->now];
                break;
            case TAG('I', 'A', 'C', 'T'): sound(s, p, after); break;
            case TAG('N', 'P', 'A', 'L'):
                if (size >= 768) memcpy(s->info.palette, p, 768);
                break;
            case TAG('X', 'P', 'A', 'L'): colours(s, p, size); break;
            case TAG('T', 'R', 'E', 'S'):
                if (size >= 18) s->info.text = le16(p + 16);
                break;
            case TAG('S', 'T', 'O', 'R'): keep = true; break;
            case TAG('F', 'T', 'C', 'H'):
                if (s->kept) now = s->kept;
                break;
            default: break;
        }
        p = after;
        if ((size & 1) && p < end) p++;
    }
    if (now && now != s->shown) {
        if (pitch == PITCH) memcpy(picture, now, PITCH * s->info.height);
        else
            for (int y = 0; y < s->info.height; y++) memcpy(picture + y * pitch, now + y * PITCH, PITCH);
        s->shown = now;
    }
    if (keep && s->shown && s->shown != s->kept) {
        if (!s->kept) s->kept = jkp_big_alloc(s->size);
        if (s->kept) memcpy(s->kept, s->shown, s->size);
    }
    return true;
}

// The next picture's chunk is there before it is needed: the largest takes the card 40 ms.
static bool san_ahead(jkp_reel_t* reel) {
    san_t* s = (san_t*)reel;
    return s->next < s->info.pictures && jkp_reader_ahead(&s->reader, s->most + 8);
}

static void san_close(jkp_reel_t* reel) {
    san_t* s = (san_t*)reel;
    close(s->reader.file);
    jkp_big_free(s->reader.memory);
    jkp_big_free(s->buffers);
    jkp_big_free(s->kept);
    jkp_big_free(s->mix);
    jkp_big_free(s);
}

jkp_reel_t* jkp_san_open(const char* path) {
    int file = open(path, O_RDONLY);
    if (file < 0) return NULL;
    san_t* s = jkp_big_alloc(sizeof(san_t));
    if (!s) return close(file), NULL;
    s->info.next = san_next, s->info.ahead = san_ahead, s->info.close = san_close;
    s->motion_table = -1;
    s->reader.file  = file;
    // The header is as long as it says, and the largest chunk is in it.
    uint8_t head[8 + 8 + 6 + 768 + 12];
    if (read(file, head, sizeof(head)) != sizeof(head) || lseek(file, 0, SEEK_SET) != 0) goto bad;
    const uint32_t size = be32(head + 12), fps = le32(head + 790), most = le32(head + 794), rate = le32(head + 798);
    if (be32(head) != TAG('A', 'N', 'I', 'M') || be32(head + 8) != TAG('A', 'H', 'D', 'R') || size < 786 || size > 4096 ||
        le16(head + 16) != 2 || fps < 1 || fps > 60 || most > MOST_CHUNK || rate < 4000 || rate > 48000)
        goto bad;
    s->info.pictures = le16(head + 18);
    s->info.us       = 1000000 / fps;
    s->info.rate     = rate;
    s->info.channels = 2;
    memcpy(s->info.palette, head + 22, 768);
    s->most        = most;
    s->reader.size = (most + JKP_READER_BLOCK - 1) / JKP_READER_BLOCK * JKP_READER_BLOCK + 4 * JKP_READER_READ;
    // Some bytes more: a block may look at the word behind the last one.
    if (!(s->reader.memory = jkp_big_alloc(s->reader.size + 64))) goto bad;
    // The size of the pictures is in the first of them, which stays in the reader.
    if (!jkp_reader_take(&s->reader, 16 + size)) goto bad;
    const uint8_t* p     = jkp_reader_take(&s->reader, 8);
    const uint32_t chunk = p && be32(p) == TAG('F', 'R', 'M', 'E') ? be32(p + 4) : 0;
    if (chunk < 8 || chunk > most) goto bad;
    s->reader.from -= 8;
    if (!(p = jkp_reader_take(&s->reader, 8 + chunk))) goto bad;
    s->reader.from -= 8 + chunk;
    p += 8;
    for (const uint8_t* end = p + chunk; end - p >= 8 + 10;) {
        const uint32_t n = be32(p + 4);
        if (n > (size_t)(end - p - 8)) goto bad;
        if (be32(p) == TAG('F', 'O', 'B', 'J') && n >= 10 && p[8] == 48) {
            s->info.width  = le16(p + 14);
            s->info.height = le16(p + 16);
            break;
        }
        p += 8 + n + (n & 1);
    }
    if (s->info.width != PITCH || s->info.height < 8 || s->info.height > 480) goto bad;
    s->size    = (s->info.height + 7) / 8 * 8 * PITCH;
    s->buffers = jkp_big_alloc(2 * (PITCH + s->size) + 64);
    s->mix     = jkp_big_alloc(65536);
    if (!s->buffers || !s->mix) goto bad;
    s->buffer[0] = s->buffers + PITCH;
    s->buffer[1] = s->buffer[0] + s->size + PITCH;
    return &s->info;
bad:
    jkp_log("film: %s does not play here", path);
    san_close(&s->info);
    return NULL;
}
