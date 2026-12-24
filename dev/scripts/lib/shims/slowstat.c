// SPDX-FileCopyrightText: 2026 Panero contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Window tests only (tw_shim): a drive that does not answer. Looking at, opening or changing a file below a
// folder called "panero-slow" takes $PANERO_SLOWSTAT_MS milliseconds, in every thread; with
// $PANERO_SLOWSTAT_WHEN only while a file of that name exists. $PANERO_SLOWSTAT_LOG gets a
// line for each look that the window's own thread of Panero waited for. With
// $PANERO_SLOWSTAT_WORKERS only the other threads wait (a photo that takes long to read).
#define _GNU_SOURCE
#include <dlfcn.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <utime.h>

static void slow(const char *path)
{
    const char *ms = getenv("PANERO_SLOWSTAT_MS");
    const char *when = getenv("PANERO_SLOWSTAT_WHEN");
    if (getenv("PANERO_SLOWSTAT_WORKERS") && syscall(SYS_gettid) == getpid())
        return;
    if (path && ms && strstr(path, "/panero-slow/") && (!when || faccessat(AT_FDCWD, when, F_OK, 0) == 0))
    {
        const char *log = getenv("PANERO_SLOWSTAT_LOG");
        const int file = log && !strcmp(program_invocation_short_name, "panero") && syscall(SYS_gettid) == getpid() ? open(log, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600) : -1;
        if (file >= 0) {
            dprintf(file, "%s\n", path);
            close(file);
        }
        usleep(atoi(ms) * 1000);
    }
}
#define REAL(name) static __typeof__(&name) real; if (!real) real = (__typeof__(&name))dlsym(RTLD_NEXT, #name)
int statx(int dir, const char *path, int flags, unsigned int mask, struct statx *buf) { REAL(statx); slow(path); return real(dir, path, flags, mask, buf); }
int stat(const char *path, struct stat *buf) { REAL(stat); slow(path); return real(path, buf); }
int lstat(const char *path, struct stat *buf) { REAL(lstat); slow(path); return real(path, buf); }
int stat64(const char *path, struct stat64 *buf) { REAL(stat64); slow(path); return real(path, buf); }
int lstat64(const char *path, struct stat64 *buf) { REAL(lstat64); slow(path); return real(path, buf); }
int access(const char *path, int mode) { REAL(access); slow(path); return real(path, mode); }
DIR *opendir(const char *path) { REAL(opendir); slow(path); return real(path); }
ssize_t getxattr(const char *path, const char *name, void *value, size_t size) { REAL(getxattr); slow(path); return real(path, name, value, size); }
int utime(const char *path, const struct utimbuf *times) { REAL(utime); slow(path); return real(path, times); }
int chmod(const char *path, mode_t mode) { REAL(chmod); slow(path); return real(path, mode); }
int chown(const char *path, uid_t owner, gid_t group) { REAL(chown); slow(path); return real(path, owner, group); }
int open64(const char *path, int flags, ...)
{
    va_list rest;
    va_start(rest, flags);
    const mode_t mode = flags & (O_CREAT | O_TMPFILE) ? va_arg(rest, mode_t) : 0;
    va_end(rest);
    REAL(open64);
    slow(path);
    return real(path, flags, mode);
}
