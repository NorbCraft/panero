// SPDX-FileCopyrightText: 2026 Panero contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Window tests only (tw_shim): a folder of a server (NFS, SMB) that stopped answering.
// While the file $PANERO_DEAD_FLAG exists, every call below a folder "/sleeping-nas/" takes
// $PANERO_DEAD_MS milliseconds and is written down with the thread that waited
// ("dead: GUI opendir /sleeping-nas/share"). $PANERO_DEAD_MOUNTS is the list of mounts that
// Panero reads instead of /proc/self/mountinfo. With PANERO_DEAD_TRACE the callers too.
#define _GNU_SOURCE
#include <dirent.h>
#include <dlfcn.h>
#include <execinfo.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <unistd.h>

static void slow(const char *path, const char *what)
{
    const char *flag = getenv("PANERO_DEAD_FLAG"), *ms = getenv("PANERO_DEAD_MS"), *at = path ? strstr(path, "/sleeping-nas") : 0;
    if (!at || !flag || syscall(SYS_access, flag, 0))
        return;
    char name[17] = {0};
    prctl(PR_GET_NAME, name);
    const int gui = syscall(SYS_gettid) == getpid() && strncmp(name, "panero", 6) == 0;
    fprintf(stderr, "dead: %s %s %s\n", gui ? "GUI" : "worker", what, at);
    if (gui && getenv("PANERO_DEAD_TRACE")) { // who asked: for whoever mends it
        void *frames[40];
        backtrace_symbols_fd(frames, backtrace(frames, 40), 2);
    }
    usleep((ms ? atoi(ms) : 1000) * 1000);
}
#define REAL(name) static __typeof__(&name) real; if (!real) real = (__typeof__(&name))dlsym(RTLD_NEXT, #name)
DIR *opendir(const char *p) { REAL(opendir); slow(p, "opendir"); return real(p); }
int statx(int d, const char *restrict p, int f, unsigned m, struct statx *restrict s) { REAL(statx); slow(p, "statx"); return real(d, p, f, m, s); }
int stat(const char *restrict p, struct stat *restrict s) { REAL(stat); slow(p, "stat"); return real(p, s); }
int lstat(const char *restrict p, struct stat *restrict s) { REAL(lstat); slow(p, "lstat"); return real(p, s); }
int stat64(const char *restrict p, struct stat64 *restrict s) { REAL(stat64); slow(p, "stat"); return real(p, s); }
int lstat64(const char *restrict p, struct stat64 *restrict s) { REAL(lstat64); slow(p, "lstat"); return real(p, s); }
int statvfs64(const char *restrict p, struct statvfs64 *restrict s) { REAL(statvfs64); slow(p, "statvfs"); return real(p, s); }
int access(const char *p, int m) { REAL(access); slow(p, "access"); return real(p, m); }
int chdir(const char *p) { REAL(chdir); slow(p, "chdir"); return real(p); }
char *realpath(const char *restrict p, char *restrict r) { REAL(realpath); slow(p, "realpath"); return real(p, r); }
int open64(const char *p, int flags, ...)
{
    REAL(open64);
    va_list a;
    va_start(a, flags);
    const mode_t mode = (flags & (O_CREAT | O_TMPFILE)) ? va_arg(a, mode_t) : 0;
    va_end(a);
    const char *mounts = getenv("PANERO_DEAD_MOUNTS");
    if (mounts && strcmp(p, "/proc/self/mountinfo") == 0)
        p = mounts;
    slow(p, "open");
    return real(p, flags, mode);
}
