#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Paste Edit to Marked Photos (PH-9, TOOLS-SPEC §4.3) in the staged build
# under Xvfb with a throw-away home: an edit (a quarter turn) saved as a copy
# of a.jpg is pasted onto the marked photos from the photo's menu. Asked once:
# Save Copies writes NAME-edited.* next to each photo (a GIF gets a JPEG) and
# leaves the photos and the photo the edit came from alone; one Undo takes the
# copies to the Trash. Replace Originals turns the JPEG and the PNG in place
# with their originals in the Trash, lists the GIF it cannot replace, and one
# Undo brings both originals back byte for byte. The edit bar's paste button
# has the same command in its menu.
set -euo pipefail
source "$(dirname "$0")/lib/test-env.sh"

root=$(cd "$(dirname "$0")/../.." && pwd)
stage="${PANERO_TEST_STAGE:-$root/build/stage}"
[ -x "$stage/usr/bin/panero" ] || { echo "Stage the app in $stage first." >&2; exit 2; }
profile=$(mktemp -d /tmp/panero-paste.XXXXXX)
test_on_exit 'test_remove "$profile"'
PANERO_DEV_HOME="$profile" "$root/dev/scripts/dev-seed-config.sh" >/dev/null
mkdir -p "$profile"/{photos,cache,data,run}
chmod 700 "$profile/run"
convert -size 640x480 gradient:navy-orange -quality 90 "$profile/photos/a.jpg"
convert -size 480x320 gradient:purple-yellow -quality 90 "$profile/photos/b.jpg"
convert -size 320x200 gradient:green-white "$profile/photos/c.png"
convert -size 200x120 gradient:red-blue "$profile/photos/e.gif"
convert -size 300x100 gradient:black-white -quality 90 "$profile/photos/f.jpg"
python3 -I "$root/dev/scripts/lib/make-dng.py" "$profile/photos/g.dng"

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
sums() { (cd "$photos" && sha256sum "$@"); }
sums a.jpg b.jpg c.png e.gif f.jpg >"$profile/originals.sha256"
"$bin" --image-viewer "$photos/a.jpg" "$photos/b.jpg" "$photos/c.png" "$photos/e.gif" "$photos/f.jpg" "$photos/g.dng" >"$log" 2>&1 &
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
    for _ in {1..100}; do
        if (( $(count "$1") >= count )); then return; fi
        sleep .12
    done
    printf 'FAIL  Missing trace %s\n' "$1" >&2
    return 1
}
title() { xdotool getwindowname "$viewer"; }
go_to() { for _ in {1..8}; do [[ "$(title)" == "$1"* ]] && return; key "$2"; sleep .2; done; [[ "$(title)" == "$1"* ]]; }
size() { identify -format '%wx%h' "$1"; }
# the photo's menu, then Paste Edit to Marked Photos…
paste_from_menu() {
    local n
    n=$(count 'photo menu paste marked=')
    xdotool windowfocus "$viewer"
    xdotool mousemove --window "$viewer" 520 420 click 3
    wait_log 'photo menu paste marked=' $((n + 1))
    read -r x y state <<<"$(grep 'photo menu paste marked=' "$log" | tail -1 | sed 's/.*marked=//; s/,/ /')"
    [[ $state == on ]]
    xdotool mousemove "$x" "$y" click 1
}

viewer=$(wait_window '^a\.jpg( .*Panero)?$')
xdotool windowfocus "$viewer"
wait_log 'decoded jpg 640x480'

# The edit: a quarter turn, saved as a copy of a.jpg (Save a Copy's file dialog).
key e
sleep .4
key ctrl+r
sleep .3
key ctrl+s
save=$(wait_window '^Save Edited Photo$')
xdotool windowfocus "$save"
key Return
dialog=$(wait_window '^Save a Copy$')
xdotool windowfocus "$dialog"
sleep .3
key Return
wait_log 'image edit saved a-edited\.jpg'
[[ "$(size "$photos/a-edited.jpg")" == 480x640 ]]
xdotool windowfocus "$viewer"
key Escape
sleep .3

# Marks: a.jpg (the edit came from it: left out), b.jpg, c.png, e.gif; not f.jpg.
go_to a.jpg Left
key Insert
for name in b.jpg c.png e.gif; do
    go_to "$name" Right
    key Insert
done
paste_from_menu
ask=$(wait_window '^Paste the edit of a\.jpg to 3 marked photos\?$')
wait_log 'paste edit asked photos=3 default=copies'
sleep .3
import -window "$ask" "$shots/paste-marked-ask.png"
xdotool windowfocus "$ask"
key Return
wait_log 'paste edit done mode=copies copies=3 replaced=0 sidecars=0 refused=0'
[[ "$(size "$photos/b-edited.jpg")" == 320x480 ]]
[[ "$(size "$photos/c-edited.png")" == 200x320 ]]
[[ "$(size "$photos/e-edited.jpg")" == 120x200 ]]
[[ ! -e "$photos/a-edited-2.jpg" && ! -e "$photos/f-edited.jpg" ]]
sums -c "$profile/originals.sha256" >/dev/null
wait_log 'pasted copy added e-edited\.jpg'
[[ -z $(find "$photos" -name '.panero-*') ]]
grep -qE '^Paste Choice=copies$' "$profile/config/panerorc"
sleep .4
import -window "$viewer" "$shots/paste-marked-copies.png"
echo 'PASS  Save Copies writes b-edited.jpg, c-edited.png and e-edited.jpg (turned) and leaves every photo as it was'

