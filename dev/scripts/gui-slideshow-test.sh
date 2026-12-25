#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The slideshow in Photos (PH-6, TOOLS-SPEC §4.3) in the staged build under
# Xvfb with a throw-away home: F5 starts it in full screen, the bar's
# interval (3, 5, 10 s) and random order are remembered, Space pauses and
# plays, → moves in the show's order, Esc ends it with full screen, two or
# more marked photos make the show, the end button returns to the window and
# leaving full screen ends the show. Keeping the display awake asks the
# desktop portal, then org.freedesktop.ScreenSaver; the private session bus
# has neither, so the trace says "inhibit display none".
set -euo pipefail
source "$(dirname "$0")/lib/test-env.sh"

root=$(cd "$(dirname "$0")/../.." && pwd)
stage="${PANERO_TEST_STAGE:-$root/build/stage}"
[ -x "$stage/usr/bin/panero" ] || { echo "Stage the app in $stage first." >&2; exit 2; }
profile=$(mktemp -d /tmp/panero-slideshow.XXXXXX)
test_on_exit 'test_remove "$profile"'
PANERO_DEV_HOME="$profile" "$root/dev/scripts/dev-seed-config.sh" >/dev/null
mkdir -p "$profile"/{photos,cache,data,run}
chmod 700 "$profile/run"
convert -size 640x480 gradient:navy-orange -quality 90 "$profile/photos/a.jpg"
convert -size 640x480 gradient:green-white -quality 90 "$profile/photos/b.jpg"
convert -size 480x640 gradient:red-blue "$profile/photos/c.png"
convert -size 640x400 gradient:purple-yellow "$profile/photos/d.png"

export HOME="$profile" XDG_CONFIG_HOME="$profile/config" XDG_DATA_HOME="$profile/data"
export XDG_CACHE_HOME="$profile/cache" XDG_RUNTIME_DIR="$profile/run"
export XDG_DATA_DIRS="$stage/usr/share:/usr/local/share:/usr/share"
export PANERO_PLUGIN_DIR
PANERO_PLUGIN_DIR=$(find "$stage/usr/lib" -type d -path '*/panero/plugins' -print -quit)
export QT_QPA_PLATFORM=xcb PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_NO_WHATS_NEW=1 PANERO_UI_TRACE=1
export MESA_SHADER_CACHE_DISABLE=true # Xvfb would write it after the folder is gone
unset WAYLAND_DISPLAY SESSION_MANAGER

xvfb-run -a -s '-screen 0 1450x1000x24' dbus-run-session -- bash -euo pipefail -s -- \
    "$stage/usr/bin/panero" "$profile" "$root/build" <<'X11'
bin=$1; profile=$2; shots=$3
photos=$profile/photos
log=$profile/app.log
"$bin" --image-viewer "$photos/a.jpg" "$photos/b.jpg" "$photos/c.png" "$photos/d.png" >"$log" 2>&1 &
owner=$!
cleanup() {
    status=$?
    kill "$owner" 2>/dev/null || true
    wait "$owner" 2>/dev/null || true
    [[ $status == 0 ]] || tail -30 "$log" >&2
}
trap cleanup EXIT
key() { xdotool key --clearmodifiers "$@"; sleep .25; }
wait_window() {
    for _ in {1..50}; do
        window=$(xdotool search --onlyvisible --name "$1" 2>/dev/null | tail -1 || true)
        if [[ -n $window ]]; then printf '%s\n' "$window"; return; fi
        sleep .15
    done
    printf 'FAIL  No window matched %s\n' "$1" >&2
    return 1
}
count() { grep -cE "$1" "$log" || true; }
# Waits until the log has @p count lines matching @p pattern (@p tries × 0.12 s).
wait_log() {
    local count=${2:-1}
    for _ in $(seq 1 "${3:-60}"); do
        if (( $(count "$1") >= count )); then return; fi
        sleep .12
    done
    printf 'FAIL  Missing trace %s\n' "$1" >&2
    return 1
}
setting() { kreadconfig5 --file "$profile/config/panerorc" --group 'Image Viewer' --key "$1"; }
# The centre of a slideshow bar control from the last "slideshow bar" trace.
spot() { grep 'ui: slideshow bar' "$log" | tail -1 | tr ' ' '\n' | sed -n "s/^$1=//p" | tr ',' ' '; }
# Moving the pointer shows the controls; then the click lands on the bar.
press() {
    read -r x y <<<"$(spot "$1")"
    xdotool mousemove $((x - 40)) $((y - 120)); sleep .3
    xdotool mousemove "$x" "$y"; sleep .4
    xdotool click 1; sleep .3
}
title() { xdotool getwindowname "$viewer"; }

