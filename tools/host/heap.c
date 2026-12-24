// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Who holds the memory: with JKP_HEAP=1 each report of the memory (a level or
// a saved game of the tour) also says which callers had most of it at the
// highest moment, and which have more now than JKP_HEAP reports ago.
// tools/host/heap.py puts names to the addresses.
#include <execinfo.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "jkp_port.h"

void* __real_calloc(size_t n, size_t size);

#define DEPTH  12
#define STACKS (1 << 16)
#define BLOCKS (1 << 21)

typedef struct {
    void*    from[DEPTH];
    uint32_t now, most, before; // bytes: now, at the highest moment, at the first report
} stack_t;
typedef struct {
    void*    p;
    uint32_t size;
    int      stack;
} block_t;

static stack_t* s_stacks;
static block_t* s_blocks;
static uint32_t s_now, s_most;
static bool     s_busy;
static int      s_reports;

static int stack_of(void) {
    void* from[DEPTH + 3] = {0};
    backtrace(from, DEPTH + 3);
    uint32_t hash = 5381;
    for (int i = 0; i < DEPTH; i++) hash = hash * 33 + (uint32_t)(uintptr_t)from[i + 3];
    for (int i = hash % STACKS;; i = (i + 1) % STACKS) {
        if (s_stacks[i].from[0] && memcmp(s_stacks[i].from, from + 3, sizeof(s_stacks[i].from))) continue;
        memcpy(s_stacks[i].from, from + 3, sizeof(s_stacks[i].from));
        return i;
    }
}

// Linear probing with a gap left behind (p = 1): the table is far bigger than what is used.
void heap_note(void* p, size_t size) {
    if (!s_stacks || s_busy || !p) return;
    s_busy = true;
    uint32_t i = ((uintptr_t)p >> 4) * 2654435761u % BLOCKS;
    while ((uintptr_t)s_blocks[i].p > 1) i = (i + 1) % BLOCKS;
    s_blocks[i] = (block_t){p, size, stack_of()};
    s_stacks[s_blocks[i].stack].now += size;
    s_now += size;
    if (s_now > s_most + 32768) {
        s_most = s_now;
        for (int k = 0; k < STACKS; k++) s_stacks[k].most = s_stacks[k].now;
    }
    s_busy = false;
}
void heap_forget(void* p) {
    if (!s_stacks || s_busy || !p) return;
    for (uint32_t i = ((uintptr_t)p >> 4) * 2654435761u % BLOCKS; s_blocks[i].p; i = (i + 1) % BLOCKS) {
        if (s_blocks[i].p != p) continue;
        s_stacks[s_blocks[i].stack].now -= s_blocks[i].size;
        s_now -= s_blocks[i].size;
        s_blocks[i].p = (void*)1;
        return;
    }
}

static void top(const char* what, bool lost) {
    static uint8_t done[STACKS];
    memset(done, 0, sizeof(done));
    for (int n = 0; n < 40; n++) {
        int     best = -1;
        int32_t most = 2048;
        for (int i = 0; i < STACKS; i++) {
            int32_t is = lost ? (int32_t)(s_stacks[i].now - s_stacks[i].before) : (int32_t)s_stacks[i].most;
            if (!done[i] && is > most) best = i, most = is;
        }
        if (best < 0) break;
        done[best] = 1;
        printf("HEAP %s %d:", what, (int)most);
        for (int k = 0; k < DEPTH && s_stacks[best].from[k]; k++) printf(" %p", s_stacks[best].from[k]);
        putchar('\n');
    }
}
void heap_report(void) {
    if (!s_stacks) return;
    s_busy = true;
    printf("HEAP report %d now %u most %u\n", s_reports, (unsigned)s_now, (unsigned)s_most);
    top("most", false);
    if (s_reports) top("more", true);
    if (s_reports == 0)
        for (int i = 0; i < STACKS; i++) s_stacks[i].before = s_stacks[i].now;
    s_reports++;
    s_most = 0;
    s_busy = false;
}
void heap_start(void) {
    if (!getenv("JKP_HEAP")) return;
    void* warm[4];
    backtrace(warm, 4); // it loads a library
    s_blocks = __real_calloc(BLOCKS, sizeof(block_t));
    s_stacks = __real_calloc(STACKS, sizeof(stack_t));
}
