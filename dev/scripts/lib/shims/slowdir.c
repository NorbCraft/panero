// SPDX-FileCopyrightText: 2026 Panero contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Window tests only (tw_shim): a slow drive. opendir() below a folder called SLOWDRIVE
// takes $SLOW_MS (default 3000) outside the main thread, as a cloud drive or a phone does.
// A call in the main thread is not slowed but reported.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <dirent.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <sys/syscall.h>
#include <unistd.h>

static void slow(const char *p, const char *what)
{
    if (!p || !strstr(p, "/SLOWDRIVE")) return;
    if (syscall(SYS_gettid) == getpid()) { fprintf(stderr, "shim: MAIN THREAD %s %s\n", what, p); return; }
    const char *f = getenv("SLOW_MS"); int ms = f ? atoi(f) : 3000;
    usleep(ms * 1000);
}
DIR *opendir(const char *p) { static DIR *(*r)(const char *); if (!r) r = dlsym(RTLD_NEXT, "opendir"); slow(p, "opendir"); return r(p); }
