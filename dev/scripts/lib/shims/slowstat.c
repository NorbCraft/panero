// SPDX-FileCopyrightText: 2026 Panero contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Window tests only (tw_shim): a drive that does not answer. Looking at a file below a
// folder called "panero-slow" takes $PANERO_SLOWSTAT_MS milliseconds, in every thread.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void slow(const char *path)
{
    const char *ms = getenv("PANERO_SLOWSTAT_MS");
    if (path && ms && strstr(path, "/panero-slow/"))
        usleep(atoi(ms) * 1000);
}
#define REAL(name) static __typeof__(&name) real; if (!real) real = (__typeof__(&name))dlsym(RTLD_NEXT, #name)
int statx(int dir, const char *path, int flags, unsigned int mask, struct statx *buf) { REAL(statx); slow(path); return real(dir, path, flags, mask, buf); }
int stat(const char *path, struct stat *buf) { REAL(stat); slow(path); return real(path, buf); }
int lstat(const char *path, struct stat *buf) { REAL(lstat); slow(path); return real(path, buf); }
int stat64(const char *path, struct stat64 *buf) { REAL(stat64); slow(path); return real(path, buf); }
int lstat64(const char *path, struct stat64 *buf) { REAL(lstat64); slow(path); return real(path, buf); }
int access(const char *path, int mode) { REAL(access); slow(path); return real(path, mode); }
