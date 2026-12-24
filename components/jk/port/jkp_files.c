// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// All the engine's files on the card. The engine calls a table of functions
// (HostServices); this file fills the table. There are three kinds of file:
//
// - An archive (.gob) is read in aligned blocks, and the blocks stay in
//   PSRAM. The SD controller writes only into aligned memory: a small stdio
//   read goes sector by sector through a buffer, four times slower. The
//   archives never change, so each one is opened once and stays open.
// - Any other file is read whole into memory when it is opened: they are the
//   players' files, a few hundred KB at most.
// - A file to write is collected in memory. Closing it writes "<name>.new",
//   reads that back, and only then takes away the old file and gives the new
//   one its name (FAT cannot rename over a file). A full card or a power cut
//   leaves the old file, or a complete .new file that the next start takes.
//
// A saved game ends with its length and checksums; a damaged one is refused
// before the engine reads any of it. A player's file (.plr, text) ends with a
// comment with its checksum, and the one before it is kept as .bak.
//
// Only the game's task calls this. Big buffers are over 128 bytes, which
// malloc and aligned_alloc on the badge take from PSRAM.
#include "jkp_files.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "jk.h"
#include "stdPlatform.h"
#include "types.h"

#define SECTOR       512
#define ALIGNED      128 // the card's DMA and the L2 cache
#define BLOCK_SIZE   (16 * 1024)
#define BLOCKS       96 // 1.5 MB
#define ARCHIVES     12 // each is an open file; the card has 20
#define OPEN_FILES   24
#define NEW_SUFFIX   ".new"
#define SAVE_MAGIC   0x31504B4Au // "JKP1"
#define SAVE_HEADER  0x62Cu      // what the list of saved games reads

_Static_assert(SAVE_HEADER == sizeof(sithGamesave_Header), "the header of a saved game");

typedef struct {
    uint32_t magic, length, header_crc, crc;
} save_end_t;

typedef struct {
    char*    path;
    int      fd;
    uint32_t size;
    int16_t* slot_of; // for each block of the file: where it is in the cache, or -1
} archive_t;

typedef struct {
    uint32_t used, index;
    int      archive; // -1: free
} block_t;

typedef enum { FREE, ARCHIVE, MEMORY, WRITER } kind_t;

typedef struct {
    kind_t   kind;
    int      archive;
    uint32_t at, size, room;
    uint8_t* data;
    char     path[200];
} file_t;

static archive_t s_archives[ARCHIVES];
static block_t   s_blocks[BLOCKS];
static uint8_t*  s_memory;
static uint32_t  s_clock;
static file_t    s_files[OPEN_FILES];
static bool      s_write_ok = true;

static atomic_bool s_writing, s_closed;

jkp_file_stats_t jkp_file_stats;

static uint8_t* aligned(uint32_t size) { return aligned_alloc(ALIGNED, (size + ALIGNED - 1) & ~(ALIGNED - 1)); }

static uint32_t crc(uint32_t start, const void* data, uint32_t size) {
    // The nibble table: 64 bytes, in the cache at once.
    static const uint32_t table[16] = {0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4,
                                       0x4db26158, 0x5005713c, 0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c,
                                       0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c};
    uint32_t       c = ~start;
    const uint8_t* p = data;
    while (size--) {
        c ^= *p++;
        c = (c >> 4) ^ table[c & 15];
        c = (c >> 4) ^ table[c & 15];
    }
    return ~c;
}

static const char* name_of(const char* path) {
    size_t folder = strlen(jkp_config.folder);
    return !strncmp(path, jkp_config.folder, folder) && path[folder] == '/' ? path + folder + 1 : path;
}

static void __attribute__((noreturn)) unreadable(const char* path) {
    char text[300];
    snprintf(text, sizeof(text), "The file %s could not be read.\n\nIs the SD card still in the badge?", name_of(path));
    jkp_fatal(text);
}

void jkp_file_damaged(const char* path, const char* what) {
    char text[300];
    snprintf(text, sizeof(text), "The game file %s is %s.\n\nCopy it to the SD card again.", name_of(path), what);
    jkp_fatal(text);
}

// --- Archives ---

