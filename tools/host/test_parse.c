// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// jkp_parse.c against the C library, with made-up numbers and lines:
//     cmake --build build/host --target test_parse && build/host/test_parse
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "jkp_port.h"

float jkp_atof(const char* s);
int   jkp_atoi(const char* s);
int   jkp_sscanf(const char* s, const char* format, ...);

void jkp_log(const char* fmt, ...) {
    if (strncmp(fmt, "PARSE wrong", 11)) return;
    va_list args;
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);
    puts("");
}
void jkp_fatal(const char* why) {
    puts(why);
    exit(1);
}
const char* jkp_text_here(void* handle, size_t* left) { return NULL; }
void        jkp_text_skip(void* handle, size_t bytes) {}

static uint32_t s_seed = 1;
static uint32_t any(uint32_t n) {
    s_seed = s_seed * 1664525u + 1013904223u;
    return (uint32_t)(((uint64_t)s_seed * n) >> 32);
}

int main(void) {
    static const char* const odd[] = {"", "-", ".", "-.", "+", "1.", ".5", "-.5", "1e5", "1e", "0x1p3", "0x", "inf", "nan", "-0", "-0.0", "00000000000000000000012.5",
                                      "16777217", "16777219", "33554435", "9007199254740993", "340282356779733661637539395458142568447", "1.17549435e-38",
                                      "0.000000000000000000001", "123456789012345678901234567890", "2147483647", "-2147483648", "4294967296", "1,2", "3/4", "7#8"};
    char  text[256];
    float f[4];
    int   n[4];
    for (int i = 0; i < (int)(sizeof(odd) / sizeof(odd[0])); i++) {
        jkp_sscanf(odd[i], "%f", &f[0]);
        jkp_sscanf(odd[i], "%f/%f", &f[0], &f[1]);
        jkp_sscanf(odd[i], " %d", &n[0]);
        jkp_sscanf(odd[i], "%x", &n[0]);
        jkp_atof(odd[i]);
        if (strlen(odd[i]) < 10) jkp_atoi(odd[i]);
    }
    for (int i = 0; i < 5000000; i++) {
        int digits = 1 + any(19), point = any(digits + 1), at = 0;
        if (any(2)) text[at++] = '-';
        for (int d = 0; d < digits; d++) {
            if (d == point) text[at++] = '.';
            text[at++] = '0' + (any(4) ? any(10) : 0);
        }
        text[at] = 0;
        jkp_sscanf(text, "%f", &f[0]);
        if (i % 16 == 0) {
            snprintf(text + at, sizeof(text) - at, " (%d/%x)  name%d %s", (int)any(100000) - 50000, any(0xffffffff), any(99), any(3) ? "end" : "");
            char word[64], last[64];
            jkp_sscanf(text, "%f (%d/%x) %s %s", &f[0], &n[0], &n[1], word, last);
        }
    }
    puts("the same");
    return 0;
}
