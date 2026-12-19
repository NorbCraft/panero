#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Convert & Resize (PH-3, TOOLS-SPEC §4.2) in the staged build under Xvfb
# with a throw-away home: two marked photos (a JPEG with a GPS location and
# a PNG) open the Convert mode from the photo's menu; the remembered
# settings (JPEG, E-mail) come back, the names pattern is typed ([N]-small),
# the photo shown gets its estimated size; Convert… asks with the Save popup
# for a new folder "Converted" next to the photos. The new files are JPEGs
# with the long edge at most 1600 pixels (the small PNG is not enlarged),
# without the location but with the camera; the originals stay byte for
# byte; one Undo moves the new files to the Trash and removes the folder.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
stage="${PANERO_TEST_STAGE:-$root/build/stage}"
[ -x "$stage/usr/bin/panero" ] || { echo "Stage the app in $stage first." >&2; exit 2; }
profile=$(mktemp -d /tmp/panero-convert.XXXXXX)
trap 'rm -rf "$profile"' EXIT
PANERO_DEV_HOME="$profile" "$root/dev/scripts/dev-seed-config.sh" >/dev/null
mkdir -p "$profile"/{photos,cache,data,run}
chmod 700 "$profile/run"
python3 -I - "$profile/photos" <<'PY'
import sys
from PIL import Image
folder = sys.argv[1]
image = Image.linear_gradient('L').resize((2400, 1600)).convert('RGB')
exif = Image.Exif()
exif[0x010F] = 'PaneroCam'          # Make
exif[0x8825] = {1: 'N', 2: (47.0, 30.0, 0.0), 3: 'E', 4: (19.0, 2.0, 0.0)}  # GPS
image.save(f'{folder}/a.jpg', quality=92, exif=exif)
Image.linear_gradient('L').resize((1000, 800)).convert('RGB').save(f'{folder}/b.png')
Image.linear_gradient('L').resize((300, 200)).convert('RGB').save(f'{folder}/c.jpg', quality=90)
PY
# the settings as left last time: JPEG, E-mail, quality 80, without the location
mkdir -p "$profile/config"
cat >>"$profile/config/panerorc" <<'RC'

[Image Viewer]
Convert Settings={"custom":2000,"format":1,"names":"[N]","percent":false,"quality":80,"removeLocation":true,"size":1}
RC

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
out=$photos/Converted
trash=$profile/data/Trash/files
log=$profile/app.log
(cd "$photos" && sha256sum a.jpg b.png c.jpg) >"$profile/originals.sha256"
"$bin" --image-viewer "$photos/a.jpg" "$photos/b.png" "$photos/c.jpg" >"$log" 2>&1 &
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
    for _ in {1..120}; do
        if (( $(count "$1") >= count )); then return; fi
        sleep .12
    done
    printf 'FAIL  Missing trace %s\n' "$1" >&2
    return 1
}
title() { xdotool getwindowname "$viewer"; }
go_to() { for _ in {1..6}; do [[ "$(title)" == "$1"* ]] && return; key "$2"; sleep .2; done; [[ "$(title)" == "$1"* ]]; }
size() { identify -format '%wx%h' "$1"; }
point() { grep "$1" "$log" | tail -1 | sed "s/.*$2=\([0-9]*\),\([0-9]*\).*/\1 \2/"; }
exif() { python3 -I -c 'import sys; from PIL import Image; e = Image.open(sys.argv[1]).getexif(); print(e.get(0x010F, ""), len(e.get_ifd(0x8825)))' "$1"; }

viewer=$(wait_window '^a\.jpg( .*Panero)?$')
xdotool windowfocus "$viewer"
wait_log 'decoded jpg 2400x1600'
[[ "$(exif "$photos/a.jpg")" == "PaneroCam 4" ]]

# a.jpg and b.png marked; the photo's menu opens Convert & Resize
key Insert
go_to b.png Right
key Insert
go_to a.jpg Left
xdotool mousemove --window "$viewer" 520 420 click 3
wait_log 'photo menu convert='
read -r x y <<<"$(point 'photo menu convert=' convert)"
xdotool mousemove "$x" "$y" click 1
wait_log 'convert mode on photos=2'
wait_log 'convert geometry go='
wait_log 'convert estimate a\.jpg 1600x1067 bytes=[0-9]+'
echo 'PASS  The photo menu opens Convert & Resize for the two marked photos; a.jpg will be 1600 × 1067 (E-mail)'

# the names: [N]-small
read -r x y <<<"$(point 'convert geometry go=' names)"
xdotool mousemove "$x" "$y" click 1
sleep .2
key ctrl+a
xdotool type --clearmodifiers '[N]-small'
wait_log 'convert settings .*"names":"\[N\]-small"'
sleep .6
import -window "$viewer" "$shots/convert-mode.png"
echo 'PASS  The names pattern is typed'

# Convert… asks with the Save popup: a new folder "Converted" next to the photos
read -r x y <<<"$(point 'convert geometry go=' go)"
xdotool mousemove "$x" "$y" click 1
wait_log "save popup open title=Convert 2 Photos name=Converted folder=$photos\$"
grep -q '^Convert Settings=.*\[N\]-small' "$profile/config/panerorc"
popup=$(wait_window '^Convert 2 Photos$')
sleep .3
import -window "$popup" "$shots/convert-save-popup.png"
xdotool windowfocus "$popup"
key Return
wait_log 'convert into .*/Converted photos=2'
wait_log 'convert done written=2 refused=0'
wait_log 'convert mode off'
[[ "$(size "$out/a-small.jpg")" == 1600x1067 ]]
[[ "$(size "$out/b-small.jpg")" == 1000x800 ]]
[[ "$(identify -format '%m' "$out/b-small.jpg")" == JPEG ]]
[[ "$(exif "$out/a-small.jpg")" == "PaneroCam 0" ]]
[[ ! -e "$out/c-small.jpg" ]]
(cd "$photos" && sha256sum -c "$profile/originals.sha256" >/dev/null)
[[ -z $(find "$photos" -name '.panero-*') ]]
echo 'PASS  Converted/a-small.jpg (1600 × 1067) and b-small.jpg (not enlarged, JPEG), without the location, camera kept, originals unchanged; the settings remembered'

sleep .5
import -window "$viewer" "$shots/convert-done.png"
xdotool windowfocus "$viewer"
key ctrl+z
wait_log 'convert undone trashed=2 folder=removed'
[[ ! -e "$out" && -f "$trash/a-small.jpg" && -f "$trash/b-small.jpg" ]]
echo 'PASS  One Undo moves both new files to the Trash and removes the folder Panero made'

# Esc leaves the mode; the header's button is there
read -r x y <<<"$(point 'photo menu convert=' convert)"
xdotool mousemove --window "$viewer" 520 420 click 3
wait_log 'photo menu convert=' 2
read -r x y <<<"$(point 'photo menu convert=' convert)"
xdotool mousemove "$x" "$y" click 1
wait_log 'convert mode on photos=2' 2
xdotool windowfocus "$viewer"
key Escape
wait_log 'convert mode off' 2
echo 'PASS  Esc leaves Convert & Resize'
X11
