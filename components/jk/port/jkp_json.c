// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// The engine's settings files (General/stdJSON.h) in plain C: one object with
// numbers, booleans, texts and lists of bytes, like upstream's files.
//
// Upstream reads and writes the whole file for each value: about 150 times
// for one player. Here each file is read once and stays in memory, and
// jkp_settings_turn() writes the changed ones a moment after the last change.
//
// All files are in player/, also those that upstream keeps in the working
// folder. A damaged file gives the values that can still be read.
#include <stdlib.h>
#include <string.h>

#include "General/stdJSON.h"
#include "jk.h"
#include "jkp_files.h"

typedef enum { V_INT, V_FLOAT, V_BOOL, V_TEXT, V_BYTES } type_t;

typedef struct entry {
    struct entry* next;
    char*         key;
    type_t        type;
    uint32_t      size; // of data
    union {
        int32_t i;
        float   f;
        char*   data;
    };
} entry_t;

typedef struct doc {
    struct doc* next;
    char*       path;
    entry_t*    entries;
    bool        changed;
} doc_t;

static doc_t*  s_docs;
static int64_t s_changed_us;

static void clear(entry_t* e) {
    if (e->type == V_TEXT || e->type == V_BYTES) free(e->data);
    e->data = NULL;
    e->type = V_INT;
}

static entry_t* find(doc_t* d, const char* key, bool add) {
    entry_t** at = &d->entries;
    for (; *at; at = &(*at)->next)
        if (!strcmp((*at)->key, key)) return *at;
    if (!add) return NULL;
    entry_t* e = calloc(1, sizeof(*e));
    if (e) e->key = strdup(key);
    if (e && !e->key) {
        free(e);
        e = NULL;
    }
    return *at = e;
}

static void changed(doc_t* d) {
    d->changed   = true;
    s_changed_us = jkp_clock_us();
}

// --- Reading ---

typedef struct {
    const char *at, *end;
} text_t;

static void space(text_t* t) {
    while (t->at < t->end && (*t->at == ' ' || *t->at == '\t' || *t->at == '\r' || *t->at == '\n')) t->at++;
}

static bool sign(text_t* t, char c) {
    space(t);
    if (t->at >= t->end || *t->at != c) return false;
    t->at++;
    return true;
}

static int hex4(text_t* t) {
    int value = 0;
    if (t->end - t->at < 4) return -1;
    for (int i = 0; i < 4; i++) {
        char c = *t->at++;
        int  n = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1;
        if (n < 0) return -1;
        value = value << 4 | n;
    }
    return value;
}

static int put_utf8(char* out, uint32_t c) {
    if (c < 0x80) return out[0] = c, 1;
    if (c < 0x800) return out[0] = 0xc0 | c >> 6, out[1] = 0x80 | (c & 63), 2;
    if (c < 0x10000) return out[0] = 0xe0 | c >> 12, out[1] = 0x80 | (c >> 6 & 63), out[2] = 0x80 | (c & 63), 3;
    out[0] = 0xf0 | c >> 18, out[1] = 0x80 | (c >> 12 & 63), out[2] = 0x80 | (c >> 6 & 63), out[3] = 0x80 | (c & 63);
    return 4;
}

// A text between quotes, as a new string; NULL when it is damaged.
static char* quoted(text_t* t) {
    if (!sign(t, '"')) return NULL;
    const char* stop = t->at;
    while (stop < t->end && *stop != '"') stop += *stop == '\\' ? 2 : 1;
    if (stop >= t->end) return NULL;
    char* out = malloc(stop - t->at + 1); // no escape is longer than its text
    int   n   = 0;
    if (!out) return NULL;
    while (t->at < stop) {
        char c = *t->at++;
        if (c != '\\') {
            out[n++] = c;
            continue;
        }
        c = *t->at++;
        if (c == 'u') {
            int code = hex4(t);
            if (code >= 0xd800 && code < 0xdc00 && t->end - t->at >= 6 && t->at[0] == '\\' && t->at[1] == 'u') {
                t->at += 2;
                int low = hex4(t);
                code    = low < 0 ? -1 : 0x10000 + ((code - 0xd800) << 10) + (low & 0x3ff);
            }
            if (code < 0 || t->at > stop) {
                free(out);
                return NULL;
            }
            if (code) n += put_utf8(out + n, code);
        } else out[n++] = c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c == 'b' ? '\b' : c == 'f' ? '\f' : c;
    }
    out[n] = 0;
    t->at  = stop + 1;
    return out;
}