static bool read_card(archive_t* a, uint32_t position, uint8_t* out, uint32_t bytes) {
    // Once more after an error: a card can miss one command.
    for (int attempt = 0; attempt < 2; attempt++) {
        if (a->fd < 0) a->fd = open(a->path, O_RDONLY);
        uint32_t done    = 0;
        int64_t  started = jkp_clock_us();
        if (a->fd >= 0 && lseek(a->fd, position, SEEK_SET) == (off_t)position)
            while (done < bytes) {
                ssize_t got = read(a->fd, out + done, bytes - done);
                if (got <= 0) break;
                done += got;
            }
        jkp_file_stats.us += jkp_clock_us() - started;
        jkp_file_stats.reads++;
        jkp_file_stats.bytes += done;
        if (done == bytes) return true;
        jkp_log("FILES %s: %u of %u bytes at %u, error %d", a->path, (unsigned)done, (unsigned)bytes, (unsigned)position, errno);
        if (a->fd >= 0) close(a->fd);
        a->fd = -1;
    }
    return false;
}

static const uint8_t* block(int id, uint32_t index) {
    archive_t* a    = &s_archives[id];
    int        slot = a->slot_of[index];
    if (slot < 0) {
        slot = 0;
        for (int i = 1; i < BLOCKS; i++)
            if (s_blocks[i].used < s_blocks[slot].used) slot = i;
        block_t* b = &s_blocks[slot];
        if (b->archive >= 0) s_archives[b->archive].slot_of[b->index] = -1;
        b->archive         = -1;
        b->used            = 0;
        uint32_t position  = index * BLOCK_SIZE;
        uint32_t bytes     = a->size - position < BLOCK_SIZE ? a->size - position : BLOCK_SIZE;
        if (!read_card(a, position, s_memory + slot * BLOCK_SIZE, bytes)) unreadable(a->path);
        b->archive        = id;
        b->index          = index;
        a->slot_of[index] = slot;
    }
    s_blocks[slot].used = ++s_clock;
    return s_memory + slot * BLOCK_SIZE;
}

static uint32_t archive_read(int id, uint32_t position, void* out, uint32_t bytes) {
    uint32_t size = s_archives[id].size;
    if (position >= size) return 0;
    if (bytes > size - position) bytes = size - position;
    if (jkp_config.trace) jkp_log("READ %d %u %u", id, (unsigned)position, (unsigned)bytes);
    for (uint32_t done = 0; done < bytes;) {
        uint32_t       offset = (position + done) % BLOCK_SIZE;
        uint32_t       part   = bytes - done < BLOCK_SIZE - offset ? bytes - done : BLOCK_SIZE - offset;
        const uint8_t* memory = block(id, (position + done) / BLOCK_SIZE);
        memcpy((uint8_t*)out + done, memory + offset, part);
        done += part;
    }
    return bytes;
}

// Room for another one: the menus open each episode on the card once, to read its name.
static int archive_drop(void) {
    for (int id = 0; id < ARCHIVES; id++) {
        bool used = false;
        for (int i = 0; i < OPEN_FILES; i++) used |= s_files[i].kind == ARCHIVE && s_files[i].archive == id;
        if (used) continue;
        for (int i = 0; i < BLOCKS; i++)
            if (s_blocks[i].archive == id) s_blocks[i] = (block_t){.archive = -1};
        archive_t* a = &s_archives[id];
        if (a->fd >= 0) close(a->fd);
        free(a->slot_of);
        free(a->path);
        memset(a, 0, sizeof(*a));
        return id;
    }
    return -1;
}

