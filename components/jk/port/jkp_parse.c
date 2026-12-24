// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Reads numbers and lines of the game's text files. A level is 1 to 3 MB of
// text, its models and movements 5 MB more; the C library's sscanf and strtod
// were two thirds of the work, and the badge has no hardware for double.
//
// The results are the C library's, to the last bit: a build with
// -DJKP_CHECK_PARSE runs both and compares (tools/host, option CHECK_PARSE).
// Anything unusual (infinity, 0x1p3, more than 19 digits, a format that is
// not known here) goes to the C library.
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "jkp_port.h"

// Decimal digits and exponent to the nearest float, ties to even.
// False: let the C library do it.
static bool make_float(uint64_t digits, int exponent, float* out) {
    static const float exact[11] = {1e0f, 1e1f, 1e2f, 1e3f, 1e4f, 1e5f, 1e6f, 1e7f, 1e8f, 1e9f, 1e10f};
    if (digits < (1u << 24) && exponent >= -10 && exponent <= 10) { // both are exact floats: one rounding
        *out = exponent < 0 ? (float)(uint32_t)digits / exact[-exponent] : (float)(uint32_t)digits * exact[exponent];
        return true;
    }
    if (exponent > 0 || exponent < -9) return false;
    static const uint32_t ten[10] = {1, 10, 100, 1000, 10000, 100000, 1000000, 10000000, 100000000, 1000000000};
    int      shift    = __builtin_clzll(digits); // digits is at least 1 << 24
    uint64_t top      = digits << shift;
    uint64_t quotient = top / ten[-exponent]; // 34 bits or more
    bool     rest     = quotient * ten[-exponent] != top;
    int      drop     = 64 - __builtin_clzll(quotient) - 24;
    uint32_t mantissa = quotient >> drop;
    uint64_t lost = quotient & ((1ull << drop) - 1), half = 1ull << (drop - 1);
    if (lost > half || (lost == half && (rest || (mantissa & 1)))) mantissa++;
    union {
        uint32_t bits;
        float    f;
    } u = {((uint32_t)(drop - shift + 23 + 127) << 23) + (mantissa - (1u << 23))}; // a carry makes the next exponent
    *out = u.f;
    return true;
}

// The end of the number, or NULL: not a number that is known here.
static const char* read_float(const char* s, float* out) {
    bool minus = *s == '-';
    if (*s == '-' || *s == '+') s++;
    if (s[0] == '0' && (s[1] | 32) == 'x') return NULL;
    // The first digits in 32 bits: that is all of them for nearly every number of the game.
    const char* start = s;
    uint32_t    first = 0;
    int         exponent = 0;
    bool        point    = false;
    for (;; s++) {
        uint32_t digit = (uint8_t)*s - '0';
        if (digit < 10) {
            if (first >= 400000000) break;
            first = first * 10 + digit;
            exponent -= point;
        } else if (*s == '.' && !point) point = true;
        else break;
    }
    if (s - start == point) return NULL; // no digit
    uint64_t digits = first;
    for (;; s++) {
        uint32_t digit = (uint8_t)*s - '0';
        if (digit < 10) {
            if (digits >= 1000000000000000000ull) return NULL; // would not fit
            digits = digits * 10 + digit;
            exponent -= point;
        } else if (*s == '.' && !point) point = true;
        else break;
    }
    if ((*s | 32) == 'e') return NULL;
    while (digits && exponent < -9 && digits % 10 == 0) digits /= 10, exponent++;
    float value = 0;
    if (digits && !make_float(digits, exponent, &value)) return NULL;
    *out = minus ? -value : value;
    return s;
}

static const char* skip_space(const char* s) {
    while (*s == ' ' || (*s >= '\t' && *s <= '\r')) s++;
    return s;
}

float jkp_atof(const char* s) {
    float       value;
    const char* start = skip_space(s);
    if (!read_float(start, &value)) value = (float)atof(s);
#ifdef JKP_CHECK_PARSE
    float right = (float)atof(s);
    if (memcmp(&right, &value, 4) && right == right) jkp_fatal("jkp_atof is not atof");
#endif
    return value;
}

