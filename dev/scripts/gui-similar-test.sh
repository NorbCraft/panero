#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Similar Photos (PH-8, TOOLS-SPEC §4.3) in the staged build under Xvfb
# with a throw-away home. Seven photos: a burst of three of one view (the
# middle one sharp, the others soft), another view right after, a pair of
# a third view an hour later (the second sharp) and a lone photo. The
# photo's menu opens Similar Photos: two groups, the sharp ones starred.
# Keep the Best marks the soft ones of the first group, Keep the Best of
# Every Group the soft one of the pair as well; Move 3 to Trash puts the
# three soft photos in the Trash in one step, the groups go; one Undo
# brings the three back; Esc leaves the mode. The lone photo was marked
# before for something else: it is in no group, so it is not counted and stays.
set -euo pipefail
source "$(dirname "$0")/lib/test-env.sh"

root=$(cd "$(dirname "$0")/../.." && pwd)
stage="${PANERO_TEST_STAGE:-$root/build/stage}"
[ -x "$stage/usr/bin/panero" ] || { echo "Stage the app in $stage first." >&2; exit 2; }
profile=$(mktemp -d /tmp/panero-similar.XXXXXX)
test_on_exit 'test_remove "$profile"'
PANERO_DEV_HOME="$profile" "$root/dev/scripts/dev-seed-config.sh" >/dev/null
mkdir -p "$profile"/{photos,cache,data,run}
chmod 700 "$profile/run"
python3 -I - "$profile/photos" <<'PY'
import sys
from PIL import Image, ImageDraw, ImageFilter
folder = sys.argv[1]
def view(kind):
    image = Image.new('RGB', (1200, 900), (120, 170, 230))
    draw = ImageDraw.Draw(image)
    if kind == 1:
        draw.ellipse((850, 100, 1010, 260), fill=(250, 220, 90))
        draw.rectangle((100, 420, 460, 820), fill=(160, 60, 40))
        draw.rectangle((580, 520, 800, 820), fill=(90, 60, 140))
        for x in range(0, 1200, 40):
            draw.line((x, 830, x + 20, 900), fill=(30, 30, 30), width=3)
    elif kind == 2:
        draw.rectangle((0, 0, 1200, 450), fill=(20, 40, 90))
        draw.polygon([(200, 800), (600, 200), (1000, 800)], fill=(240, 240, 240))
        for y in range(470, 900, 30):
            draw.line((0, y, 1200, y + 10), fill=(10, 80, 20), width=4)
    elif kind == 3:
        for x in range(0, 1200, 150):
            draw.rectangle((x, 0, x + 75, 900), fill=(200, 200, 40))
        draw.ellipse((400, 300, 800, 700), fill=(10, 10, 10))
    else:
        draw.rectangle((0, 0, 600, 900), fill=(240, 120, 20))
        draw.text((700, 400), 'lone', fill=(0, 0, 0))
    return image
def save(name, image, taken, soft=0):
    if soft:
        image = image.filter(ImageFilter.GaussianBlur(soft))
    exif = Image.Exif()
    exif[0x0132] = taken
    exif[0x8769] = {0x9003: taken}
    image.save(f'{folder}/{name}', quality=92, exif=exif)
save('s1.jpg', view(1), '2026:03:09 10:00:00', soft=4)
save('s2.jpg', view(1), '2026:03:09 10:00:01')
save('s3.jpg', view(1), '2026:03:09 10:00:02', soft=7)
save('t.jpg', view(2), '2026:03:09 10:00:04')
save('u1.jpg', view(3), '2026:03:09 11:00:00', soft=5)
save('u2.jpg', view(3), '2026:03:09 11:00:03')
save('v.jpg', view(4), '2026:03:09 12:00:00')
PY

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
trash=$profile/data/Trash/files
log=$profile/app.log
"$bin" --image-viewer "$photos"/s1.jpg "$photos"/s2.jpg "$photos"/s3.jpg "$photos"/t.jpg "$photos"/u1.jpg "$photos"/u2.jpg "$photos"/v.jpg >"$log" 2>&1 &
owner=$!
cleanup() {
    status=$?
    kill "$owner" 2>/dev/null || true
    wait "$owner" 2>/dev/null || true
    [[ $status == 0 ]] || grep 'ui: \(similar\|trash\)' "$log" | tail -20 >&2
}
trap cleanup EXIT
key() { xdotool key --clearmodifiers "$@"; sleep .25; }
wait_window() {
    for _ in {1..60}; do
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
    for _ in {1..160}; do
        if (( $(count "$1") >= count )); then return; fi
        sleep .12
    done
    printf 'FAIL  Missing trace %s\n' "$1" >&2
    return 1
}
point() { grep "$1" "$log" | tail -1 | sed "s/.*$2=\([0-9]*\),\([0-9]*\).*/\1 \2/"; }