static int archive_open(const char* path) {
    int id = -1;
    for (int i = 0; i < ARCHIVES; i++) {
        if (s_archives[i].path && !strcasecmp(s_archives[i].path, path)) return i;
        if (!s_archives[i].path && id < 0) id = i;
    }
    int fd = open(path, O_RDONLY);
    if (fd < 0) return -1;
    if (id < 0) id = archive_drop();
    if (id < 0) {
        jkp_log("FILES more than %d archives in use, %s is left out", ARCHIVES, path);
        close(fd);
        return -1;
    }
    if (!s_memory) {
        s_memory = aligned(BLOCKS * BLOCK_SIZE);
        if (!s_memory) jkp_fatal("Not enough memory to read the game's files.");
        for (int i = 0; i < BLOCKS; i++) s_blocks[i].archive = -1;
    }
    archive_t* a      = &s_archives[id];
    off_t      size   = lseek(fd, 0, SEEK_END);
    uint32_t   blocks = size > 0 ? (uint32_t)(size + BLOCK_SIZE - 1) / BLOCK_SIZE : 0;
    a->slot_of        = blocks ? malloc(blocks * sizeof(int16_t)) : NULL;
    a->path           = a->slot_of ? strdup(path) : NULL;
    if (!a->path) {
        free(a->slot_of);
        close(fd);
        return -1;
    }
    memset(a->slot_of, 0xff, blocks * sizeof(int16_t));
    a->fd   = fd;
    a->size = size;
    jkp_file_stats.opens++;
    return id;
}

// A whole file of an archive, for text: straight into its own memory when it
// is large. `base` is what to free.
void* jkp_archive_whole(intptr_t handle, uint32_t position, uint32_t size, void** base) {
    file_t* f = (file_t*)handle;
    if (f->kind != ARCHIVE || position > f->size || size > f->size - position) return NULL;
    if (size < BLOCK_SIZE) {
        *base = malloc(size + 1);
        return *base && archive_read(f->archive, position, *base, size) == size ? *base : NULL;
    }
    uint32_t from = position & ~(SECTOR - 1), end = (position + size + SECTOR - 1) & ~(SECTOR - 1);
    if (end > f->size) end = f->size;
    if (jkp_config.trace) jkp_log("WHOLE %d %u %u", f->archive, (unsigned)position, (unsigned)size);
    uint8_t* memory = aligned(end - from + 1);
    *base           = memory;
    if (!memory) return NULL;
    if (!read_card(&s_archives[f->archive], from, memory, end - from)) unreadable(f->path);
    return memory + (position - from);
}

// For each file in the list of an archive.
void jkp_archive_entry(intptr_t handle, uint32_t offset, int32_t size, char* name, size_t room) {
    file_t* f      = (file_t*)handle;
    name[room - 1] = 0;
    jkp_lower(name);
    if (size < 0 || offset > f->size || (uint32_t)size > f->size - offset) jkp_file_damaged(f->path, "cut off or damaged");
}

// Not there is the engine's problem; there and not readable is worth a message.
void jkp_archive_unopened(const char* path) {
    char full[200];
    jkp_path(full, sizeof(full), path);
    if (access(full, F_OK) == 0) jkp_file_damaged(full, "empty, or cannot be read");
}

bool jkp_archive_holds(intptr_t handle, uint32_t offset, uint32_t count, uint32_t size) {
    file_t* f = (file_t*)handle;
    return offset <= f->size && count && count <= (f->size - offset) / size;
}

// --- Other files ---

uint8_t* jkp_file_load(const char* path, uint32_t* size) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return NULL;
    jkp_file_stats.opens++;
    off_t    length = lseek(fd, 0, SEEK_END);
    uint8_t* data   = length >= 0 && length < 16 * 1024 * 1024 ? aligned(length + 2) : NULL;
    uint32_t done   = 0;
    if (data && lseek(fd, 0, SEEK_SET) == 0)
        while (done < (uint32_t)length) {
            ssize_t got = read(fd, data + done, length - done);
            if (got <= 0) break;
            done += got;
        }
    close(fd);
    jkp_file_stats.bytes += done;
    if (!data || done != (uint32_t)length) {
        jkp_log("FILES %s: could not be read (%u of %d bytes)", path, (unsigned)done, (int)length);
        free(data);
        return NULL;
    }
    data[done] = data[done + 1] = 0;
    *size                       = done;
    return data;
}

static bool has_ending(const char* path, const char* ending) {
    size_t n = strlen(path);
    if (n > 4 && !strcasecmp(path + n - 4, NEW_SUFFIX)) n -= 4;
    return n > 4 && !strncasecmp(path + n - 4, ending, 4);
}
static bool is_save(const char* path) { return has_ending(path, ".jks"); }
static bool is_player(const char* path) { return has_ending(path, ".plr"); }

