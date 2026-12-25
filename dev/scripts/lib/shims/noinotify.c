// SPDX-FileCopyrightText: 2026 Panero contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Window tests only (tw_shim): no file watcher is free, as on a computer where other
// programs have used up the user's limit (fs.inotify.max_user_instances; review 1-9).
#include <errno.h>
int inotify_init(void) { errno = EMFILE; return -1; }
int inotify_init1(int flags) { (void)flags; errno = EMFILE; return -1; }
