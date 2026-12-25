#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Photos remembers its window (the owner's note on 0.6.0~dev.3): it opens at the
# size it had when it was last closed, and maximized when it was closed
# maximized. Runs under GNOME Shell (Mutter) as the X11 window manager of a
# private Xvfb display, as gui-imageviewer-activation-test.sh does, so that
# maximizing and Alt+F4 are the window manager's own.
#
# - the first start: the default size (1000 x 740), not maximized;
# - made smaller and closed with Alt+F4: the next photo opens at that size;
# - maximized (Super+Up) and closed: the next photo opens maximized, and
#   restoring it gives the size from before.
#
#   dev/scripts/gui-imageviewer-window-test.sh   (after staging the build)
set -euo pipefail
source "$(dirname "$0")/lib/test-env.sh"

root=$(cd "$(dirname "$0")/../.." && pwd)
stage="${PANERO_TEST_STAGE:-$root/build/stage}"
[ -x "$stage/usr/bin/panero" ] || { echo "Stage the app in $stage first." >&2; exit 2; }
command -v gnome-shell >/dev/null || { echo "SKIP  gnome-shell is not installed"; exit 0; }
profile=$(mktemp -d /tmp/panero-vwin.XXXXXX)
test_on_exit 'fusermount3 -u "$profile/run/doc" 2>/dev/null || fusermount -u "$profile/run/doc" 2>/dev/null || true; test_remove "$profile"'
PANERO_DEV_HOME="$profile" "$root/dev/scripts/dev-seed-config.sh" >/dev/null
mkdir -p "$profile"/{photos,cache,data,run}
chmod 700 "$profile/run"
convert -size 640x480 gradient:navy-orange "$profile/photos/a.png"
convert -size 640x480 gradient:green-yellow "$profile/photos/b.png"
plugins=$(find "$stage/usr/lib" -type d -path '*/panero/plugins' -print -quit)

test_system_bus "$profile/run"
env -i PATH="${PATH%%:*}:/usr/bin:/bin" PANERO_TEST_RUN="$PANERO_TEST_RUN" DBUS_SYSTEM_BUS_ADDRESS="$DBUS_SYSTEM_BUS_ADDRESS" HOME="$profile" XDG_CONFIG_HOME="$profile/config" XDG_DATA_HOME="$profile/data" \
    XDG_CACHE_HOME="$profile/cache" XDG_RUNTIME_DIR="$profile/run" LANG=C.UTF-8 \
    XDG_DATA_DIRS="$stage/usr/share:/usr/local/share:/usr/share" PANERO_PLUGIN_DIR="$plugins" \
    PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_NO_WHATS_NEW=1 PANERO_UI_TRACE=1 \
    xvfb-run -a -s '-screen 0 1400x900x24 +extension GLX' \
    dbus-run-session -- bash -euo pipefail -s -- "$stage/usr/bin/panero" "$profile" <<'SESSION'
bin=$1; profile=$2
gnome-shell --x11 >"$profile/shell.log" 2>&1 &
shell=$!
pids=()
cleanup() {
    status=$?
    for pid in "${pids[@]}"; do kill "$pid" 2>/dev/null || true; done
    kill "$shell" 2>/dev/null || true
    wait 2>/dev/null || true
    [[ $status == 0 ]] || { echo "--- app log:" >&2; grep 'ui: photos window' "$profile"/app*.log "$profile"/max*.log >&2 || true; }
}
trap cleanup EXIT
for _ in {1..80}; do
    xprop -root _NET_SUPPORTING_WM_CHECK 2>/dev/null | grep -q 'window id' && break
    sleep .25
done
xprop -root _NET_SUPPORTING_WM_CHECK | grep -q 'window id' || { echo 'FAIL  GNOME Shell did not start' >&2; exit 1; }
sleep 3
xdotool key Escape   # GNOME starts in the Activities overview
sleep 1
export QT_QPA_PLATFORM=xcb GDK_BACKEND=x11
unset WAYLAND_DISPLAY
PASS=0
pass() { echo "PASS  $1"; PASS=$((PASS + 1)); }
fail() { echo "FAIL  $1" >&2; exit 1; }
wait_window() {
    for _ in {1..80}; do
        window=$(xdotool search --onlyvisible --name "$1" 2>/dev/null | tail -1 || true)
        if [[ -n $window ]]; then printf '%s\n' "$window"; return; fi
        sleep .15
    done
    fail "No window matched $1"
}
wait_line() { # log, pattern
    for _ in {1..60}; do grep -q "$2" "$1" 2>/dev/null && return 0; sleep .15; done
    return 1
}
# open a photo in its own viewer process (then: w=$(photo_window NAME))
open_photo() { # photo, log
    "$bin" --image-viewer "$profile/photos/$1" >"$profile/$2" 2>&1 &
    pids+=($!)
}
photo_window() { wait_window "^${1//./\\.}( .*Panero)?\$"; }
close_window() { # window, log
    xdotool windowactivate --sync "$1"; sleep .3
    xdotool key alt+F4
    wait_line "$profile/$2" 'ui: photos window closes' || fail "the window did not close ($2)"
    wait "${pids[-1]}" 2>/dev/null || true
}
size_of() { xdotool getwindowgeometry "$1" | sed -n 's/.*Geometry: //p'; }