#define PLAYER_END "# check "

// A player's file without the comment is one from elsewhere, or changed by hand: good.
static bool player_is_good(const uint8_t* data, uint32_t size) {
    unsigned check = 0;
    int      mark  = (int)size - (int)(sizeof(PLAYER_END) - 1 + 9);
    if (size < 40) return false;
    if (memcmp(data + mark, PLAYER_END, sizeof(PLAYER_END) - 1)) // the last part must be there, or it was cut off
        return strstr((const char*)data, PLAYER_END) == NULL && strstr((const char*)data, "numCutscenes") != NULL;
    sscanf((const char*)data + mark + sizeof(PLAYER_END) - 1, "%x", &check);
    return check == crc(0, data, mark);
}

static void backup_name(char* out, size_t size, const char* path) {
    snprintf(out, size, "%.*s.bak", (int)strlen(path) - 4, path);
}

// A player's file, or the one before it.
static uint8_t* load_player(const char* path, uint32_t* size) {
    char     backup[210];
    uint8_t* data = jkp_file_load(path, size);
    if (data && player_is_good(data, *size)) return data;
    bool damaged = data != NULL;
    free(data);
    backup_name(backup, sizeof(backup), path);
    data = jkp_file_load(backup, size);
    if (damaged || data) jkp_log("FILES %s is %s, the one before it is %s", path, damaged ? "damaged" : "missing", data ? "there" : "missing too");
    if (data && player_is_good(data, *size)) return data;
    free(data);
    return NULL;
}

// 0: not a complete saved game; otherwise its size without the end mark.
static uint32_t save_size(const uint8_t* data, uint32_t size) {
    save_end_t end;
    if (size < SAVE_HEADER + sizeof(end)) return 0;
    size -= sizeof(end);
    memcpy(&end, data + size, sizeof(end));
    return end.magic == SAVE_MAGIC && end.length == size && end.crc == crc(0, data, size) ? size : 0;
}

// The list of saved games reads only the header of each.
static uint8_t* read_save_header(const char* path, uint32_t* size) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return NULL;
    save_end_t end    = {0};
    uint8_t*   data   = aligned(SAVE_HEADER);
    off_t      length = lseek(fd, 0, SEEK_END) - (off_t)sizeof(end);
    bool good = data && length >= (off_t)SAVE_HEADER && lseek(fd, length, SEEK_SET) == length &&
                read(fd, &end, sizeof(end)) == (ssize_t)sizeof(end) && lseek(fd, 0, SEEK_SET) == 0 &&
                read(fd, data, SAVE_HEADER) == (ssize_t)SAVE_HEADER && end.magic == SAVE_MAGIC &&
                end.length == (uint32_t)length && end.header_crc == crc(0, data, SAVE_HEADER);
    close(fd);
    if (!good) {
        jkp_log("FILES %s is damaged", path);
        free(data);
        return NULL;
    }
    *size = SAVE_HEADER;
    return data;
}

jkp_save_state_t jkp_save_check(const char* path) {
    char     full[200];
    uint32_t size = 0;
    size_t length = jkp_path(full, sizeof(full), path);
    if (!length || full[length - 1] == '/') return JKP_SAVE_MISSING; // nothing saved yet: the folder's name
    uint8_t* data = jkp_file_load(full, &size);
    if (!data) return access(full, F_OK) == 0 ? JKP_SAVE_DAMAGED : JKP_SAVE_MISSING;
    bool good = save_size(data, size) != 0;
    free(data);
    if (!good) jkp_log("FILES %s is damaged", full);
    return good ? JKP_SAVE_GOOD : JKP_SAVE_DAMAGED;
}

static bool same_as_on_card(const char* path, const void* data, uint32_t size) {
    struct stat info;
    if (size > 64 * 1024 || stat(path, &info) != 0 || (uint32_t)info.st_size != size) return false;
    uint32_t old_size = 0;
    uint8_t* old      = jkp_file_load(path, &old_size);
    bool     same     = old && old_size == size && !memcmp(old, data, size);
    free(old);
    return same;
}

