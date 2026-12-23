#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Markup in Edit (PH-5, TOOLS-SPEC §4.3) in the staged build under Xvfb with
# a throw-away home. A grey photo with a black square: Edit → Markup; an
# arrow and a rectangle are dragged, a yellow large text is typed, an area
# is pixelated. With Select the arrow is picked and Delete removes it (the
# photo itself stays: Delete is the Trash's key elsewhere); Undo brings it
# back. Adjust shows the edit with the markup drawn into it; Save a Copy
# writes it: the copy has the red rectangle's edge, the yellow text and the
# blocks where they were drawn, and the original is unchanged.
set -euo pipefail
source "$(dirname "$0")/lib/test-env.sh"

root=$(cd "$(dirname "$0")/../.." && pwd)
stage="${PANERO_TEST_STAGE:-$root/build/stage}"
[ -x "$stage/usr/bin/panero" ] || { echo "Stage the app in $stage first." >&2; exit 2; }
profile=$(mktemp -d /tmp/panero-markup.XXXXXX)
test_on_exit 'test_remove "$profile"'
PANERO_DEV_HOME="$profile" "$root/dev/scripts/dev-seed-config.sh" >/dev/null
mkdir -p "$profile"/{photos,cache,data,run}
chmod 700 "$profile/run"
python3 -I - "$profile/photos" <<'PY'
import sys
from PIL import Image, ImageDraw
folder = sys.argv[1]
image = Image.new('RGB', (1200, 800), (128, 128, 128))
draw = ImageDraw.Draw(image)
draw.rectangle((500, 300, 700, 500), fill=(0, 0, 0))
# fine stripes where the area is pixelated
for x in range(840, 1100, 4):
    draw.rectangle((x, 560, x + 1, 740), fill=(255, 255, 255))
image.save(f'{folder}/photo.png')
PY
sha=$(sha256sum "$profile/photos/photo.png" | cut -d' ' -f1)

export HOME="$profile" XDG_CONFIG_HOME="$profile/config" XDG_DATA_HOME="$profile/data"
export XDG_CACHE_HOME="$profile/cache" XDG_RUNTIME_DIR="$profile/run"
export XDG_DATA_DIRS="$stage/usr/share:/usr/local/share:/usr/share"
export PANERO_PLUGIN_DIR
PANERO_PLUGIN_DIR=$(find "$stage/usr/lib" -type d -path '*/panero/plugins' -print -quit)
export QT_QPA_PLATFORM=xcb PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_NO_WHATS_NEW=1 PANERO_UI_TRACE=1
export MESA_SHADER_CACHE_DISABLE=true # Xvfb would write it after the folder is gone
unset WAYLAND_DISPLAY SESSION_MANAGER

xvfb-run -a -s '-screen 0 1450x1000x24' dbus-run-session -- bash -euo pipefail -s -- \
    "$stage/usr/bin/panero" "$profile" "$root/build" "$sha" <<'X11'
