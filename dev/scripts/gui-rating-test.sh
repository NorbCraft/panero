#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Star ratings in Photos (PH-7, TOOLS-SPEC §4.3) in the staged build under
# Xvfb with a throw-away home: Ctrl+Alt+4 writes XMP Rating into a JPEG
# (pixels kept, the file date one second later), the header's star menu
# rates a PNG, a GIF gets a NAME.gif.xmp sidecar and loses it again with
# Ctrl+Alt+0, the rating is read back when the photo shows again, quick
# presses end with the last one, a rating waits for a rotation of the same
# photo, the keys work by their place on an AZERTY keyboard too, and the
# strip's filter (★★★ or more) leaves the other photos out of the arrows.
set -euo pipefail
source "$(dirname "$0")/lib/test-env.sh"

root=$(cd "$(dirname "$0")/../.." && pwd)
stage="${PANERO_TEST_STAGE:-$root/build/stage}"
[ -x "$stage/usr/bin/panero" ] || { echo "Stage the app in $stage first." >&2; exit 2; }
profile=$(mktemp -d /tmp/panero-rating.XXXXXX)
test_on_exit 'test_remove "$profile"'
PANERO_DEV_HOME="$profile" "$root/dev/scripts/dev-seed-config.sh" >/dev/null
mkdir -p "$profile"/{photos,cache,data,run}
chmod 700 "$profile/run"
convert -size 640x480 gradient:navy-orange -fill red -draw 'rectangle 0,0 160,120' -quality 90 "$profile/photos/a.jpg"
convert -size 320x200 gradient:green-white "$profile/photos/b.png"
convert -size 200x120 gradient:red-blue "$profile/photos/c.gif"
convert -size 480x320 gradient:purple-yellow -quality 90 "$profile/photos/d.jpg"
touch -d '2024-03-04 05:06:07' "$profile/photos/"*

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
pixels() { convert "$1" -auto-orient rgba:- | sha256sum | cut -c1-16; }
a_pixels=$(pixels "$photos/a.jpg"); c_bytes=$(sha256sum <"$photos/c.gif")
"$bin" --image-viewer "$photos/a.jpg" "$photos/b.png" "$photos/c.gif" "$photos/d.jpg" >"$log" 2>&1 &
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
wait_log() {
    local count=${2:-1}
    for _ in {1..80}; do
        if (( $(count "$1") >= count )); then return; fi
        sleep .12
    done
    printf 'FAIL  Missing trace %s\n' "$1" >&2
    return 1
}
title() { xdotool getwindowname "$viewer"; }
go_to() { for _ in {1..6}; do [[ "$(title)" == "$1"* ]] && return; key "$2"; sleep .2; done; [[ "$(title)" == "$1"* ]]; }
rating_in() { grep -aoE 'xmp:Rating(="|>)[0-9-]+' "$1" | grep -oE '[0-9-]+$' | tail -1; }
mtime() { stat -c %Y "$1"; }

viewer=$(wait_window '^a\.jpg( .*Panero)?$')
xdotool windowfocus "$viewer"
wait_log 'decoded jpg 640x480'
wait_log 'viewer rating a\.jpg 0'
wait_log 'viewer header rating='
before=$(mtime "$photos/a.jpg")

key ctrl+alt+4
wait_log 'photo rated a\.jpg 4 \(in photo\)'
[[ "$(rating_in "$photos/a.jpg")" == 4 ]]
[[ "$(pixels "$photos/a.jpg")" == "$a_pixels" ]]
(( $(mtime "$photos/a.jpg") == before + 1 ))
[[ -z $(find "$photos" -name '.panero-image*') ]]
sleep .3
import -window "$viewer" "$shots/rating-status.png"
echo 'PASS  Ctrl+Alt+4 writes XMP Rating 4 into the JPEG; pixels kept, file date + 1 s, nothing left over'

key Right
wait_log 'viewer rating b\.png 0'
read -r x y <<<"$(grep 'viewer header rating=' "$log" | tail -1 | sed 's/.*rating=//; s/,/ /')"
xdotool mousemove "$x" "$y" click 1
wait_log 'viewer rating menu'
sleep .3
import -window root "$shots/rating-menu.png"
for _ in 1 2 3 4; do xdotool key Down; sleep .1; done
key Return
wait_log 'photo rated b\.png 2 \(in photo\)'
[[ "$(rating_in "$photos/b.png")" == 2 ]]
echo 'PASS  The header star menu rates the PNG with two stars'

