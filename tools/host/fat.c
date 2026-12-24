// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// Makes the PC build see a card that behaves like FAT, and faults of it. Not part of any build:
//     gcc -m32 -shared -fPIC -o fat.so tools/host/fat.c -ldl
//     FAT_CUT=35 LD_PRELOAD=./fat.so build/host/jediknight ...
// Always: rename() does not replace a file.
// FAT_TRACE=1    lists each change in player/
// FAT_CUT=n      the power goes before change n
// FAT_WFAIL=n    writes fail from change n on: the card is full
// FAT_SYNCFAIL=1 fsync() fails
// FAT_RFAIL=n    the n-th read of an archive fails, FAT_RCOUNT=m: and the m - 1 after it
// FAT_SHORT=1    reads of an archive give at most 4 KB
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static int ops, reads;
static int env(const char* n) { const char* s = getenv(n); return s ? atoi(s) : -1; }
static int isp(const char* p) { return p && strstr(p, "/player/") != NULL; }
static char fds[1024], arch[1024];
#define REAL(r, n, ...) static r (*f)(__VA_ARGS__); if (!f) f = dlsym(RTLD_NEXT, #n)
static void op(const char* what, const char* p) { // power cut before the n-th change of the card
    ops++;
    if (getenv("FAT_TRACE")) fprintf(stderr, "OP %d %s %s\n", ops, what, p ? p : "");
    if (ops == env("FAT_CUT")) _exit(77);
}
static int do_open(const char* p, int fl, int mode) {
    REAL(int, open, const char*, int, ...);
    if (isp(p) && (fl & O_CREAT)) op("create", p);
    int fd = f(p, fl, mode);
    if (fd >= 0 && fd < 1024) { fds[fd] = isp(p) && (fl & (O_WRONLY | O_RDWR)); arch[fd] = strcasestr(p, ".gob") != NULL; }
    return fd;
}
int open(const char* p, int fl, ...) { va_list a; va_start(a, fl); int m = (fl & O_CREAT) ? va_arg(a, int) : 0; va_end(a); return do_open(p, fl, m); }
int open64(const char* p, int fl, ...) { va_list a; va_start(a, fl); int m = (fl & O_CREAT) ? va_arg(a, int) : 0; va_end(a); return do_open(p, fl, m); }
ssize_t write(int fd, const void* b, size_t n) {
    REAL(ssize_t, write, int, const void*, size_t);
    if (fd > 2 && fd < 1024 && fds[fd]) { if (ops + 1 == env("FAT_CUT")) f(fd, b, n / 2); op("write", 0); if (env("FAT_WFAIL") >= 0 && ops >= env("FAT_WFAIL")) { errno = ENOSPC; return -1; } }
    return f(fd, b, n);
}
int fsync(int fd) { op("sync", 0); if (getenv("FAT_SYNCFAIL")) { errno = EIO; return -1; } return 0; }
int rename(const char* a, const char* b) {
    REAL(int, rename, const char*, const char*);
    op("rename", a);
    if (access(b, F_OK) == 0) { errno = EEXIST; return -1; }
    return f(a, b);
}
int remove(const char* a) { REAL(int, remove, const char*); op("remove", a); return f(a); }
int unlink(const char* a) { REAL(int, unlink, const char*); op("unlink", a); return f(a); }
ssize_t read(int fd, void* b, size_t n) {
    REAL(ssize_t, read, int, void*, size_t);
    if (fd >= 0 && fd < 1024 && arch[fd]) {
        reads++;
        int from = env("FAT_RFAIL"), count = env("FAT_RCOUNT");
        if (from >= 0 && reads >= from && reads < from + (count < 0 ? 1 : count)) { errno = EIO; return -1; }
        if (getenv("FAT_SHORT") && n > 4096) n = 4096;
    }
    return f(fd, b, n);
}
