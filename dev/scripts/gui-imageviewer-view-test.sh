#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# View mode of the redesigned image viewer (dev/REVIEW-2026-12.md V3) in the
# staged build under Xvfb with a throw-away home: direct lossless rotation
# and its Undo, Edit for photos that cannot turn in place, the shared
# thumbnail cache, the photo's context menu, full screen (middle click, its
# own strip setting) and Edit in full screen. The double-click that goes
# back to Panero is in gui-imageviewer-open-with-test.sh.
set -euo pipefail
source "$(dirname "$0")/lib/test-env.sh"

root=$(cd "$(dirname "$0")/../.." && pwd)
stage="${PANERO_TEST_STAGE:-$root/build/stage}"
[ -x "$stage/usr/bin/panero" ] || { echo "Stage the app in $stage first." >&2; exit 2; }
profile=$(mktemp -d /tmp/panero-image-view.XXXXXX)
test_on_exit 'test_remove "$profile"'
PANERO_DEV_HOME="$profile" "$root/dev/scripts/dev-seed-config.sh" >/dev/null
printf '\n[Panero Appearance]\nShow Drive Buttons=false\n' >> "$profile/config/panerorc"   # click positions assume no drive bar (D-046)
mkdir -p "$profile"/{photos,cache,data,run}
chmod 700 "$profile/run"
# Not symmetric, so a turn in the wrong direction shows.
convert -size 640x480 gradient:navy-orange -fill red -draw 'rectangle 0,0 160,120' -quality 90 "$profile/photos/photo.jpg"
cp "$profile/photos/photo.jpg" "$profile/original.jpg"
convert -size 320x200 gradient:green-white -quality 80 "$profile/photos/lossy.webp"
convert -size 120x80 gradient:red-blue "$profile/photos/third.png"
sha256sum "$profile/photos/lossy.webp" >"$profile/webp.sha256"

export HOME="$profile" XDG_CONFIG_HOME="$profile/config" XDG_DATA_HOME="$profile/data"
export XDG_CACHE_HOME="$profile/cache" XDG_RUNTIME_DIR="$profile/run"
export XDG_DATA_DIRS="$stage/usr/share:/usr/local/share:/usr/share"
export PANERO_PLUGIN_DIR
PANERO_PLUGIN_DIR=$(find "$stage/usr/lib" -type d -path '*/panero/plugins' -print -quit)
export QT_QPA_PLATFORM=xcb PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_NO_WHATS_NEW=1 PANERO_UI_TRACE=1
unset WAYLAND_DISPLAY SESSION_MANAGER

xvfb-run -a -s '-screen 0 1450x1000x24' dbus-run-session -- bash -euo pipefail -s -- \
    "$stage/usr/bin/panero" "$profile" "$root/build" <<'X11'
bin=$1; profile=$2; shots=$3
photos=$profile/photos
"$bin" --image-viewer "$photos/photo.jpg" "$photos/lossy.webp" "$photos/third.png" >"$profile/app.log" 2>&1 &
owner=$!
cleanup() {
    status=$?
    kill "$owner" 2>/dev/null || true
    wait "$owner" 2>/dev/null || true
    [[ $status == 0 ]] || tail -20 "$profile/app.log" >&2
}
trap cleanup EXIT
key() { xdotool key --clearmodifiers "$@"; sleep .2; }
wait_window() {
    for _ in {1..50}; do
        window=$(xdotool search --onlyvisible --name "$1" 2>/dev/null | tail -1 || true)
        if [[ -n $window ]]; then printf '%s\n' "$window"; return; fi
        sleep .15
    done
    printf 'FAIL  No window matched %s\n' "$1" >&2
    return 1
}
# Waits until the log has @p count lines matching @p pattern.
wait_log() {
    local count=${2:-1}
    for _ in {1..60}; do
        if (( $(grep -cE "$1" "$profile/app.log" || true) >= count )); then return; fi
        sleep .12
    done
    printf 'FAIL  Missing trace %s\n' "$1" >&2
    return 1
}
size() { identify -format '%wx%h' "$1"; }
until_size() {
    for _ in {1..50}; do
        [[ "$(size "$1")" == "$2" ]] && return
        sleep .12
    done
    printf 'FAIL  %s is %s, not %s\n' "$1" "$(size "$1")" "$2" >&2
    return 1
}
differs() { compare -metric AE -fuzz 4% "$1" "$2" null: 2>&1 || true; }

viewer=$(wait_window '^photo\.jpg( .*Panero)?$')
xdotool windowfocus "$viewer"
xdotool windowsize "$viewer" 1200 800
wait_log 'decoded jpg 640x480'
for _ in {1..50}; do
    (( $(find "$profile/cache/thumbnails/large" -name '*.png' 2>/dev/null | wc -l) >= 3 )) && break
    sleep .12
done
(( $(find "$profile/cache/thumbnails/large" -name '*.png' | wc -l) >= 3 ))
import -window "$viewer" "$shots/imageviewer-view.png"
echo 'PASS  The strip stores its thumbnails in the shared thumbnail cache'

