#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test: a slow folder and a busy Panero (the owner's phone freeze of
# 2026-12-22) in a private Xvfb session with a throwaway HOME.
# - A folder whose files each take 0.2 s to look at (a small library put in
#   front of the C library slows stat() there, outside Panero's main thread:
#   as a phone through gvfs does). The panel opens it, the sidebar's folder
#   tree follows and KIO lists it; going elsewhere stops that listing. The
#   window must answer at once. With KIO's worker threads (as before the fix,
#   KIO_ENABLE_WORKER_THREADS=1) it does not: this run shows the test catches
#   the freeze.
# - A Panero that does not answer (stopped): Photos started from the desktop
#   opens its own window within a few seconds (it waited 2 × 25 s before).
#   dev/scripts/gui-slow-folder-test.sh   (pictures: build/slow-folder-shots)
set -uo pipefail
source "$(dirname "$0")/lib/tool-window-test.sh"
tw_setup slow-folder
export PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_SEARCH_NO_INDEX=1
kwriteconfig5 --file "$XDG_CONFIG_HOME/panerorc" --group "Panero Appearance" --key "Show Drive Buttons" false

# --- the slow folder -------------------------------------------------------------------
SHIM="$TW_HOME/slowstat.so"
cat > "$TW_HOME/slowstat.c" <<'EOF'
#define _GNU_SOURCE
#include <dlfcn.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
/* stat() on a path with "/panero-slow/" takes 0.2 s, except in Panero's main thread */
static void slow(const char *path)
{
    char name[17] = {0};
    if (!path || !strstr(path, "/panero-slow/"))
        return;
    prctl(PR_GET_NAME, name);
    if (syscall(SYS_gettid) == getpid() && strncmp(name, "kioslave", 8) != 0 && strncmp(name, "kioworker", 9) != 0)
        return;
    usleep(200000);
}
int statx(int dirfd, const char *path, int flags, unsigned int mask, struct statx *buf)
{
    static int (*real)(int, const char *, int, unsigned int, struct statx *);
    if (!real)
        real = dlsym(RTLD_NEXT, "statx");
    slow(path);
    return real(dirfd, path, flags, mask, buf);
}
int lstat64(const char *path, struct stat64 *buf)
{
    static int (*real)(const char *, struct stat64 *);
    if (!real)
        real = dlsym(RTLD_NEXT, "lstat64");
    slow(path);
    return real(path, buf);
}
int lstat(const char *path, struct stat *buf)
{
    static int (*real)(const char *, struct stat *);
    if (!real)
        real = dlsym(RTLD_NEXT, "lstat");
    slow(path);
    return real(path, buf);
}
EOF
tw_check "the slow-stat library builds" gcc -shared -fPIC -O1 -o "$SHIM" "$TW_HOME/slowstat.c" -ldl
# outside HOME: going to a folder in HOME then changes the folder tree's top folder, which
# stops its listings (as going from the phone to the computer's folders did)
SLOWBASE=$(mktemp -d /tmp/panero-slow-folder.XXXXXX)
SLOW="$SLOWBASE/panero-slow/Camera"
rm -rf "$TW_HOME/Elsewhere"
# the panel opens Camera/Sub: the folder tree lists Camera (300 files) to show it
mkdir -p "$SLOW/Sub" "$TW_HOME/Elsewhere"
for i in $(seq 1 300); do : > "$SLOW/IMG_$i.jpg"; done
printf x > "$TW_HOME/Elsewhere/note.txt"

k() { xdotool key --clearmodifiers --delay 60 "$@"; sleep 0.3; }
count() { grep -c -- "$1" "$TW_LOG"; }
wait_more() { # pattern before-count tenths-of-a-second
  local i
  for ((i = 0; i < ${3:-40}; i++)); do [ "$(grep -c -- "$1" "$TW_LOG")" -gt "$2" ] && return 0; sleep 0.1; done; return 1
}