xdotool windowfocus "$viewer"
key ctrl+z
wait_log 'paste edit undone restored=0 removed=3 failed=0'
[[ ! -e "$photos/b-edited.jpg" && ! -e "$photos/c-edited.png" && ! -e "$photos/e-edited.jpg" ]]
[[ -f "$trash/b-edited.jpg" && -f "$trash/c-edited.png" && -f "$trash/e-edited.jpg" ]]
wait_log 'photo left out e-edited\.jpg'
echo 'PASS  One Undo takes the three copies to the Trash and out of the strip'

# Replace Originals (Alt+R): the JPEG and the PNG change in place, the GIF cannot.
paste_from_menu
ask=$(wait_window '^Paste the edit of a\.jpg to 3 marked photos\?$')
xdotool windowfocus "$ask"
key alt+r
wait_log 'paste edit done mode=replace copies=0 replaced=2 sidecars=0 refused=1'
errors=$(wait_window '^Paste Edit$')
sleep .3
import -window "$errors" "$shots/paste-marked-refused.png"
xdotool windowfocus "$errors"
key Return
[[ "$(size "$photos/b.jpg")" == 320x480 && "$(size "$photos/c.png")" == 200x320 ]]
[[ "$(sha256sum "$trash/b.jpg" | cut -d' ' -f1)" == "$(grep ' b.jpg$' "$profile/originals.sha256" | cut -d' ' -f1)" ]]
[[ "$(sha256sum "$trash/c.png" | cut -d' ' -f1)" == "$(grep ' c.png$' "$profile/originals.sha256" | cut -d' ' -f1)" ]]
(cd "$photos" && grep -E ' (a.jpg|e.gif|f.jpg)$' "$profile/originals.sha256" | sha256sum -c >/dev/null)
grep -qE '^Paste Choice=replace$' "$profile/config/panerorc"
[[ -z $(find "$photos" -name '.panero-*') ]]
echo 'PASS  Replace Originals turns b.jpg and c.png in place (originals in the Trash) and lists the GIF it cannot replace'

xdotool windowfocus "$viewer"
key ctrl+z
wait_log 'paste edit undone restored=2 removed=0 failed=0'
sums -c "$profile/originals.sha256" >/dev/null
[[ "$(size "$photos/b.jpg")" == 480x320 ]]
echo 'PASS  One Undo brings both originals back byte for byte'

# The edit bar's paste button has the command in its menu.
go_to b.jpg Left
n=$(count 'edit paste button=')
key e
wait_log 'edit paste button=' $((n + 1))
read -r x y state <<<"$(grep 'edit paste button=' "$log" | tail -1 | sed 's/.*button=//; s/,/ /')"
[[ $state == on ]]
xdotool mousemove "$x" "$y" click 1
wait_log 'paste menu shown marked=on'
sleep .3
import -window root "$shots/paste-marked-edit-menu.png"
key Escape
xdotool windowfocus "$viewer"
key Escape
echo "PASS  The edit bar's paste button offers Paste Edit to Marked Photos in its menu"

# A RAW photo: its edit is the .xmp file. Pasted twice; then another program changes that
# file: Undo brings the first edit back and keeps the newer one in the Trash (review 1-18).
unmark() { go_to "$1" "$2"; key Insert; }
xdotool windowfocus "$viewer"
unmark a.jpg Left; unmark b.jpg Right; unmark c.png Right; unmark e.gif Right; unmark g.dng Right
paste_raw() { # answers the question, waits for the end of the paste
    local n; n=$(count 'paste edit done mode=replace copies=0 replaced=0 sidecars=1')
    paste_from_menu
    ask=$(wait_window '^Paste the edit of a\.jpg to the marked photo\?$'); xdotool windowfocus "$ask"; key alt+r
    wait_log 'paste edit done mode=replace copies=0 replaced=0 sidecars=1' $((n + 1))
}
printf '<x:xmpmeta xmlns:x="adobe:ns:meta/"><!-- first --></x:xmpmeta>' >"$photos/g.dng.xmp"
cp "$photos/g.dng.xmp" "$profile/first.xmp"
paste_raw
! cmp -s "$photos/g.dng.xmp" "$profile/first.xmp"
printf '<!-- newer -->' >>"$photos/g.dng.xmp"
cp "$photos/g.dng.xmp" "$profile/newer.xmp"
xdotool windowfocus "$viewer"
key ctrl+z
wait_log 'paste edit undone restored=1 removed=0 failed=0'
cmp "$photos/g.dng.xmp" "$profile/first.xmp"
[[ -e "$trash/g.dng.xmp" ]] || { echo 'FAIL  the newer edit of the RAW photo is gone' >&2; exit 1; }
cmp "$trash/g.dng.xmp" "$profile/newer.xmp"
echo 'PASS  Undo on a RAW photo: the first edit is back, the newer one is in the Trash'
X11
