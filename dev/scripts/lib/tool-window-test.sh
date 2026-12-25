# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Shared window-test helper for Panero's tools (Phase 25A, TOOLS-SPEC §9). Source it
# from a dev/scripts/gui-*-test.sh script:
#
#   source "$(dirname "$0")/lib/tool-window-test.sh"
#   tw_setup mytest                  # throwaway HOME, Xvfb, its own D-Bus, build/stage
#                                    # (TW_SCREEN=1024x600 before it: another screen)
#   tw_start --left="$TW_HOME"       # Panero in the background (PID in TW_PID)
#   w=$(tw_wait_window 'Panero Test Tool' 10)
#   tw_check "the window opened" test -n "$w"
#   tw_shot 01-window "$w"           # build/<mytest>-shots/01-window.png
#   tw_tools loaded                  # D-Bus /Tools: available, loaded, open …
#   tw_finish                        # stops only what it started; exit code = failures
#
# Rules (AGENTS.md): never the owner's HOME, configuration or files; only processes
# this helper started are stopped, by PID. No window manager runs: windows sit at
# 0,0 and are captured one by one with `import -window`; Esc closes them.

TW_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
source "$TW_ROOT/dev/scripts/lib/test-env.sh"
TW_STAGE="${PANERO_TEST_STAGE:-$TW_ROOT/build/stage}"
TW_PASS=0
TW_FAIL=0
TW_PIDS=()

tw_setup() {
  # (PANERO_TEST_TAG: a home of its own, to run a test on two builds at the same time. One
  # letter for the cloud tests: a socket's path has at most 107 characters, and without its
  # socket a drive has no history)
  local name="$1${PANERO_TEST_TAG:+-$PANERO_TEST_TAG}" libdir
  TW_NAME="$name"
  TW_HOME="$TW_ROOT/build/$name-home"
  TW_SHOTS="$TW_ROOT/build/$name-shots"
  PANERO_DEV_HOME="$TW_HOME" "$TW_ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
  rm -rf "$TW_SHOTS"; mkdir -p "$TW_SHOTS"
  libdir=$(cd "$TW_STAGE/usr/lib" && ls -d */panero | head -1)
  export HOME="$TW_HOME" XDG_CONFIG_HOME="$TW_HOME/config" XDG_DATA_HOME="$TW_HOME/data" \
         XDG_CACHE_HOME="$TW_HOME/cache" XDG_STATE_HOME="$TW_HOME/state" XDG_RUNTIME_DIR="$TW_HOME/runtime" \
         XDG_DATA_DIRS="$TW_STAGE/usr/share:/usr/local/share:/usr/share" \
         PANERO_PLUGIN_DIR="$TW_STAGE/usr/lib/$libdir/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 \
         LANG=en_US.UTF-8 LC_ALL=en_US.UTF-8 LANGUAGE=en
  mkdir -p "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"
  # Xvfb takes a free display and says which: several tests may run at the same time
  local display="$XDG_RUNTIME_DIR/display" i
  rm -f "$display"
  Xvfb -displayfd 3 -screen 0 "${TW_SCREEN:-1600x1000}x24" -nolisten tcp >/dev/null 2>&1 3>"$display" &
  TW_PIDS+=($!)
  for i in $(seq 1 40); do [ -s "$display" ] && break; sleep 0.1; done
  export DISPLAY=":$(tr -d '[:space:]' < "$display")"
  sleep 0.5
  # a private session bus (dbus-daemon forks; its PID comes back on the second line)
  local out
  out=$(dbus-daemon --session --fork --print-address=1 --print-pid=1)
  export DBUS_SESSION_BUS_ADDRESS="$(echo "$out" | sed -n 1p)"
  TW_PIDS+=("$(echo "$out" | sed -n 2p)")
}

tw_check() {
  if check_true "$@"; then echo "PASS  $1"; TW_PASS=$((TW_PASS + 1)); return 0; fi # (lib/test-env.sh)
  echo "FAIL  $1$CHECK_WHY"; TW_FAIL=$((TW_FAIL + 1)); return 1 # (`|| return` where nothing after it can work)
}

# Panero in the background with the given arguments; its output in $TW_HOME/<n>.log
tw_start() {
  local log="$TW_HOME/run-$(( ${#TW_PIDS[@]} )).log"
  "$TW_STAGE/usr/bin/panero" "$@" >"$log" 2>&1 &
  TW_PID=$!
  TW_PIDS+=("$TW_PID")
  TW_LOG="$log"
}