static const char* read_int(const char* s, int* out) {
    bool     minus = *s == '-';
    unsigned value = 0;
    if (*s == '-' || *s == '+') s++;
    const char* first = s;
    for (; *s >= '0' && *s <= '9'; s++) value = value * 10 + (*s - '0');
    if (s == first || s - first > 9) return NULL;
    *out = minus ? -(int)value : (int)value;
    return s;
}

int jkp_atoi(const char* s) {
    int         value;
    const char* start = skip_space(s);
    if (!read_int(start, &value)) value = atoi(s);
#ifdef JKP_CHECK_PARSE
    if (value != atoi(s)) jkp_fatal("jkp_atoi is not atoi");
#endif
    return value;
}

static const char* read_hex(const char* s, unsigned* out) {
    unsigned value = 0;
    if (s[0] == '0' && (s[1] | 32) == 'x') s += 2;
    const char* first = s;
    for (;; s++) {
        unsigned c = *s;
        if (c - '0' < 10) value = value << 4 | (c - '0');
        else if ((c | 32) - 'a' < 6) value = value << 4 | ((c | 32) - 'a' + 10);
        else break;
    }
    if (s == first || s - first > 8) return NULL;
    *out = value;
    return s;
}

// %d %x %f %s, spaces and plain text. *known false: something else.
static int scan(const char* s, const char* format, va_list args, bool* known) {
    int done = 0;
    for (const char* f = format; *f; f++) {
        if (*f == ' ' || (*f >= '\t' && *f <= '\r')) {
            s = skip_space(s);
            continue;
        }
        if (*f != '%') {
            if (!*s) return done ? done : -1;
            if (*s != *f) return done;
            s++;
            continue;
        }
        f++;
        s = skip_space(s);
        if (*f != 'd' && *f != 'x' && *f != 'f' && *f != 's') return *known = false, 0;
        if (!*s) return done ? done : -1;
        if (*f == 's') {
            char* out = va_arg(args, char*);
            while (*s && *s != ' ' && (*s < '\t' || *s > '\r')) *out++ = *s++;
            *out = 0;
        } else {
            const char* after;
            char        c = *s == '-' || *s == '+' ? s[1] : *s;
            // Not a number at all: the end. Letters may be "inf" or "nan".
            if ((c < '0' || c > '9') && (*f != 'x') && !(*f == 'f' && (c == '.' || isalpha((uint8_t)c)))) {
                if (!c) *known = false;
                return done;
            }
            if (*f == 'd') after = read_int(s, va_arg(args, int*));
            else if (*f == 'x') after = read_hex(s, va_arg(args, unsigned*));
            else after = read_float(s, va_arg(args, float*));
            if (!after) return *known = false, 0;
            s = after;
        }
        done++;
    }
    return done;
}

#ifdef JKP_CHECK_PARSE
// All lines that the engine reads values from: the same number with JKP_UPSTREAM_TEXT=1, which takes upstream's line reader.
uint32_t    jkp_text_sum = 2166136261u, jkp_text_count;
static void add_line(const char* s) {
    jkp_text_count++;
    for (; *s; s++) jkp_text_sum = (jkp_text_sum ^ (uint8_t)*s) * 16777619u;
    jkp_text_sum = (jkp_text_sum ^ 10) * 16777619u;
}
#endif

int jkp_sscanf(const char* s, const char* format, ...) {
#ifdef JKP_CHECK_PARSE
    add_line(s);
#endif
    va_list args;
    bool    known = true;
    va_start(args, format);
    int done = scan(s, format, args, &known);
    va_end(args);
    if (!known) {
        va_start(args, format);
        done = vsscanf(s, format, args);
        va_end(args);
    }
#ifdef JKP_CHECK_PARSE
    static uint32_t unknown;
    if (!known) return jkp_log("PARSE unknown %u: \"%s\" of \"%.60s\"", (unsigned)++unknown, format, s), done;
    // The C library's values go to other places, and are compared there.
    static union {
        uint32_t bits;
        char     text[2048];
    } right[20];
    void* mine[20];
    char  kind[20];
    int   n = 0;
    va_start(args, format);
    for (const char* f = format; *f; f++)
        if (*f == '%') {
            kind[n]   = *++f;
            mine[n++] = va_arg(args, void*);
        }
    va_end(args);
    if (n > 20) jkp_fatal("more than 20 values");
#define RIGHT(i) &right[i], &right[i + 1], &right[i + 2], &right[i + 3], &right[i + 4]
    int count = sscanf(s, format, RIGHT(0), RIGHT(5), RIGHT(10), RIGHT(15));
    bool same = count == done;
    for (int i = 0; i < done && same; i++)
        same = kind[i] == 's' ? !strcmp(mine[i], right[i].text) : !memcmp(mine[i], &right[i], 4);
    if (!same) {
        jkp_log("PARSE wrong: \"%s\" of \"%s\": %d, not %d", format, s, done, count);
        jkp_fatal("jkp_sscanf is not sscanf");
    }
#endif
    return done;
}

