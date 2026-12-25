// SPDX-FileCopyrightText: 2026 Panero contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Window tests only (tw_shim): stands in for the kernel's inotify when the user's limit of
// instances is used up (review 9-5). Looks at the watched folders and files every 100 ms
// and writes the events the kernel would.
#define _GNU_SOURCE
#include <sys/inotify.h>
#include <sys/stat.h>
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
typedef struct F { char *name; long long size, mt, ct; ino_t ino; int seen; struct F *next; } F;
typedef struct W { int fd, wd; char *path; uint32_t mask; F *files; struct W *next; } W;
static pthread_mutex_t mx = PTHREAD_MUTEX_INITIALIZER;
static W *all; static int nextwd = 1; static int fds[256][2], nfds; static int running;
static long long ns(struct timespec t) { return t.tv_sec * 1000000000LL + t.tv_nsec; }
static void put(W *w, uint32_t mask, const char *name) {
    if (!(w->mask & mask) ) return;
    char buf[sizeof(struct inotify_event) + 272]; memset(buf, 0, sizeof buf);
    struct inotify_event *e = (void *)buf; e->wd = w->wd; e->mask = mask;
    e->len = name && *name ? (strlen(name) / 16 + 1) * 16 : 0;
    if (e->len) strcpy(e->name, name);
    for (int i = 0; i < nfds; ++i) if (fds[i][0] == w->fd) { if (write(fds[i][1], buf, sizeof *e + e->len) < 0) {} }
}
static void scan(W *w, int first) {
    struct stat s; if (stat(w->path, &s)) return;
    for (F *f = w->files; f; f = f->next) f->seen = 0;
    if (!S_ISDIR(s.st_mode)) { F *f = w->files; if (!f) { f = calloc(1, sizeof *f); f->name = strdup(""); w->files = f; }
        else if (f->ino != s.st_ino || f->mt != ns(s.st_mtim)) { put(w, IN_ATTRIB, NULL); if (f->ino != s.st_ino) put(w, IN_DELETE_SELF, NULL); }
        f->ino = s.st_ino; f->mt = ns(s.st_mtim); return; }
    DIR *d = opendir(w->path); if (!d) return;
    struct dirent *de;
    while ((de = readdir(d))) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        if (fstatat(dirfd(d), de->d_name, &s, AT_SYMLINK_NOFOLLOW)) continue;
        F *f = w->files; while (f && strcmp(f->name, de->d_name)) f = f->next;
        uint32_t dir = S_ISDIR(s.st_mode) ? IN_ISDIR : 0;
        if (!f) { f = calloc(1, sizeof *f); f->name = strdup(de->d_name); f->next = w->files; w->files = f; if (!first) put(w, IN_CREATE | dir, f->name); }
        else if (!first) {
            if (f->size != s.st_size || f->mt != ns(s.st_mtim)) put(w, IN_MODIFY | dir, f->name);
            else if (f->ct != ns(s.st_ctim)) put(w, IN_ATTRIB | dir, f->name);
        }
        f->size = s.st_size; f->mt = ns(s.st_mtim); f->ct = ns(s.st_ctim); f->ino = s.st_ino; f->seen = 1;
    }
    closedir(d);
    for (F **p = &w->files; *p;) { F *f = *p; if (f->seen) { p = &f->next; continue; } put(w, IN_DELETE, f->name); *p = f->next; free(f->name); free(f); }
}
static void *loop(void *x) { (void)x; for (;;) { usleep(100000); pthread_mutex_lock(&mx); for (W *w = all; w; w = w->next) scan(w, 0); pthread_mutex_unlock(&mx); } return NULL; }
int inotify_init1(int flags) {
    pthread_mutex_lock(&mx); int p[2]; int r = pipe2(p, O_CLOEXEC | O_NONBLOCK); (void)flags;
    if (!r && nfds < 256) { fds[nfds][0] = p[0]; fds[nfds++][1] = p[1]; if (!running) { running = 1; pthread_t t; pthread_create(&t, NULL, loop, NULL); } }
    pthread_mutex_unlock(&mx); return r ? -1 : p[0]; }
int inotify_init(void) { return inotify_init1(0); }
int inotify_add_watch(int fd, const char *path, uint32_t mask) {
    struct stat s; if (stat(path, &s)) return -1;
    pthread_mutex_lock(&mx); W *w = all; while (w && !(w->fd == fd && !strcmp(w->path, path))) w = w->next;
    if (!w) { w = calloc(1, sizeof *w); w->fd = fd; w->wd = nextwd++; w->path = strdup(path); w->next = all; all = w; w->mask = mask; scan(w, 1); }
    w->mask = mask; int r = w->wd; pthread_mutex_unlock(&mx); return r; }
int inotify_rm_watch(int fd, int wd) {
    pthread_mutex_lock(&mx); for (W **p = &all; *p; p = &(*p)->next) if ((*p)->fd == fd && (*p)->wd == wd) { W *w = *p; *p = w->next; free(w->path); free(w); break; }
    pthread_mutex_unlock(&mx); return 0; }