# 1. the first start: the default size
open_photo a.png app1.log; w=$(photo_window a.png)
wait_line "$profile/app1.log" 'ui: photos window opens' || fail 'no trace of the window size'
grep -q 'ui: photos window opens 1000x740 maximized=0' "$profile/app1.log" && pass 'the first window has the default size, not maximized'
# 2. smaller, closed with Alt+F4: the next one opens at that size
xdotool windowsize --sync "$w" 820 600; sleep .8
close_window "$w" app1.log
saved=$(grep -o 'ui: photos window closes [0-9]*x[0-9]* maximized=0' "$profile/app1.log" | grep -o '[0-9]\+x[0-9]\+')
[[ -n $saved ]] || fail 'the size was not saved'
[[ $saved == 820x600 ]] && pass "Alt+F4 saved the window's size ($saved)" || fail "saved $saved, not 820x600"
open_photo b.png app2.log; w=$(photo_window b.png)
wait_line "$profile/app2.log" "ui: photos window opens $saved maximized=0" && pass "the next photo opens at $saved" \
    || fail "the next photo opened at $(grep -o 'opens .*' "$profile/app2.log")"
sleep .5
[[ $(size_of "$w") == "$saved" ]] && pass 'the window manager kept the size' || fail "the window is $(size_of "$w")"
# 3. maximized and closed: the next one opens maximized
xdotool windowactivate --sync "$w"; sleep .3
xdotool key super+Up; sleep 1.2
max=$(size_of "$w")
[[ $max != "$saved" ]] || fail 'Super+Up did not maximize the window'
close_window "$w" app2.log
grep -q "ui: photos window closes $saved maximized=1" "$profile/app2.log" \
    && pass "closed maximized: saved as maximized, the size before kept ($saved)" \
    || fail "saved $(grep -o 'closes .*' "$profile/app2.log")"
# (five times: GNOME Shell forgets it for about half of the windows that ask before they are shown, 5-10)
for round in 1 2 3 4 5; do
    open_photo a.png "max$round.log"; w=$(photo_window a.png)
    wait_line "$profile/max$round.log" 'ui: photos window opens .* maximized=1' || fail 'not maximized'
    for _ in {1..20}; do [[ $(size_of "$w") == "$max" ]] && break; sleep .15; done
    [[ $(size_of "$w") == "$max" ]] || fail "opening $round: the window is $(size_of "$w"), maximized was $max"
    [[ $round == 5 ]] || { close_window "$w" "max$round.log"
        grep -q 'ui: photos window closes .* maximized=1' "$profile/max$round.log" || fail "opening $round was not closed maximized"; }
done
pass 'the next photo opens maximized, five times in a row'
# closed at once, before the window manager has done it: still maximized next time
xdotool windowactivate --sync "$w"; close_window "$w" max5.log
open_photo a.png quick.log; w=$(photo_window a.png); close_window "$w" quick.log
grep -q 'ui: photos window closes .* maximized=1' "$profile/quick.log" || fail "closed at once: $(grep -o 'closes .*' "$profile/quick.log")"
open_photo a.png app3.log; w=$(photo_window a.png)
for _ in {1..20}; do [[ $(size_of "$w") == "$max" ]] && break; sleep .15; done
[[ $(size_of "$w") == "$max" ]] && pass "... also after one that was closed at once ($max)" || fail "the window is $(size_of "$w"), maximized was $max"
# restoring it gives the size from before
xdotool windowactivate --sync "$w"; sleep .3
xdotool key super+Down; sleep 1.2
[[ $(size_of "$w") == "$saved" ]] && pass "restored, it has the size from before ($saved)" || fail "restored to $(size_of "$w")"
close_window "$w" app3.log
grep -q "ui: photos window closes $saved maximized=0" "$profile/app3.log" && pass 'closed restored: no longer maximized next time' \
    || fail "saved $(grep -o 'closes .*' "$profile/app3.log")"
echo "RESULT: $PASS passed, 0 failed"
SESSION