viewer=$(wait_window '^s1\.jpg( .*Panero)?$')
xdotool windowfocus "$viewer"
wait_log 'decoded jpg'

# marked before, for something else (5-16)
for _ in 1 2 3 4 5 6; do key Right; done
wait_window '^v\.jpg( .*Panero)?$' >/dev/null
key Insert
for _ in 1 2 3 4 5 6; do key Left; done
wait_window '^s1\.jpg( .*Panero)?$' >/dev/null
sleep .5

# the photo's menu opens Similar Photos
xdotool mousemove --window "$viewer" 520 420 click 3
wait_log 'photo menu similar='
read -r x y <<<"$(point 'photo menu similar=' similar)"
xdotool mousemove "$x" "$y" click 1
wait_log 'similar mode on photos=7 skipped=0'
wait_log 'similar groups=2 read=7 best=s2\.jpg/3,u2\.jpg/2'
wait_log 'similar geometry keep='
sleep .5
import -window "$viewer" "$shots/similar-mode.png"
echo 'PASS  The photo menu opens Similar Photos: two groups (s1–s3, u1–u2), the sharp s2 and u2 suggested'

# Keep the Best in the first group, then in every group
read -r x y <<<"$(grep 'similar geometry keep=' "$log" | tail -1 | sed 's/.*keep=\([0-9]*\),\([0-9]*\).*/\1 \2/')"
xdotool mousemove "$x" "$y" click 1
wait_log 'similar keep best s2\.jpg marks=2'
read -r x y <<<"$(point 'similar geometry keep=' all)"
xdotool mousemove "$x" "$y" click 1
wait_log 'similar keep best .*marks=3'
sleep .3
import -window "$viewer" "$shots/similar-marked.png"
echo 'PASS  Keep the Best marks the soft photos of a group, of every group'

# Move 3 to Trash: one step; the groups go
read -r x y <<<"$(point 'similar geometry keep=' trash)"
xdotool mousemove "$x" "$y" click 1
wait_log 'trash marked photos=3'
wait_log 'trash marked done removed=3'
wait_log 'similar regrouped groups=0 read=4'
[[ ! -e "$photos/s1.jpg" && ! -e "$photos/s3.jpg" && ! -e "$photos/u1.jpg" && -f "$photos/s2.jpg" && -f "$photos/u2.jpg" ]]
[[ -f "$photos/v.jpg" ]] || { echo 'FAIL  A photo marked before, in no group, went to the Trash too' >&2; exit 1; }
[[ -f "$trash/s1.jpg" && -f "$trash/s3.jpg" && -f "$trash/u1.jpg" ]]
sleep .3
import -window "$viewer" "$shots/similar-trashed.png"
echo 'PASS  Move 3 to Trash puts the three soft photos in the Trash at once; no groups are left'

xdotool windowfocus "$viewer"
key ctrl+z
for _ in {1..60}; do [[ -f "$photos/s1.jpg" && -f "$photos/s3.jpg" && -f "$photos/u1.jpg" ]] && break; sleep .2; done
[[ -f "$photos/s1.jpg" && -f "$photos/s3.jpg" && -f "$photos/u1.jpg" ]]
echo 'PASS  One Undo brings the three back'

xdotool windowfocus "$viewer"
key Escape
wait_log 'similar mode off'
echo 'PASS  Esc leaves Similar Photos'
X11