viewer=$(wait_window '^a\.jpg( .*Panero)?$')
xdotool windowfocus "$viewer"
wait_log 'decoded jpg 640x480'

key F5
wait_log 'slideshow on interval=5 order=shown photos=4'
wait_log 'full screen on'
wait_log 'slideshow bar '
wait_log 'inhibit display (none|portal|older)' 1 80
echo "PASS  F5 starts the slideshow in full screen with all four photos ($(grep -oE 'inhibit display [a-z]+' "$log" | tail -1))"

press 3s
wait_log 'slideshow interval 3'
[[ "$(setting 'Slideshow Interval')" == 3 ]]
sleep .3
import -window root "$shots/slideshow-bar.png"
echo 'PASS  The bar sets 3 s, and Photos remembers it'

start=$(date +%s%N)
wait_log 'slideshow next b\.jpg' 1 60
elapsed=$(( ($(date +%s%N) - start) / 1000000 ))
(( elapsed <= 4000 ))
[[ "$(title)" == b.jpg* ]]
echo "PASS  After 3 s the next photo shows (${elapsed} ms)"

xdotool mousemove 700 500; sleep .2
key space
wait_log 'slideshow paused'
before=$(count 'slideshow next')
sleep 3.6
(( $(count 'slideshow next') == before ))
[[ "$(title)" == b.jpg* ]]
echo 'PASS  Space pauses: no next photo while paused'

key space
wait_log 'slideshow playing'
key Right
for _ in {1..30}; do [[ "$(title)" == c.png* ]] && break; sleep .1; done
[[ "$(title)" == c.png* ]]
wait_log 'slideshow next d\.png' 1 60
echo 'PASS  Space plays again; → moves on and the show goes on from there'

press shuffle
wait_log 'slideshow order shuffled'
[[ "$(setting 'Slideshow Shuffle')" == true ]]
press shuffle
wait_log 'slideshow order shown'
[[ "$(setting 'Slideshow Shuffle')" == false ]]
echo 'PASS  Random order turns on and off and is remembered'

key Escape
wait_log 'slideshow off'
wait_log 'full screen off'
echo 'PASS  Esc ends the slideshow and full screen'

# Two marked photos make the show; the end button returns to the window.
for _ in {1..4}; do [[ "$(title)" == a.jpg* ]] && break; key Left; sleep .3; done
[[ "$(title)" == a.jpg* ]]
key Insert
key Right
key Right
key Insert
key Left
key Left
[[ "$(title)" == a.jpg* ]]
c_before=$(count 'slideshow next c\.png'); a_before=$(count 'slideshow next a\.jpg')
others=$(count 'slideshow next (b\.jpg|d\.png)')
key F5
wait_log 'slideshow on interval=3 order=shown photos=2'
wait_log 'slideshow bar ' 2
wait_log 'slideshow next c\.png' $((c_before + 1)) 60
wait_log 'slideshow next a\.jpg' $((a_before + 1)) 60
(( $(count 'slideshow next (b\.jpg|d\.png)') == others ))
echo 'PASS  With two photos marked the show has only them: a, c, a'

press stop
wait_log 'slideshow off' 2
wait_log 'full screen off' 2
echo 'PASS  The end button ends the show and full screen (begun in the window)'

key F5
wait_log 'slideshow on interval=3' 2
wait_log 'full screen on' 3
key f
wait_log 'slideshow off' 3
wait_log 'full screen off' 3
echo 'PASS  Leaving full screen ends the slideshow'
X11