# opens the slow folder, lets the tree list it for a moment, goes elsewhere, then asks the
# window for Find (Ctrl+F): its answer (the trace) must come within $1 tenths of a second
round() { # tenths
  local win before
  WORKERS=""; THREADS=0
  win=$(tw_main_window 30)
  [ -n "$win" ] || return 2
  sleep 2
  eval "$(xdotool getwindowgeometry --shell "$win" | sed 's/^/W_/')"
  xdotool mousemove $((W_X + 300)) $((W_Y + W_HEIGHT * 2 / 3)) click 1; sleep 0.5
  k ctrl+l; k ctrl+a; xdotool type --delay 20 "$SLOW/Sub"; k Return
  wait_more "ui: panel left shows file://$SLOW/Sub" 0 50 || return 3
  sleep 2                                  # the tree lists the folder through KIO meanwhile
  # KIO's worker processes of this test (their socket is in the test's runtime folder)
  WORKERS=$(pgrep -af kioslave | grep -F "$XDG_RUNTIME_DIR" | awk '{print $2, $3}' | sort -u | paste -sd,)
  THREADS=$(cat /proc/"$TW_PID"/task/*/comm 2>/dev/null | grep -c '^KIO::Worker')
  k ctrl+l; k ctrl+a; xdotool type --delay 20 "$TW_HOME/Elsewhere"; k Return
  sleep 0.5
  before=$(count "ui: search opened")
  xdotool key --clearmodifiers ctrl+f
  wait_more "ui: search opened" "$before" "$1"
}

# --- 1. as Panero runs now: KIO's file jobs in processes -----------------------------------
LD_PRELOAD="$SHIM" tw_start --left="$TW_HOME" --right="$TW_HOME"
round 30
tw_check "a slow folder left behind: the window answers at once" test $? -eq 0
tw_shot 01-answers
echo "      KIO workers: $WORKERS"
tw_check "… KIO's file jobs run in processes (KIO_ENABLE_WORKER_THREADS=0)" grep -q "kioslave" <<<"$WORKERS"
kill "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 15 || kill -9 "$TW_PID" 2>/dev/null

# --- 2. the old way: KIO's worker threads (the test must catch the freeze) ----------------------
KIO_ENABLE_WORKER_THREADS=1 LD_PRELOAD="$SHIM" tw_start --left="$TW_HOME" --right="$TW_HOME"
round 30
rc=$?
echo "      KIO workers: ${WORKERS:-none}, KIO worker threads: $THREADS, rc=$rc"
tw_shot 02-threads
tw_check "with KIO's worker threads the same steps freeze the window (the test sees it)" test "$rc" -eq 1
kill -9 "$TW_PID" 2>/dev/null; tw_wait_exit "$TW_PID" 15   # only the Panero this test started

# --- 3. a phone folder (gvfs): the tree stays at the phone's top folder ------------------------
GVFS="$XDG_RUNTIME_DIR/gvfs/mtp:host=Test_Phone_123/Internal shared storage/DCIM/Camera"
mkdir -p "$GVFS"; for i in $(seq 1 5); do : > "$GVFS/IMG_$i.jpg"; done
tw_start --left="$TW_HOME" --right="$TW_HOME"
win=$(tw_main_window 30); sleep 2
eval "$(xdotool getwindowgeometry --shell "$win" | sed 's/^/W_/')"
xdotool mousemove $((W_X + 300)) $((W_Y + W_HEIGHT * 2 / 3)) click 1; sleep 0.5
k ctrl+l; k ctrl+a; xdotool type --delay 20 "$GVFS"; k Return
tw_check "the panel opens a phone's Camera folder" wait_more "ui: panel left shows file://$XDG_RUNTIME_DIR/gvfs/" 0 50
sleep 1.5
tw_shot 03-phone
tw_check "… the folder tree stays at the phone's top folder (KIO would list it file by file)" \
  grep -q "ui: tree stays at $XDG_RUNTIME_DIR/gvfs/mtp:host=Test_Phone_123 (gvfs)" "$TW_LOG"

# --- 4. an address that cannot be read: the line below the panel does not go on "Reading…" -------
before=$(count "ui: panel left totals")
k ctrl+l; k ctrl+a; xdotool type --delay 20 "ftp://127.0.0.1:9/none"; k Return
tw_check "a server that is not there: the panel stops reading" wait_more "ui: panel left totals" "$before" 80
sleep 0.5
tw_shot 04-not-there

# --- 4. a Panero that does not answer: Photos opens on its own -------------------------------
convert -size 320x240 gradient:'#2563eb'-'#f59e0b' "$TW_HOME/Elsewhere/photo.jpg" 2>/dev/null
kill -STOP "$TW_PID"
start=$(date +%s.%N)
"$TW_STAGE/usr/bin/panero" --image-viewer "$TW_HOME/Elsewhere/photo.jpg" > "$TW_HOME/viewer.log" 2>&1 &
VPID=$!; TW_PIDS+=("$VPID")
photo=$(tw_wait_window "photo.jpg" 15)
took=$(echo "$(date +%s.%N) - $start" | bc)
echo "      Photos window after ${took}s"
tw_check "with the running Panero stopped, Photos opens its own window" test -n "$photo"
tw_check "… within 6 s (it waited 2 × 25 s before)" bash -c "[ \$(echo '$took < 6' | bc) -eq 1 ]"
tw_check "… after saying why" grep -q "ui: hand-over openImagesActivated no answer" "$TW_HOME/viewer.log"
tw_shot 04-photos
kill -CONT "$TW_PID"
kill "$VPID" 2>/dev/null; tw_wait_exit "$VPID" 10 || kill -9 "$VPID" 2>/dev/null

# --- 5. the running Panero answers: the hand-over as before -------------------------------
sleep 1
tw_run --image-viewer "$TW_HOME/Elsewhere/photo.jpg"
tw_check "an answering Panero gets the photo (the new process ends)" test "$TW_RC" -eq 0
tw_check "… and shows it" test -n "$(tw_wait_window 'photo.jpg' 10)"

cp "$TW_LOG" "$TW_ROOT/build/slow-folder-test.log" 2>/dev/null
rm -rf "$SLOWBASE"
tw_finish