static bool replace(const char* path, const void* data, uint32_t size) {
    char part[210];
    snprintf(part, sizeof(part), "%s" NEW_SUFFIX, path);
    if (same_as_on_card(path, data, size)) return true;
    int64_t  started = jkp_clock_us();
    uint32_t done    = 0;
    int      fd      = open(part, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    int      error   = errno;
    if (fd >= 0) {
        while (done < size) {
            uint32_t bytes = size - done < BLOCK_SIZE ? size - done : BLOCK_SIZE;
            ssize_t  put   = write(fd, (const uint8_t*)data + done, bytes);
            if (put <= 0) break;
            done += put;
        }
        bool good = done == size && fsync(fd) == 0;
        error     = errno;
        if (close(fd) != 0) good = false;
        uint32_t back_size = 0;
        uint8_t* back      = good ? jkp_file_load(part, &back_size) : NULL;
        good               = back && back_size == size && !memcmp(back, data, size);
        free(back);
        if (good) {
            if (is_player(path)) {
                char backup[210];
                backup_name(backup, sizeof(backup), path);
                remove(backup);
                rename(path, backup);
            }
            remove(path);
            if (rename(part, path) == 0) {
                jkp_log("FILES wrote %s, %u bytes in %d ms", name_of(path), (unsigned)size, (int)((jkp_clock_us() - started) / 1000));
                return true;
            }
            error = errno; // the complete .new file is taken at the next start
        } else remove(part);
    }
    jkp_log("FILES could not write %s: %u of %u bytes, error %d", path, (unsigned)done, (unsigned)size, error);
    return false;
}

// `data` should be aligned, for speed only.
bool jkp_file_replace(const char* path, const void* data, uint32_t size) {
    atomic_store(&s_writing, true);
    bool good = !atomic_load(&s_closed) && replace(path, data, size);
    atomic_store(&s_writing, false);
    return good;
}

// Any task, before a restart: a write that is busy ends first, and no other begins.
void jkp_files_close(void) {
    atomic_store(&s_closed, true);
    for (int i = 0; i < 300 && atomic_load(&s_writing); i++) usleep(10000);
}

// .new files that a power cut left. Only the players' folders have them.
static void recover(const char* folder, int depth) {
    DIR* dir = opendir(folder);
    if (!dir) return;
    char names[8][200];
    int  count = 0;
    for (struct dirent* e; (e = readdir(dir)) != NULL;) {
        if (e->d_name[0] == '.' || strlen(folder) + strlen(e->d_name) + 2 > sizeof(names[0])) continue;
        char path[460];
        snprintf(path, sizeof(path), "%s/%s", folder, e->d_name);
        size_t n = strlen(path);
        if (e->d_type == DT_DIR) {
            if (depth < 1) recover(path, depth + 1);
        } else if (count < 8 && n > 4 && !strcasecmp(path + n - 4, NEW_SUFFIX)) strcpy(names[count++], path);
    }
    closedir(dir);
    for (int i = 0; i < count; i++) {
        char path[200];
        snprintf(path, sizeof(path), "%.*s", (int)strlen(names[i]) - 4, names[i]);
        uint32_t size = 0;
        uint8_t* data = access(path, F_OK) == 0 ? NULL : jkp_file_load(names[i], &size);
        // The old file goes only after the new one was found complete, so a .new file without it is complete.
        bool good = data && size && (!is_save(path) || save_size(data, size)) && (!is_player(path) || player_is_good(data, size));
        free(data);
        if (good && rename(names[i], path) == 0) jkp_log("FILES %s is back after an interrupted write", name_of(path));
        else remove(names[i]);
    }
}

void jkp_files_start(void) {
    char folder[160];
    jkp_path(folder, sizeof(folder), "player");
    mkdir(folder, 0777);
    recover(folder, 0);
}

bool jkp_write_ok(void) {
    bool ok    = s_write_ok;
    s_write_ok = true;
    return ok;
}

// --- The engine's functions ---

static stdFile_t file_open(const char* name, const char* mode) {
    file_t* f = NULL;
    for (int i = 0; i < OPEN_FILES && !f; i++)
        if (s_files[i].kind == FREE) f = &s_files[i];
    if (!f || !name || !name[0]) return 0;
    memset(f, 0, sizeof(*f));
    jkp_path(f->path, sizeof(f->path), name);
    size_t n = strlen(f->path);
    if (!n || f->path[n - 1] == '/') return 0;
    if (mode[0] == 'w') {
        f->room = !is_save(f->path) ? 8 * 1024 : jkp_config.mots ? 896 * 1024 : 704 * 1024; // the largest saved game is 675 KB, of Mysteries of the Sith 797 KB
        f->data = aligned(f->room); // without memory the file fails when it is closed, with a message
        f->kind = WRITER;
    } else if (n > 4 && (!strcasecmp(f->path + n - 4, ".gob") || !strcasecmp(f->path + n - 4, ".goo"))) {
        f->archive = archive_open(f->path);
        if (f->archive < 0) return 0;
        f->kind = ARCHIVE;
        f->size = s_archives[f->archive].size;
    } else if (n > 4 && (!strcasecmp(f->path + n - 4, ".smk") || !strcasecmp(f->path + n - 4, ".san"))) {
        // Up to 100 MB: the engine only asks whether it is there, and jkp_smk.c or jkp_san.c reads it.
        if (access(f->path, R_OK) != 0) return 0;
        f->kind = MEMORY;
    } else {
        f->data = is_player(f->path) ? load_player(f->path, &f->size) : jkp_file_load(f->path, &f->size);
        if (!f->data) return 0;
        if (is_save(f->path)) {
            f->size = save_size(f->data, f->size);
            if (!f->size) {
                jkp_log("FILES %s is damaged", f->path);
                free(f->data);
                return 0;
            }
        }
        f->kind = MEMORY;
    }
    return (stdFile_t)f;
}

stdFile_t jkp_open_save_header(const char* name) {
    char     path[200];
    uint32_t size = 0;
    jkp_path(path, sizeof(path), name);
    uint8_t* data = read_save_header(path, &size);
    for (int i = 0; data && i < OPEN_FILES; i++) {
        file_t* f = &s_files[i];
        if (f->kind != FREE) continue;
        memset(f, 0, sizeof(*f));
        f->kind = MEMORY;
        f->data = data;
        f->size = size;
        return (stdFile_t)f;
    }
    free(data);
    return 0;
}

static size_t file_write(stdFile_t file, void* data, size_t bytes) {
    file_t* f = (file_t*)file;
    if (f->kind != WRITER || !f->data) return 0;
    if (f->at + bytes > f->room) {
        uint32_t room = f->room;
        while (f->at + bytes > room) room *= 2;
        uint8_t* bigger = aligned(room);
        if (bigger) memcpy(bigger, f->data, f->size);
        free(f->data);
        f->data = bigger; // without memory the file fails when it is closed
        f->room = room;
        if (!bigger) return 0;
    }
    memcpy(f->data + f->at, data, bytes);
    f->at += bytes;
    if (f->at > f->size) f->size = f->at;
    return bytes;
}

static int file_close(stdFile_t file) {
    file_t* f      = (file_t*)file;
    int     result = 0;
    if (f->kind == WRITER) {
        if (f->data && is_save(f->path)) {
            save_end_t end = {SAVE_MAGIC, f->size, crc(0, f->data, f->size < SAVE_HEADER ? f->size : SAVE_HEADER),
                              crc(0, f->data, f->size)};
            f->at = f->size;
            file_write(file, &end, sizeof(end));
        }
        if (f->data && is_player(f->path)) {
            char end[32];
            int  n = snprintf(end, sizeof(end), PLAYER_END "%08x\n", (unsigned)crc(0, f->data, f->size));
            f->at  = f->size;
            file_write(file, end, n);
        }
        s_write_ok = f->data && jkp_file_replace(f->path, f->data, f->size);
        if (!s_write_ok) result = -1;
    }
    free(f->data);
    f->data = NULL;
    f->kind = FREE;
    return result;
}

static size_t file_read(stdFile_t file, void* out, size_t bytes) {
    file_t* f = (file_t*)file;
    if (f->at >= f->size) return 0;
    if (bytes > f->size - f->at) bytes = f->size - f->at;
    if (f->kind == ARCHIVE) bytes = archive_read(f->archive, f->at, out, bytes);
    else if (f->kind == MEMORY) memcpy(out, f->data + f->at, bytes);
    else return 0;
    f->at += bytes;
    return bytes;
}

static const char* file_gets(stdFile_t file, char* out, size_t room) {
    file_t* f = (file_t*)file;
    if (f->kind != MEMORY || f->at >= f->size || room < 2) return NULL;
    size_t left = f->size - f->at < room - 1 ? f->size - f->at : room - 1;
    char*  end  = memchr(f->data + f->at, '\n', left);
    size_t n    = end ? (size_t)(end - (char*)(f->data + f->at)) + 1 : left;
    memcpy(out, f->data + f->at, n);
    out[n] = 0;
    f->at += n;
    return out;
}

static const char16_t* file_getws(stdFile_t file, char16_t* out, size_t room) {
    size_t n = 0;
    while (n + 1 < room && file_read(file, &out[n], 2) == 2)
        if (out[n++] == u'\n') break;
    if (!n) return NULL;
    out[n] = 0;
    return out;
}

static int file_seek(stdFile_t file, int offset, int from) {
    file_t* f  = (file_t*)file;
    int64_t to = (int64_t)offset + (from == SEEK_CUR ? f->at : from == SEEK_END ? f->size : 0);
    if (to < 0 || to > (f->kind == WRITER ? f->size : 0x7fffffff)) return -1;
    f->at = to;
    return 0;
}

static int file_tell(stdFile_t file) { return ((file_t*)file)->at; }
static int file_end(stdFile_t file) { return ((file_t*)file)->at >= ((file_t*)file)->size; }
static int file_size(stdFile_t file) { return ((file_t*)file)->size; }

void jkp_file_services(struct HostServices* hs) {
    hs->fileOpen  = file_open;
    hs->fileClose = file_close;
    hs->fileRead  = file_read;
    hs->fileWrite = file_write;
    hs->fileGets  = file_gets;
    hs->fileGetws = file_getws;
    hs->fseek     = file_seek;
    hs->ftell     = file_tell;
    hs->fileEof   = file_end;
    hs->fileSize  = file_size;
}

// --- Is the game's data there? ---

// An archive of which the name starts with `name`, in any case, with something in it.
static bool has_archive(const char* folder, const char* name) {
    char path[460];
    jkp_path(path, 160, folder);
    size_t length = strlen(path);
    DIR*   dir    = opendir(path);
    bool   found  = false;
    for (struct dirent* e; dir && !found && (e = readdir(dir)) != NULL;) {
        size_t      n = strlen(e->d_name);
        struct stat info;
        if (n < 5 || (strcasecmp(e->d_name + n - 4, ".gob") && strcasecmp(e->d_name + n - 4, ".goo")) || strncasecmp(e->d_name, name, strlen(name))) continue;
        snprintf(path + length, sizeof(path) - length, "/%s", e->d_name);
        found = stat(path, &info) == 0 && info.st_size > 0;
    }
    if (dir) closedir(dir);
    return found;
}

const char* jkp_data_missing(void) {
    typedef struct {
        const char *folder, *start, *name;
    } archive_t;
    static const archive_t jk[] = {{"resource", "res1", "resource/Res1hi.gob"}, {"resource", "res2", "resource/Res2.gob"}, {"episode", "jk1.", "episode/JK1.gob"}},
                           mots[] = {{"resource", "jkmres", "resource/JKMRES.GOO"}, {"resource", "jkmsnd", "resource/JKMsndLO.goo"}, {"episode", "jkm.", "episode/JKM.goo"}};
    const archive_t* files = jkp_config.mots ? mots : jk;
    for (int i = 0; i < 3; i++)
        if (!has_archive(files[i].folder, files[i].start)) return files[i].name;
    return NULL;
}

void jkp_file_report(const char* what) {
    jkp_log("FILES %s: %u opens, %u reads, %u KB, %u ms", what, (unsigned)jkp_file_stats.opens, (unsigned)jkp_file_stats.reads,
            (unsigned)(jkp_file_stats.bytes >> 10), (unsigned)(jkp_file_stats.us / 1000));
    memset(&jkp_file_stats, 0, sizeof(jkp_file_stats));
}