key Right
wait_log 'viewer rating c\.gif 0'
key ctrl+alt+5
wait_log 'photo rated c\.gif 5 \(sidecar\)'
[[ -f "$photos/c.gif.xmp" && "$(rating_in "$photos/c.gif.xmp")" == 5 ]]
[[ "$(sha256sum <"$photos/c.gif")" == "$c_bytes" ]]
key ctrl+alt+0
wait_log 'photo rated c\.gif 0 \(sidecar\)'
[[ ! -e "$photos/c.gif.xmp" ]]
echo 'PASS  A GIF keeps its rating in c.gif.xmp; Ctrl+Alt+0 removes it (and the empty sidecar)'

go_to a.jpg Left
wait_log 'viewer rating a\.jpg 4'
echo 'PASS  The rating is read back when the photo shows again'

key ctrl+alt+1 ctrl+alt+3
wait_log 'photo rated a\.jpg 3'
sleep 1
[[ "$(rating_in "$photos/a.jpg")" == 3 ]]
echo 'PASS  Quick presses: the last one is written'

go_to d.jpg Right
wait_log 'decoded jpg 480x320'
sleep .5
xdotool key --clearmodifiers ctrl+r ctrl+alt+2
wait_log 'image rotated d\.jpg by 1'
wait_log 'photo rated d\.jpg 2 \(in photo\)'
[[ "$(identify -format '%wx%h' "$photos/d.jpg")" == 320x480 ]]
[[ "$(rating_in "$photos/d.jpg")" == 2 ]]
! grep -q 'Could Not' "$log"
echo 'PASS  A rating pressed during a rotation waits for it; both are saved'

setxkbmap -layout fr
sleep .3
key ctrl+alt+eacute
wait_log 'photo rated d\.jpg 2' 2
key ctrl+alt+parenleft
wait_log 'photo rated d\.jpg 5'
[[ "$(rating_in "$photos/d.jpg")" == 5 ]]
setxkbmap -layout us
echo 'PASS  On AZERTY the keys work by their place: é (2) and ( (5)'

# The strip's filter: ★★★ or more leaves a.jpg (3) and d.jpg (5).
read -r x y <<<"$(grep 'viewer rating filter=' "$log" | tail -1 | sed 's/.*filter=//; s/,/ /')"
xdotool mousemove "$x" "$y" click 1
wait_log 'viewer rating filter menu'
for _ in 1 2 3 4; do xdotool key Down; sleep .1; done
key Return
wait_log 'viewer rating filter 3 shows 2'
key Left
go_to a.jpg Left
key Left
[[ "$(title)" == a.jpg* ]]
key Right
[[ "$(title)" == d.jpg* ]]
sleep .4
import -window "$viewer" "$shots/rating-filter.png"
echo 'PASS  With ★★★ or more the arrows pass over b.png and c.gif'

xdotool mousemove "$x" "$y" click 1
wait_log 'viewer rating filter menu' 2
xdotool key Down; sleep .1
key Return
wait_log 'viewer rating filter 0 shows 4'
key Left
[[ "$(title)" == c.gif* ]]
echo 'PASS  All Photos shows every photo again'

# Labels under the icons (the header's right-click menu; the owner's choice): each
# menu button shows its own icon. Until 0.9.0~dev.1 Rating and Print drew the
# zoom's magnifier there (D-065).
kill "$owner"; wait "$owner" 2>/dev/null || true
printf '\n[Image Viewer Header]\nButton Style=3\n' >>"$profile/config/panerorc"
log=$profile/app-labels.log
"$bin" --image-viewer "$photos/a.jpg" "$photos/b.png" >"$log" 2>&1 &
owner=$!
viewer=$(wait_window '^a\.jpg( .*Panero)?$')
wait_log 'viewer header rating='
wait_log 'viewer header print='
sleep .5
import -window "$viewer" "$shots/rating-labels.png"
icon_at() { # trace name: the 22 px above the label of that button
    local xy; xy=$(grep -oE "viewer header $1=[0-9]+,[0-9]+" "$log" | tail -1 | cut -d= -f2)
    convert "$shots/rating-labels.png" -crop "22x22+$(( ${xy%,*} - 18 ))+$(( ${xy#*,} - 22 ))" +repage "$profile/icon-$1.png"
}
icon_at rating; icon_at print
differ=$(compare -metric AE "$profile/icon-rating.png" "$profile/icon-print.png" null: 2>&1 || true)
(( ${differ%% *} > 40 ))
echo "PASS  With labels under the icons Rating shows its star and Print its printer ($differ pixels differ)"
X11