bin=$1; profile=$2; shots=$3; sha=$4
photos=$profile/photos
log=$profile/app.log
"$bin" --image-viewer "$photos"/photo.png >"$log" 2>&1 &
owner=$!
cleanup() {
    status=$?
    kill "$owner" 2>/dev/null || true
    wait "$owner" 2>/dev/null || true
    [[ $status == 0 ]] || grep 'ui: \(markup\|edit\|image edit\)' "$log" | tail -20 >&2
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
click() { xdotool mousemove "$1" "$2"; sleep .1; xdotool click 1; sleep .2; }
# a drag in photo units (0…1) of the photo shown at $px,$py ($pw × $ph)
drag() {
    local x1 y1 x2 y2 i
    x1=$(python3 -c "print(round($px + $1 * $pw))"); y1=$(python3 -c "print(round($py + $2 * $ph))")
    x2=$(python3 -c "print(round($px + $3 * $pw))"); y2=$(python3 -c "print(round($py + $4 * $ph))")
    xdotool mousemove "$x1" "$y1"; sleep .1
    xdotool mousedown 1
    for i in 1 2 3 4 5 6; do
        xdotool mousemove "$((x1 + (x2 - x1) * i / 6))" "$((y1 + (y2 - y1) * i / 6))"; sleep .05
    done
    xdotool mouseup 1; sleep .25
}
at() { python3 -c "print(round($px + $1 * $pw), round($py + $2 * $ph))"; }

viewer=$(wait_window '^photo\.png( .*Panero)?$')
xdotool windowfocus "$viewer"
wait_log 'decoded png'

# Edit → Markup: the layer comes over the photo
key e
wait_log 'image edit started'
wait_log 'edit tools '
read -r x y <<<"$(point 'edit tools ' markup)"
click "$x" "$y"
wait_log 'markup panel '
wait_log 'markup photo='
read -r px py pw ph <<<"$(grep 'markup photo=' "$log" | tail -1 | sed 's/.*photo=\([0-9]*\),\([0-9]*\) \([0-9]*\)x\([0-9]*\).*/\1 \2 \3 \4/')"
(( pw > 300 && ph > 200 ))

# an arrow (the tool at the start), a rectangle round the black square
drag 0.15 0.2 0.38 0.34
wait_log 'markup items=1 kinds=arrow$'
read -r x y <<<"$(point 'markup panel ' markupTool2)"
click "$x" "$y"
wait_log 'markup tool rectangle'
drag 0.4 0.35 0.6 0.65
wait_log 'markup items=2 kinds=arrow,rectangle$'
echo 'PASS  Markup draws an arrow and a rectangle where they are dragged'

# yellow, large text typed on the photo
read -r x y <<<"$(point 'markup panel ' markupColour1)"
click "$x" "$y"
read -r x y <<<"$(point 'markup panel ' markupLarge)"
click "$x" "$y"
read -r x y <<<"$(point 'markup panel ' markupTool4)"
click "$x" "$y"
wait_log 'markup tool text'
read -r x y <<<"$(at 0.08 0.7)"
click "$x" "$y"
wait_log 'markup typing at=.* new'
xdotool type --delay 40 'Panero'
key Return
wait_log 'markup items=3 kinds=arrow,rectangle,text$'
# an area pixelated
read -r x y <<<"$(point 'markup panel ' markupTool7)"
click "$x" "$y"
drag 0.7 0.7 0.92 0.92
wait_log 'markup items=4 kinds=arrow,rectangle,text,pixelate$'
sleep .4
import -window "$viewer" "$shots/markup-drawn.png"
echo 'PASS  Yellow large text is typed onto the photo and an area is pixelated'

# Select the arrow; Delete removes it, not the photo
read -r x y <<<"$(point 'markup panel ' markupTool0)"
click "$x" "$y"
wait_log 'markup tool select'
read -r x y <<<"$(at 0.265 0.27)"
click "$x" "$y"
sleep .3
import -window "$viewer" "$shots/markup-selected.png"
key Delete
wait_log 'markup items=3 kinds=rectangle,text,pixelate$'
sleep .5
[[ -f "$photos/photo.png" ]]
if grep -q 'ui: .*trash' "$log"; then echo 'FAIL  Delete reached the Trash' >&2; exit 1; fi
xdotool windowfocus --sync "$viewer"
key ctrl+z
wait_log 'markup shown items=4'
echo 'PASS  Select and Delete remove the arrow (the photo stays); Undo brings it back'

# Adjust shows the edit with the markup drawn in; Save a Copy writes it
shown=$(count 'edit preview shown edited')
read -r x y <<<"$(point 'edit tools ' adjust)"
click "$x" "$y"
wait_log 'edit preview shown edited' $((shown + 1))
sleep .5
import -window "$viewer" "$shots/markup-adjust.png"
xdotool windowfocus --sync "$viewer"
key ctrl+s
save=$(wait_window '^Save Edited Photo$')
xdotool windowfocus "$save"
key Return
# Save a Copy asks for the name: the one proposed
dialog=$(wait_window '^Save a Copy$')
xdotool windowfocus "$dialog"
sleep .3
key Return
wait_log 'image edit saved photo-edited.png'
[[ "$(sha256sum "$photos/photo.png" | cut -d' ' -f1)" == "$sha" ]]
python3 -I - "$photos/photo-edited.png" <<'PY'
import sys
from PIL import Image
image = Image.open(sys.argv[1]).convert('RGB')
assert image.size == (1200, 800), image.size
def red(x, y):
    r, g, b = image.getpixel((x, y))
    return r > 180 and g < 110 and b < 110
# the rectangle's left edge (x 0.4 → 480) at mid-height, its inside untouched
assert any(red(x, 400) for x in range(472, 490)), [image.getpixel((x, 400)) for x in range(472, 490)]
assert image.getpixel((600, 400)) == (0, 0, 0), image.getpixel((600, 400))
# the arrow is back (its middle, x 0.265 → 318, y 0.27 → 216)
assert any(red(318 + dx, 216 + dy) for dx in range(-6, 7) for dy in range(-6, 7))
# yellow text from about (96, 560)
yellow = sum(1 for x in range(90, 500) for y in range(555, 640)
             if image.getpixel((x, y))[0] > 200 and image.getpixel((x, y))[1] > 160 and image.getpixel((x, y))[2] < 90)
assert yellow > 300, yellow
# the stripes are blocks now: neighbours along a row are alike
row = [image.getpixel((x, 650))[0] for x in range(860, 1080)]
changes = sum(1 for a, b in zip(row, row[1:]) if abs(a - b) > 40)
assert changes < 20, changes
# outside the markup the photo is as it was
assert image.getpixel((1150, 100)) == (128, 128, 128), image.getpixel((1150, 100))
PY
echo 'PASS  Save a Copy writes the markup into the copy (rectangle, arrow, text, blocks); the original is unchanged'
X11