static bool word(text_t* t, const char* what) {
    size_t n = strlen(what);
    if ((size_t)(t->end - t->at) < n || memcmp(t->at, what, n)) return false;
    t->at += n;
    return true;
}

static bool value(text_t* t, entry_t* e) {
    space(t);
    if (t->at >= t->end) return false;
    if (*t->at == '"') {
        e->data = quoted(t);
        e->type = e->data ? V_TEXT : V_INT;
        e->size = e->data ? strlen(e->data) : 0;
        return e->data != NULL;
    }
    if (*t->at == '[') {
        t->at++;
        uint32_t room = 16;
        e->type       = V_BYTES;
        e->size       = 0;
        e->data       = malloc(room);
        while (e->data && !sign(t, ']')) {
            char* after;
            long  byte = strtol(t->at, &after, 10); // the text ends with a zero byte
            if (after == t->at || byte < 0 || byte > 255) return false;
            t->at = after;
            if (e->size == room) {
                char* more = realloc(e->data, room *= 2);
                if (!more) return false;
                e->data = more;
            }
            e->data[e->size++] = byte;
            sign(t, ',');
        }
        return e->data != NULL;
    }
    if (word(t, "true") || word(t, "false")) {
        e->type = V_BOOL;
        e->i    = t->at[-2] == 'u';
        return true;
    }
    char* after;
    long  whole = strtol(t->at, &after, 10);
    if (after == t->at && *after != '.') return false;
    if (*after == '.' || (*after | 32) == 'e') {
        e->type = V_FLOAT;
        e->f    = strtof(t->at, &after);
        if (after == t->at || !(e->f - e->f == 0)) return false; // not a number, or infinite
    } else {
        e->type = V_INT;
        e->i    = whole;
    }
    t->at = after;
    return true;
}

static void parse(doc_t* d, const char* data, uint32_t size) {
    text_t t    = {data, data + size};
    bool   good = sign(&t, '{');
    if (good && sign(&t, '}')) return;
    while (good) {
        char* key = quoted(&t);
        good      = key && sign(&t, ':');
        if (good) {
            entry_t* e = find(d, key, true);
            good       = e != NULL;
            if (e) {
                clear(e);
                good = value(&t, e);
                if (!good) { // take it out again: it is the last one, or an older value of the same name
                    entry_t** at = &d->entries;
                    while (*at != e) at = &(*at)->next;
                    *at = e->next;
                    clear(e);
                    free(e->key);
                    free(e);
                }
            }
        }
        free(key);
        if (good && sign(&t, '}')) return;
        good = good && sign(&t, ',');
    }
    jkp_log("SETTINGS %s is damaged at byte %d: the rest gets its standard values", d->path, (int)(t.at - data));
}

static doc_t* open_doc(const char* name) {
    char path[200], plain[180];
    snprintf(plain, sizeof(plain), "%s%s", strpbrk(name, "/\\") ? "" : "player/", name);
    jkp_path(path, sizeof(path), plain);
    for (doc_t* d = s_docs; d; d = d->next)
        if (!strcasecmp(d->path, path)) return d;
    doc_t* d = calloc(1, sizeof(*d));
    if (d) d->path = strdup(path);
    if (!d || !d->path) jkp_fatal("Not enough memory for the settings.");
    uint32_t size = 0;
    uint8_t* data = jkp_file_load(path, &size);
    if (data) parse(d, (const char*)data, size);
    free(data);
    d->next = s_docs;
    return s_docs = d;
}

// The files of a folder that is deleted.
void jkp_settings_forget(const char* folder) {
    char path[200];
    jkp_path(path, sizeof(path), folder);
    size_t n = strlen(path);
    for (doc_t* d = s_docs; d; d = d->next)
        if (!strncasecmp(d->path, path, n) && d->path[n] == '/') {
            stdJSON_EraseAll(d->path);
            d->changed = false;
        }
}

// --- Writing ---

typedef struct {
    char*    data;
    uint32_t size, room;
} buffer_t;

static void put(buffer_t* b, const char* text, uint32_t n) {
    if (b->size + n > b->room) {
        uint32_t room = b->room ? b->room : 4096;
        while (b->size + n > room) room *= 2;
        char* bigger = aligned_alloc(128, room);
        if (bigger && b->size) memcpy(bigger, b->data, b->size);
        free(b->data);
        b->data = bigger;
        b->room = bigger ? room : 0;
        if (!bigger) {
            b->size = 0;
            return;
        }
    }
    memcpy(b->data + b->size, text, n);
    b->size += n;
}