key ctrl+r
wait_log 'image rotated photo\.jpg by 1 \(1\)'
[[ "$(size "$photos/photo.jpg")" == 480x640 ]]
[[ "$(differs "$photos/photo.jpg" <(convert "$profile/original.jpg" -rotate 90 png:-))" == 0 ]]
sleep .3
import -window "$viewer" "$shots/imageviewer-rotated.png"
echo 'PASS  Rotate right turns the JPEG itself, losslessly, and says so only when saved'

key ctrl+z
until_size "$photos/photo.jpg" 640x480
wait_log 'decoded jpg 640x480' 2
[[ "$(compare -metric AE "$photos/photo.jpg" "$profile/original.jpg" null: 2>&1 || true)" == 0 ]]
echo 'PASS  Ctrl+Z turns it back to exactly the original pixels'

key ctrl+l ctrl+l
wait_log 'image rotated photo\.jpg'  2
for _ in {1..40}; do
    (( $(grep -cE 'image rotated photo\.jpg' "$profile/app.log") >= 3 )) && break
    grep -qE 'image rotated photo\.jpg by -2' "$profile/app.log" && break
    sleep .12
done
until_size "$photos/photo.jpg" 640x480
[[ "$(differs "$photos/photo.jpg" <(convert "$profile/original.jpg" -rotate 180 png:-))" == 0 ]]
[[ -z $(find "$photos" -name '.panero-image*') ]]
echo 'PASS  Quick turns are all saved, in order, and leave no temporary files'

key Right
wait_window '^lossy\.webp( .*Panero)?$' >/dev/null
wait_log 'decoded webp'
grep -q 'image viewer keeps the photo before while reading the next' "$profile/app.log"
echo 'PASS  The next photo replaces the one before without "Opening image…" in between'
sleep .3
key ctrl+r
wait_log 'image edit started'
sleep .3
import -window "$viewer" "$shots/imageviewer-rotate-in-edit.png"
sha256sum -c "$profile/webp.sha256" >/dev/null
key ctrl+z Escape
echo 'PASS  A lossy WebP is rotated in Edit and the original stays untouched'

xdotool mousemove --window "$viewer" 600 420 click 3
wait_log 'photo menu shown'
sleep .3
import -window root -crop 1450x1000+0+0 "$shots/imageviewer-photo-menu.png"
key Escape
echo 'PASS  Right-clicking the photo opens its menu'

key f
wait_log 'full screen on'
wait_log 'full screen controls shown'
sleep .4
import -window root "$shots/imageviewer-fullscreen.png"
wait_log 'full screen controls hidden'
xdotool mousemove_relative 30 20
wait_log 'full screen controls shown' 2
echo 'PASS  Full screen controls hide after 2 s and return when the mouse moves'

# The window shows its strip; full screen starts without it and remembers
# its own choice (owner, V3.1 test).
! grep -q 'full screen strip' "$profile/app.log"
key ctrl+shift+f
wait_log 'full screen strip shown'
grep -q '^Full Screen Thumbnails=true$' "$profile/config/panerorc"
sleep .4
import -window root "$shots/imageviewer-fullscreen-strip.png"
# The shown strip stays below the photo when the controls hide (owner, V4 test).
wait_log 'full screen controls hidden' 2
sleep .3
import -window "$viewer" "$profile/strip-idle.png"
[[ "$(convert "$profile/strip-idle.png" -gravity South -crop 100%x60+0+0 +repage -format '%[max]' info:)" != 0 ]]
xdotool mousemove_relative 10 10
wait_log 'full screen controls shown' 3
key ctrl+shift+f
wait_log 'full screen strip hidden'
grep -q '^Show Thumbnails=true$' "$profile/config/panerorc" || ! grep -q '^Show Thumbnails=' "$profile/config/panerorc"
echo 'PASS  Full screen has its own photo strip setting, hidden by default; a shown strip stays below the photo'

xdotool mousemove 725 500 click 2
wait_log 'full screen off'
sleep .3
kill -0 "$owner"
xdotool search --onlyvisible --name '^lossy\.webp( .*Panero)?$' >/dev/null
viewer=$(wait_window '^lossy\.webp( .*Panero)?$')
xdotool windowfocus "$viewer"
xdotool mousemove --window "$viewer" 600 420 click 2
wait_log 'full screen on' 2
sleep .4
xdotool mousemove 725 500 click 2
wait_log 'full screen off' 2
echo 'PASS  A middle click enters and leaves full screen'

xdotool windowfocus "$(wait_window '^lossy\.webp( .*Panero)?$')"
key f
wait_log 'full screen on' 3
key e
wait_log 'image edit started' 2
sleep .5
import -window root "$shots/imageviewer-edit-fullscreen.png"
(( $(grep -c 'full screen off' "$profile/app.log") == 2 ))
key Escape
wait_log 'full screen off' 3
key Escape
sleep .4
echo 'PASS  Edit stays in full screen with its panel; Esc leaves full screen, then Edit'

key Escape
for _ in {1..40}; do
    kill -0 "$owner" 2>/dev/null || break
    sleep .12
done
! kill -0 "$owner" 2>/dev/null
wait "$owner"
X11
