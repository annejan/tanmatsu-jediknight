// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Smacker decoder. Upstream has libsmacker, which makes each node of its trees
// with calloc(): for one film of this game 100,000 blocks of 8 bytes, which on
// the badge would all be asked from internal RAM, and walks them bit by bit.
// Here a tree is one array in PSRAM, and the first 9 bits of a code are one
// look in a table. The format is from the MultimediaWiki's description.
//
// All memory is PSRAM (jkp_big_alloc). No size from the file is trusted.
#include "jkp_smk.h"

#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "jkp_audio.h"
#include "jkp_port.h"

// --- The file: whole blocks of the card, in memory that the card can write to ---

#define BLOCK 4096
#define READ  (64 * 1024)

typedef struct {
    int      file;
    uint8_t* memory;
    size_t   size;        // of memory
    size_t   from, to;    // bytes that are there and not used yet
} reader_t;

// The next `want` bytes in one piece.
static uint8_t* take(reader_t* r, size_t want) {
    if (want > r->size) return NULL;
    if (r->to - r->from < want) {
        // What is left goes to the front, so that it ends where a block begins.
        size_t left = r->to - r->from, start = (BLOCK - left % BLOCK) % BLOCK;
        if (start + left + ((want - left + BLOCK - 1) / BLOCK) * BLOCK > r->size) return NULL;
        memmove(r->memory + start, r->memory + r->from, left);
        r->from = start;
        r->to   = start + left;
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

// --- Bits, the lowest of a byte first ---

typedef struct {
    const uint8_t *at, *end;
    uint32_t       bits;
    int            count;
} bits_t;

static inline void refill(bits_t* b) {
    while (b->count <= 24) {
        if (b->at < b->end) b->bits |= (uint32_t)*b->at++ << b->count; // zeros after the end
        b->count += 8;
    }
}
static inline void bits_begin(bits_t* b, const uint8_t* at, size_t size) { *b = (bits_t){.at = at, .end = at + size}; }
static inline void skip_bits(bits_t* b, int n) {
    b->bits >>= n;
    b->count -= n;
}
static inline uint32_t get_bits(bits_t* b, int n) { // n up to 16
    if (b->count < n) refill(b);
    uint32_t v = b->bits & ((1u << n) - 1);
    skip_bits(b, n);
    return v;
}

// --- Trees ---
//
// Branch: BRANCH and the place of its right half; the left half comes next.
// Leaf: the value, and in bits 16 and 17 which of the last three values it
// stands for, if any (1 to 3).

#define BRANCH    0x80000000u
#define FAST_BITS 9
#define DEEPEST   500

typedef struct {
    uint32_t* nodes;
    uint32_t  most;
    uint32_t  fast[1 << FAST_BITS]; // a leaf with the length of its code in bits 24 to 28, or a branch
    uint16_t  last[3];
} tree_t;

static inline uint32_t look(bits_t* b, const tree_t* t) {
    if (b->count < FAST_BITS) refill(b);
    uint32_t e = t->fast[b->bits & ((1 << FAST_BITS) - 1)];
    if (!(e & BRANCH)) {
        skip_bits(b, e >> 24);
        return e;
    }
    skip_bits(b, FAST_BITS);
    uint32_t at = e & ~BRANCH; // the place of the branch itself
    while ((e = t->nodes[at]) & BRANCH) {
        if (!b->count) refill(b);
        at = b->bits & 1 ? e & ~BRANCH : at + 1;
        skip_bits(b, 1);
    }
    return e;
}

static inline uint32_t look16(bits_t* b, tree_t* t) {
    uint32_t e = look(b, t), v = e & 0xffff, old = (e >> 16) & 3;
    if (old) v = t->last[old - 1];
    if (t->last[0] != v) {
        t->last[2] = t->last[1];
        t->last[1] = t->last[0];
        t->last[0] = v;
    }
    return v;
}

static void make_fast(tree_t* t) {
    for (uint32_t code = 0; code < 1 << FAST_BITS; code++) {
        uint32_t at = 0, n = 0;
        while ((t->nodes[at] & BRANCH) && n < FAST_BITS) at = (code >> n++) & 1 ? t->nodes[at] & ~BRANCH : at + 1;
        t->fast[code] = t->nodes[at] & BRANCH ? BRANCH | at : t->nodes[at] | n << 24;
    }
}

// Reads a tree. With low and high the leaves are 16 bits, coded with those two trees.
static bool read_nodes(bits_t* b, tree_t* t, const tree_t* low, const tree_t* high) {
    uint32_t waiting[DEEPEST], count = 0;
    int      depth = 0;
    for (;;) {
        if (count >= t->most) return false;
        if (get_bits(b, 1)) {
            if (depth == DEEPEST) return false;
            waiting[depth++]  = count;
            t->nodes[count++] = BRANCH;
            continue;
        }
        uint32_t v;
        if (low) {
            v = look(b, low) & 0xff;
            v |= (look(b, high) & 0xff) << 8;
            for (uint32_t i = 0; i < 3; i++) {
                if (v == t->last[i]) {
                    v |= (i + 1) << 16;
                    break;
                }
            }
        } else v = get_bits(b, 8);
        t->nodes[count++] = v;
        if (!depth) break;
        t->nodes[waiting[--depth]] = BRANCH | count;
    }
    make_fast(t);
    return true;
}

// A tree of bytes. A missing one gives zeros.
static bool read_tree8(bits_t* b, tree_t* t) {
    t->nodes[0] = 0;
    if (!get_bits(b, 1)) {
        make_fast(t);
        return true;
    }
    if (!read_nodes(b, t, NULL, NULL)) return false;
    get_bits(b, 1);
    return true;
}

enum { MAP, COLOURS, FULL, KIND, TREES };

struct jkp_smk {
    jkp_smk_info_t info;
    reader_t       reader;
    uint32_t*      sizes; // of the pictures' chunks
    uint8_t*       parts; // what is in them: bit 0 palette, 1 to 7 sound
    int            next;
    uint32_t       track_flags[7];
    tree_t         tree[TREES];
    tree_t         byte_tree[4]; // for the sound, and while the big trees are read
    uint32_t       byte_nodes[4][512];
    uint8_t        palette[768];
    int16_t*       sound;
    int            sound_frames;
    uint32_t       text;
    bool           has_text;
};

static uint32_t get32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static bool read_tree16(jkp_smk_t* s, bits_t* b, tree_t* t, uint32_t bytes) {
    t->most = bytes / 4 + 16;
    if (t->most > 1024 * 1024) return false;
    t->nodes = jkp_big_alloc(t->most * 4);
    if (!t->nodes) return false;
    if (!get_bits(b, 1)) {
        make_fast(t);
        return true;
    }
    if (!read_tree8(b, &s->byte_tree[0]) || !read_tree8(b, &s->byte_tree[1])) return false;
    for (int i = 0; i < 3; i++) t->last[i] = get_bits(b, 16);
    if (!read_nodes(b, t, &s->byte_tree[0], &s->byte_tree[1])) return false;
    get_bits(b, 1);
    return true;
}

jkp_smk_t* jkp_smk_open(const char* path) {
    int file = open(path, O_RDONLY);
    if (file < 0) return NULL;
    jkp_smk_t* s = jkp_big_alloc(sizeof(jkp_smk_t));
    if (!s) return close(file), NULL;
    for (int i = 0; i < 4; i++) {
        s->byte_tree[i].nodes = s->byte_nodes[i];
        s->byte_tree[i].most  = 512;
    }
    // For the header first; the pictures may need more.
    s->reader = (reader_t){.file = file, .memory = jkp_big_alloc(READ + 2 * BLOCK), .size = READ + BLOCK};
    const uint8_t* h = s->reader.memory ? take(&s->reader, 104) : NULL;
    if (!h || memcmp(h, "SMK2", 4)) goto bad;
    s->info.width    = get32(h + 4);
    s->info.height   = get32(h + 8);
    s->info.pictures = get32(h + 12);
    int32_t  speed   = get32(h + 16);
    uint32_t trees = get32(h + 52), size[TREES] = {get32(h + 56), get32(h + 60), get32(h + 64), get32(h + 68)};
    if (speed > 1000 || speed < -100000) goto bad;
    s->info.us = speed > 0 ? speed * 1000 : speed < 0 ? speed * -10 : 100000;
    for (int i = 0; i < 7; i++) s->track_flags[i] = get32(h + 72 + 4 * i);
    if (s->info.width <= 0 || s->info.width > 640 || s->info.height <= 0 || s->info.height > 480 || (s->info.width & 3) ||
        (s->info.height & 3) || s->info.pictures <= 0 || s->info.pictures > 100000 || trees > 4 * 1024 * 1024 ||
        s->info.us < 1000)
        goto bad;
    if ((s->track_flags[0] & 0x40000000) && !(s->track_flags[0] & 0x0c000000)) {
        s->info.rate       = s->track_flags[0] & 0xffffff;
        s->info.channels   = s->track_flags[0] & 0x10000000 ? 2 : 1;
        uint32_t bytes     = get32(h + 24), one = s->info.channels * (s->track_flags[0] & 0x20000000 ? 2 : 1);
        s->info.most_sound = bytes / one;
        if (s->info.rate < 4000 || s->info.rate > 48000 || bytes > 1024 * 1024) goto bad;
        s->sound = jkp_big_alloc(s->info.most_sound * s->info.channels * 2 + 8);
        if (!s->sound) goto bad;
    }
    int            all = s->info.pictures;
    const uint8_t* p;
    s->sizes = jkp_big_alloc(all * 4);
    s->parts = jkp_big_alloc(all);
    if (!s->sizes || !s->parts) goto bad;
    uint32_t most = 0;
    int      ring = 0; // a last picture for films that go round: not used
    if (get32(s->reader.memory + 20) & 1) ring = 1;
    for (int i = 0; i < all + ring; i++) {
        if (!(p = take(&s->reader, 4))) goto bad;
        uint32_t n = get32(p) & ~3u;
        if (i < all) s->sizes[i] = n;
        if (n > most) most = n;
    }
    for (int i = 0; i < all + ring; i++) {
        if (!(p = take(&s->reader, 1))) goto bad;
        if (i < all) s->parts[i] = *p;
    }
    if (most > 2 * 1024 * 1024) goto bad;
    size_t need = (most > trees ? most : trees) + 2 * BLOCK;
    if (need > s->reader.size) {
        // Bigger memory, with what is left in the same place of a block.
        size_t   bytes = (need + BLOCK - 1) / BLOCK * BLOCK + READ;
        uint8_t* more  = jkp_big_alloc(bytes);
        if (!more) goto bad;
        size_t start = s->reader.from / BLOCK * BLOCK;
        memcpy(more, s->reader.memory + start, s->reader.to - start);
        jkp_big_free(s->reader.memory);
        s->reader.memory = more;
        s->reader.size   = bytes;
        s->reader.from -= start;
        s->reader.to -= start;
    }
    if (!(p = take(&s->reader, trees))) goto bad;
    bits_t b;
    bits_begin(&b, p, trees);
    for (int i = 0; i < TREES; i++)
        if (!read_tree16(s, &b, &s->tree[i], size[i])) goto bad;
    return s;
bad:
    jkp_log("film: %s does not play here", path);
    jkp_smk_close(s);
    return NULL;
}

const jkp_smk_info_t* jkp_smk_info(const jkp_smk_t* s) { return &s->info; }
const uint8_t*        jkp_smk_palette(const jkp_smk_t* s) { return s->palette; }
const int16_t*        jkp_smk_sound(const jkp_smk_t* s, int* frames) {
    *frames = s->sound_frames;
    return s->sound;
}
bool jkp_smk_text(const jkp_smk_t* s, uint32_t* number) {
    *number = s->text;
    return s->has_text;
}

void jkp_smk_close(jkp_smk_t* s) {
    if (!s) return;
    close(s->reader.file);
    jkp_big_free(s->reader.memory);
    for (int i = 0; i < TREES; i++) jkp_big_free(s->tree[i].nodes);
    jkp_big_free(s->sizes);
    jkp_big_free(s->parts);
    jkp_big_free(s->sound);
    jkp_big_free(s);
}

// --- One picture ---

static void palette(jkp_smk_t* s, const uint8_t* p, const uint8_t* end) {
    uint8_t old[768];
    memcpy(old, s->palette, 768);
    for (int i = 0; i < 256 && p < end;) {
        if (*p & 0x80) i += (*p++ & 0x7f) + 1; // these stay
        else if (*p & 0x40) {
            int n = (*p & 0x3f) + 1, from = end - p > 1 ? p[1] : 256;
            p += 2;
            if (i + n > 256 || from + n > 256) return;
            memcpy(s->palette + 3 * i, old + 3 * from, 3 * n);
            i += n;
        } else {
            if (end - p < 3) return;
            for (int k = 0; k < 3; k++, p++) s->palette[3 * i + k] = (*p & 63) << 2 | (*p & 63) >> 4;
            i++;
        }
    }
}

static void sound(jkp_smk_t* s, const uint8_t* p, const uint8_t* end) {
    const uint32_t flags = s->track_flags[0];
    const bool     wide  = flags & 0x20000000;
    const int      both = s->info.channels, room = s->info.most_sound * both;
    int16_t*       out = s->sound;
    if (!(flags & 0x80000000)) { // as it is
        int n = (int)(end - p) / (wide ? 2 : 1);
        if (n > room) n = room;
        for (int i = 0; i < n; i++) out[i] = wide ? (int16_t)(p[2 * i] | p[2 * i + 1] << 8) : (p[i] - 128) * 256;
        s->sound_frames = n / both;
        return;
    }
    if (end - p < 4) return;
    int n = get32(p) / (wide ? 2 : 1);
    if (n > room || n < both) return;
    bits_t b;
    bits_begin(&b, p + 4, end - p - 4);
    if (!get_bits(&b, 1) || (int)get_bits(&b, 1) != both - 1 || get_bits(&b, 1) != wide) return;
    for (int i = 0; i < both * (wide ? 2 : 1); i++)
        if (!read_tree8(&b, &s->byte_tree[i])) return;
    int32_t at[2] = {0, 0}; // the right side first, the high byte first
    for (int side = both - 1; side >= 0; side--) {
        at[side] = get_bits(&b, 8);
        if (wide) at[side] = at[side] << 8 | get_bits(&b, 8);
    }
    for (int side = 0; side < both; side++) out[side] = wide ? at[side] : (at[side] - 128) * 256;
    const tree_t* t = s->byte_tree;
    if (wide && both == 2) {
        for (int i = 2; i + 1 < n; i += 2) {
            uint32_t v = look(&b, &t[0]) & 0xff;
            v |= (look(&b, &t[1]) & 0xff) << 8;
            out[i] = at[0] += v;
            v = look(&b, &t[2]) & 0xff;
            v |= (look(&b, &t[3]) & 0xff) << 8;
            out[i + 1] = at[1] += v;
        }
    } else {
        for (int i = both; i < n; i++) {
            const int side = both == 2 ? i & 1 : 0;
            uint32_t  v    = look(&b, &t[side * (wide ? 2 : 1)]) & 0xff;
            if (wide) v |= (look(&b, &t[side * 2 + 1]) & 0xff) << 8;
            at[side] += v;
            out[i] = wide ? at[side] : ((at[side] & 0xff) - 128) * 256;
        }
    }
    s->sound_frames = n / both;
}

static void video(jkp_smk_t* s, const uint8_t* p, const uint8_t* end, uint8_t* picture, int pitch) {
    bits_t b;
    bits_begin(&b, p, end - p);
    for (int i = 0; i < TREES; i++) memset(s->tree[i].last, 0, sizeof(s->tree[i].last));
    const int across = s->info.width / 4, blocks = across * (s->info.height / 4);
    int       x   = 0;
    uint8_t*  row = picture;
    for (int block = 0; block < blocks;) {
        const uint32_t kind = look16(&b, &s->tree[KIND]), code = (kind >> 2) & 63;
        int            run  = code < 59 ? (int)code + 1 : 128 << (code - 59);
        if (run > blocks - block) run = blocks - block;
        block += run;
        for (; run; run--) {
            uint8_t* d = row + 4 * x;
            switch (kind & 3) {
                case 0: {
                    const uint32_t c = look16(&b, &s->tree[COLOURS]);
                    uint32_t       m = look16(&b, &s->tree[MAP]);
                    const uint8_t  on = c >> 8, off = c;
                    for (int y = 0; y < 4; y++, d += pitch, m >>= 4) {
                        d[0] = m & 1 ? on : off;
                        d[1] = m & 2 ? on : off;
                        d[2] = m & 4 ? on : off;
                        d[3] = m & 8 ? on : off;
                    }
                    break;
                }
                case 1:
                    for (int y = 0; y < 4; y++, d += pitch) {
                        uint32_t v = look16(&b, &s->tree[FULL]);
                        d[2]       = v;
                        d[3]       = v >> 8;
                        v          = look16(&b, &s->tree[FULL]);
                        d[0]       = v;
                        d[1]       = v >> 8;
                    }
                    break;
                case 2: break; // as it was
                default: {
                    const uint32_t c = (kind >> 8) * 0x01010101u;
                    for (int y = 0; y < 4; y++, d += pitch) memcpy(d, &c, 4);
                }
            }
            if (++x == across) {
                x = 0;
                row += 4 * pitch;
            }
        }
    }
}

bool jkp_smk_next(jkp_smk_t* s, uint8_t* picture, int pitch) {
    s->sound_frames = 0;
    s->has_text     = false;
    if (s->next >= s->info.pictures) return false;
    const uint32_t size  = s->sizes[s->next];
    const uint8_t  parts = s->parts[s->next++];
    const uint8_t* p     = take(&s->reader, size);
    if (!p) return false;
    const uint8_t* end = p + size;
    if (parts & 1) {
        const uint32_t n = size ? 4u * *p : 0;
        if (!n || n > size) return false;
        palette(s, p + 1, p + n);
        p += n;
    }
    for (int track = 0; track < 7; track++) {
        if (!(parts & (2 << track))) continue;
        const uint32_t n = end - p >= 4 ? get32(p) : 0;
        if (n < 4 || n > (uint32_t)(end - p)) return false;
        if (track == 0 && s->info.rate) sound(s, p + 4, p + n);
        if (track == 1 && n == 8) { // the number of a subtitle
            s->text     = get32(p + 4);
            s->has_text = true;
        }
        p += n;
    }
    video(s, p, end, picture, pitch);
    return true;
}