static void put_quoted(buffer_t* b, const char* text) {
    put(b, "\"", 1);
    for (; *text; text++) {
        char out[8];
        if (*text == '"' || *text == '\\') put(b, out, snprintf(out, sizeof(out), "\\%c", *text));
        else if ((uint8_t)*text < 32) put(b, out, snprintf(out, sizeof(out), "\\u%04x", *text));
        else put(b, text, 1);
    }
    put(b, "\"", 1);
}

static bool write_doc(doc_t* d) {
    buffer_t b = {0};
    char     out[48];
    put(&b, "{", 1);
    for (entry_t* e = d->entries; e; e = e->next) {
        put(&b, e == d->entries ? "\n    " : ",\n    ", e == d->entries ? 5 : 6);
        put_quoted(&b, e->key);
        put(&b, ": ", 2);
        switch (e->type) {
            case V_INT: put(&b, out, snprintf(out, sizeof(out), "%d", (int)e->i)); break;
            case V_BOOL: put(&b, e->i ? "true" : "false", e->i ? 4 : 5); break;
            case V_TEXT: put_quoted(&b, e->data); break;
            case V_FLOAT: {
                int n = snprintf(out, sizeof(out), "%.9g", (double)e->f); // 9 digits give the same float back
                if (!strpbrk(out, ".e")) n += snprintf(out + n, sizeof(out) - n, ".0");
                put(&b, out, n);
                break;
            }
            case V_BYTES:
                put(&b, "[", 1);
                for (uint32_t i = 0; i < e->size; i++) put(&b, out, snprintf(out, sizeof(out), "%s%d", i ? "," : "", (uint8_t)e->data[i]));
                put(&b, "]", 1);
                break;
        }
    }
    put(&b, "\n}\n", 3);
    bool good = b.data && b.size > 3 && b.data[0] == '{' && jkp_file_replace(d->path, b.data, b.size);
    free(b.data);
    return good;
}

void jkp_settings_write(void) {
    for (doc_t* d = s_docs; d; d = d->next)
        if (d->changed) {
            d->changed = false; // after a failure: with the next change, not on each turn
            write_doc(d);
        }
    s_changed_us = 0;
}

void jkp_settings_turn(void) {
    if (s_changed_us && jkp_clock_us() - s_changed_us > 1000000) jkp_settings_write();
}

// --- The engine's functions ---

static entry_t* lookup(const char* file, const char* key) { return file && key ? find(open_doc(file), key, false) : NULL; }

static int save(const char* file, const char* key, entry_t new) {
    if (!file || !key) return 0;
    doc_t*   d = open_doc(file);
    entry_t* e = find(d, key, true);
    if (!e) return 0;
    bool data = new.type == V_TEXT || new.type == V_BYTES;
    if (e->type == new.type && (data ? e->size == new.size && !memcmp(e->data, new.data, new.size) : e->i == new.i)) return 1;
    if (data) {
        char* copy = malloc(new.size + 1);
        if (!copy) return 0;
        memcpy(copy, new.data, new.size);
        copy[new.size] = 0;
        new.data       = copy;
    }
    clear(e);
    e->type = new.type;
    e->size = new.size;
    if (data) e->data = new.data;
    else e->i = new.i;
    changed(d);
    return 1;
}

int stdJSON_SaveInt(const char* file, const char* key, int val) { return save(file, key, (entry_t){.type = V_INT, .i = val}); }
int stdJSON_SaveBool(const char* file, const char* key, int val) { return save(file, key, (entry_t){.type = V_BOOL, .i = !!val}); }
int stdJSON_SaveFloat(const char* file, const char* key, flex_t val) {
    if (!(val - val == 0)) return 0; // JSON has no word for it
    return save(file, key, (entry_t){.type = V_FLOAT, .f = val});
}
int stdJSON_SaveBytes(const char* file, const char* key, uint8_t* data, uint32_t size) {
    return data ? save(file, key, (entry_t){.type = V_BYTES, .size = size, .data = (char*)data}) : 0;
}
int stdJSON_SetString(const char* file, const char* key, const char* text) {
    return text ? save(file, key, (entry_t){.type = V_TEXT, .size = strlen(text), .data = (char*)text}) : 0;
}
int stdJSON_SetWString(const char* file, const char* key, const char16_t* text) {
    char out[1024];
    int  n = 0;
    if (!text) return 0;
    for (; *text && n < (int)sizeof(out) - 5; text++) {
        uint32_t c = *text;
        if (c >= 0xd800 && c < 0xdc00 && text[1] >= 0xdc00 && text[1] < 0xe000) c = 0x10000 + ((c - 0xd800) << 10) + (*++text & 0x3ff);
        n += put_utf8(out + n, c);
    }
    out[n] = 0;
    return stdJSON_SetString(file, key, out);
}