void jkp_lower(char* s) {
    for (; *s; s++)
        if (*s >= 'A' && *s <= 'Z') *s += 32;
}

// The next line that is not empty and not a comment, in small letters, up to
// its line end or a '#'. The rules are stdConffile_ReadLine's. The result is
// its length, 0 at the end of the file.
size_t jkp_text_line(void* handle, char* out, size_t room, int* lines) {
    size_t      left;
    const char* start = jkp_text_here(handle, &left);
    const char* from  = start;
    size_t      length = 0;
    if (!start || room < 2) return 0;
    const char* end = start + left;
    while (from < end && !length) {
        if ((size_t)(end - from) < room) { // of a big text only a part is in memory: here is the next one
            jkp_text_skip(handle, from - start);
            start = from = jkp_text_here(handle, &left);
            if (!start || !left) return 0;
            end = start + left;
        }
        const char* stop = (size_t)(end - from) < room - 1 ? end : from + (room - 1);
        ++*lines;
        if (*from == ';' || *from == '#' || *from == '\n' || *from == '\r') {
            const char* next = memchr(from, '\n', stop - from);
            from             = next ? next + 1 : stop;
            continue;
        }
        char* o = out;
        while (from < stop) {
            char c = *from;
            if (c == '#') { // the rest is a comment
                const char* next = memchr(from, '\n', stop - from);
                from             = next ? next + 1 : stop;
                break;
            }
            from++;
            if (c >= 'A' && c <= 'Z') c += 32;
            *o++ = c;
            if (c == '\n') break;
        }
        *o     = 0;
        length = o - out;
    }
    jkp_text_skip(handle, from - start);
    return length;
}

// Cuts a line at spaces and commas. args gets a key and a value for each
// piece: "a=b" gives a and b, "a" gives a twice.
int jkp_split(char* line, char** args, int most) {
#ifdef JKP_CHECK_PARSE
    static char copy[8192];
    const char* right[1024];
    int         count = 0;
    add_line(line);
    snprintf(copy, sizeof(copy), "%s", line);
    for (char* word = strtok(copy, ", \t\n\r"); word && count < 512; word = strtok(NULL, ", \t\n\r")) {
        char* equals         = strchr(word, '=');
        right[2 * count]     = word;
        right[2 * count + 1] = equals ? equals + 1 : word;
        if (equals) *equals = 0;
        count++;
    }
#endif
    int n = 0;
    for (char* p = line; n < most; n++) {
        while (*p == ' ' || *p == ',' || *p == '\t' || *p == '\n' || *p == '\r') p++;
        if (!*p) break;
        char *key = p, *value = p;
        for (; *p && *p != ' ' && *p != ',' && *p != '\t' && *p != '\n' && *p != '\r'; p++)
            if (*p == '=' && value == key) {
                *p    = 0;
                value = p + 1;
            }
        if (p - value > 100) value[100] = 0; // a damaged file: the engine puts names in 128 bytes
        args[2 * n]     = key;
        args[2 * n + 1] = value;
        if (*p) *p++ = 0;
    }
#ifdef JKP_CHECK_PARSE
    bool same = n == count;
    for (int i = 0; i < 2 * n && same; i++) same = !strcmp(args[i], right[i]);
    if (!same) jkp_log("PARSE split: %d pieces, not %d, or another text: %s", n, count, line);
#endif
    return n;
}