# tw_shim NAME: builds lib/shims/NAME.c and prints the library, for LD_PRELOAD="$(…)" tw_start
tw_shim() {
  gcc -shared -fPIC -O1 -o "$TW_HOME/$1.so" "$TW_ROOT/dev/scripts/lib/shims/$1.c" -ldl -lpthread && echo "$TW_HOME/$1.so"
}

# tw_watch_shim: the stand-in for file watching, only when this computer has none to spare
# (Panero needs a few; without one KDE looks at every folder again and again)
tw_watch_shim() {
  python3 -I -c 'import ctypes, sys; c = ctypes.CDLL(None); sys.exit(any(c.inotify_init() < 0 for i in range(10)))' || tw_shim fakeinotify
}

# Panero in the foreground (a launch that hands over and ends); sets TW_RC and TW_OUT
tw_run() {
  TW_OUT=$(timeout "${TW_RUN_TIMEOUT:-20}" "$TW_STAGE/usr/bin/panero" "$@" 2>&1)
  TW_RC=$?
}

# the id of a visible window whose title matches the regular expression, within N seconds
tw_wait_window() {
  local pattern="$1" seconds="${2:-10}" w="" i
  for ((i = 0; i < seconds * 4; i++)); do
    w=$(xdotool search --onlyvisible --name "$pattern" 2>/dev/null | head -1)
    [ -n "$w" ] && break
    sleep 0.25
  done
  echo "$w"
}

# the file manager's main window: the largest visible Panero window, within N seconds
# (xdotool's --name does not match the "—" in "Folder — Panero")
tw_main_window() {
  local seconds="${1:-15}" i w best main=""
  for ((i = 0; i < seconds * 4; i++)); do
    best=0
    for w in $(xdotool search --onlyvisible --class panero 2>/dev/null); do
      eval "$(xdotool getwindowgeometry --shell "$w" | sed 's/^/TWG_/')"
      [ $((TWG_WIDTH * TWG_HEIGHT)) -gt "$best" ] && { best=$((TWG_WIDTH * TWG_HEIGHT)); main=$w; }
    done
    [ "$best" -gt 400000 ] && { echo "$main"; return; }
    sleep 0.25
  done
}

tw_gone() { # the window with this title pattern is closed within N seconds
  local pattern="$1" seconds="${2:-5}" i
  for ((i = 0; i < seconds * 4; i++)); do
    [ -z "$(xdotool search --onlyvisible --name "$pattern" 2>/dev/null)" ] && return 0
    sleep 0.25
  done
  return 1
}

tw_window_class() { xprop -id "$1" WM_CLASS 2>/dev/null | sed 's/.*= //'; }

tw_close() { # Esc to the window
  xdotool windowfocus "$1" 2>/dev/null; sleep 0.2; xdotool key Escape; sleep 0.5
}

tw_shot() { # name [window]
  if [ -n "${2:-}" ]; then
    xdotool windowraise "$2" 2>/dev/null; sleep 0.3
    timeout 5 import -window "$2" "$TW_SHOTS/$1.png" 2>/dev/null
  else
    timeout 5 import -window root "$TW_SHOTS/$1.png" 2>/dev/null
  fi
}

# D-Bus /Tools of the running Panero: tw_tools available | loaded | open tool '["f"]' position
tw_tools() {
  local method="$1"; shift
  gdbus call --session --dest io.github.norbcraft.panero --object-path /Tools \
    --method "io.github.norbcraft.panero.Tools.$method" "$@" 2>&1
}

tw_alive() { kill -0 "$1" 2>/dev/null; }

tw_wait_exit() { # pid seconds: true when the process ended in time
  local pid="$1" seconds="${2:-10}" i
  for ((i = 0; i < seconds * 4; i++)); do
    tw_alive "$pid" || return 0
    sleep 0.25
  done
  return 1
}

tw_finish() {
  local pid i
  for ((i = ${#TW_PIDS[@]} - 1; i >= 0; i--)); do
    pid="${TW_PIDS[$i]}"
    kill "$pid" 2>/dev/null
  done
  sleep 0.5
  echo "$TW_NAME: $TW_PASS passed, $TW_FAIL failed (pictures: $TW_SHOTS)"
  return "$TW_FAIL"
}