// A value that is not there yet is written with its standard value, as upstream does.
int stdJSON_GetInt(const char* file, const char* key, int standard) {
    entry_t* e = lookup(file, key);
    if (e && (e->type == V_INT || e->type == V_BOOL)) return e->i;
    if (e && e->type == V_FLOAT && e->f > -2e9f && e->f < 2e9f) return (int)e->f;
    stdJSON_SaveInt(file, key, standard);
    return standard;
}
flex_t stdJSON_GetFloat(const char* file, const char* key, flex_t standard) {
    entry_t* e = lookup(file, key);
    if (e && e->type == V_FLOAT) return e->f;
    if (e && e->type == V_INT) return e->i;
    stdJSON_SaveFloat(file, key, standard);
    return standard;
}
int stdJSON_GetBool(const char* file, const char* key, int standard) {
    entry_t* e = lookup(file, key);
    if (e && (e->type == V_INT || e->type == V_BOOL)) return e->i != 0;
    stdJSON_SaveBool(file, key, standard);
    return standard;
}
int stdJSON_GetBytes(const char* file, const char* key, uint8_t* data, uint32_t size) {
    if (!data) return 0;
    entry_t* e = lookup(file, key);
    if (e && e->type == V_BYTES && e->size == size) memcpy(data, e->data, size);
    else stdJSON_SaveBytes(file, key, data, size);
    return 1;
}
int stdJSON_GetString(const char* file, const char* key, char* out, int size, const char* standard) {
    if (!out || size <= 0 || !standard) return 0;
    entry_t* e = lookup(file, key);
    if (!e || e->type != V_TEXT) stdJSON_SetString(file, key, standard);
    snprintf(out, size, "%s", e && e->type == V_TEXT ? e->data : standard);
    return 1;
}
int stdJSON_GetWString(const char* file, const char* key, char16_t* out, int size, const char16_t* standard) {
    if (!out || size <= 0 || !standard) return 0;
    entry_t* e = lookup(file, key);
    int      n = 0;
    if (!e || e->type != V_TEXT) {
        stdJSON_SetWString(file, key, standard);
        for (; standard[n] && n < size - 1; n++) out[n] = standard[n];
        out[n] = 0;
        return 1;
    }
    for (const uint8_t* p = (const uint8_t*)e->data; *p && n < size - 1;) {
        int      more = *p < 0x80 ? 0 : *p < 0xe0 ? 1 : *p < 0xf0 ? 2 : 3;
        uint32_t c    = more == 0 ? *p : *p & (0x3f >> more);
        p++;
        for (; more && (*p & 0xc0) == 0x80; more--) c = c << 6 | (*p++ & 63);
        if (c < 0x10000) out[n++] = c;
        else if (n < size - 2) {
            out[n++] = 0xd800 + ((c - 0x10000) >> 10 & 0x3ff);
            out[n++] = 0xdc00 + (c & 0x3ff);
        }
    }
    out[n] = 0;
    return 1;
}

int stdJSON_IterateKeys(const char* file, stdJSONCallback_t callback, void* context) {
    if (!file) return 0;
    for (entry_t* e = open_doc(file)->entries; e && callback; e = e->next) callback(e->key, e->type == V_TEXT ? e->data : "", context);
    return 1;
}
int stdJSON_EraseKey(const char* file, const char* key) {
    if (!file || !key) return 0;
    doc_t* d = open_doc(file);
    for (entry_t** at = &d->entries; *at; at = &(*at)->next) {
        entry_t* e = *at;
        if (strcmp(e->key, key)) continue;
        *at = e->next;
        clear(e);
        free(e->key);
        free(e);
        changed(d);
        break;
    }
    return 1;
}
int stdJSON_EraseAll(const char* file) {
    if (!file) return 0;
    doc_t* d = open_doc(file);
    while (d->entries) {
        entry_t* e = d->entries;
        d->entries = e->next;
        clear(e);
        free(e->key);
        free(e);
    }
    changed(d);
    return 1;
}
