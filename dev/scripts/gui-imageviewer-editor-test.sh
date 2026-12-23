#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
source "$(dirname "$0")/lib/test-env.sh"

root=$(cd "$(dirname "$0")/../.." && pwd)
stage="${PANERO_TEST_STAGE:-$root/build/stage}"
profile=$(mktemp -d /tmp/panero-image-edit.XXXXXX)
test_on_exit 'test_remove "$profile"'
PANERO_DEV_HOME="$profile" "$root/dev/scripts/dev-seed-config.sh" >/dev/null
mkdir -p "$profile"/{photos,cache,data,run}
chmod 700 "$profile/run"
convert -size 120x80 gradient:red-blue "$profile/photos/first.png"
convert -size 100x60 gradient:yellow-green "$profile/photos/second.png"
sha256sum "$profile"/photos/*.png >"$profile/original.sha256"
if [[ -n ${PANERO_EDITOR_CODEC_FIXTURES:-} ]]; then
    mkdir "$profile/codecs"
    cp -- "$PANERO_EDITOR_CODEC_FIXTURES/photo.cr2" "$profile/codecs/camera.cr2"
    cp -- "$PANERO_EDITOR_CODEC_FIXTURES/photo.heic" "$profile/codecs/heic.heic"
    sha256sum "$profile/codecs/camera.cr2" "$profile/codecs/heic.heic" >"$profile/codec-originals.sha256"
fi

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
"$bin" --image-viewer "$profile/photos/first.png" "$profile/photos/second.png" >"$profile/app.log" 2>&1 &
owner=$!
cleanup() {
    status=$?
    kill "$owner" 2>/dev/null || true
    wait "$owner" 2>/dev/null || true
    if [[ $status != 0 ]]; then
        tail -14 "$profile/app.log" >&2
        grep -A5 -E '^\[Image Viewer' "$profile/config/panerorc" >&2 || true
    fi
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
wait_log() {
    for _ in {1..50}; do
        if grep -qE "$1" "$profile/app.log"; then return; fi
        sleep .12
    done
    printf 'FAIL  Missing trace %s\n' "$1" >&2
    return 1
}

# Save a Copy asks for the folder and name; @p 1 replaces the proposed path.
copy_as() {
    local dialog
    dialog=$(wait_window '^Save a Copy$')
    xdotool windowfocus "$dialog"
    sleep .3
    [[ -f "$shots/imageviewer-save-copy.png" ]] || import -window "$dialog" "$shots/imageviewer-save-copy.png"
    if [[ -n ${1:-} ]]; then
        key ctrl+a
        xdotool type --clearmodifiers "$1"
    fi
    key Return
}

viewer=$(wait_window '^first\.png( .*Panero)?$')
xdotool windowfocus "$viewer"
wait_log 'decoded png'
key ctrl+shift+f
grep -qE '^Show Thumbnails=false$' "$profile/config/panerorc"
key ctrl+shift+f
grep -qE '^Show Thumbnails=true$' "$profile/config/panerorc"
echo 'PASS  The bottom photo strip toggles and remembers its visibility'

key i
wait_log 'image properties ready first.png'
key Right
wait_window '^second\.png( .*Panero)?$' >/dev/null
wait_log 'image properties ready second.png'
import -window "$viewer" "$shots/imageviewer-info-pane.png"
key i Left
wait_window '^first\.png( .*Panero)?$' >/dev/null
echo 'PASS  Info stays open while browsing and follows the selected photo'

# Rotate turns the photo itself in View mode; inside Edit it turns the edit.
key e
sleep .3
key ctrl+r
sleep .4
import -window "$viewer" "$shots/imageviewer-editor.png"
xdotool keydown backslash
sleep .25
import -window "$viewer" "$profile/before.png"
xdotool keyup backslash
sleep .25
import -window "$viewer" "$profile/after.png"
[[ "$(compare -metric AE "$profile/before.png" "$profile/after.png" null: 2>&1 || true)" != 0 ]]
echo 'PASS  Holding Compare (backslash) and releasing it changes the displayed photo'
# Leaving with changes opens the save window (with Discard Edits); Esc stays.
key Escape
prompt=$(wait_window '^Save Edited Photo$')
xdotool windowfocus "$prompt"
sleep .3
import -window "$prompt" "$shots/imageviewer-save-window.png"
key Escape
xdotool windowfocus "$viewer"
key ctrl+z ctrl+shift+z ctrl+s
save=$(wait_window '^Save Edited Photo$')
xdotool windowfocus "$save"
# The first default is Save a Copy; the copy keeps the PNG format.
key Return
copy_as
wait_log 'image edit saved first-edited.png'
[[ "$(identify -format '%wx%h' "$profile/photos/first-edited.png")" == 80x120 ]]
sha256sum -c "$profile/original.sha256" >/dev/null
echo 'PASS  Rotate, undo and redo save a copy while leaving both originals byte-identical'

# The copy joins the photos after its original; the viewer stays on the
# photo being edited (owner, V3.1 test).
wait_log 'saved copy added first-edited.png'
xdotool search --onlyvisible --name '^first\.png( .*Panero)?$' >/dev/null
xdotool windowfocus "$viewer"
key Escape Right
wait_window '^first-edited\.png( .*Panero)?$' >/dev/null
echo 'PASS  A saved copy is added next to its original without switching to it'
key Right
wait_window '^second\.png( .*Panero)?$' >/dev/null
key e
sleep .35
key ctrl+shift+v ctrl+s
save=$(wait_window '^Save Edited Photo$')
xdotool windowfocus "$save"
key Return
copy_as
wait_log 'image edit saved second-edited.png'
[[ "$(identify -format '%wx%h' "$profile/photos/second-edited.png")" == 60x100 ]]
echo 'PASS  Paste Previous Edit applies the saved recipe to a different photo'

xdotool windowfocus "$viewer"
key Escape e
sleep .3
key ctrl+r
sleep .2
key ctrl+s
save=$(wait_window '^Save Edited Photo$')
xdotool windowfocus "$save"
key alt+r
wait_log 'image edit saved second.png'
wait_log 'image viewer decoded png 60x100'
[[ "$(identify -format '%wx%h' "$profile/photos/second.png")" == 60x100 ]]
old_checksum=$(sed -n '2s/ .*//p' "$profile/original.sha256")
trashed=$(find "$XDG_DATA_HOME/Trash/files" -type f -name second.png -print -quit)
[[ "$(sha256sum "$trashed" | cut -d' ' -f1)" == "$old_checksum" ]]
echo 'PASS  Replace Original installs the edit and keeps the original in the private Trash'
grep -qE '^Save Choice=replace$' "$profile/config/panerorc"
xdotool windowfocus "$viewer"
key e
sleep .3
key ctrl+r
sleep .2
key ctrl+s
save=$(wait_window '^Save Edited Photo$')
xdotool windowfocus "$save"
sleep .3
import -window "$save" "$shots/imageviewer-save-remembered.png"
key Escape
xdotool windowfocus "$viewer"
key ctrl+z Escape
echo 'PASS  The save window remembers Replace Original as its default'

# Edit stays open with its tool on the next photo (H7, D-036 Q4).
xdotool windowfocus "$viewer"
key c
wait_log 'image edit started'
started=$(grep -c 'image edit started' "$profile/app.log")
key Left
for _ in {1..50}; do
    (( $(grep -c 'image edit started' "$profile/app.log") > started )) && break
    sleep .12
done
(( $(grep -c 'image edit started' "$profile/app.log") > started ))
sleep .4
import -window "$viewer" "$shots/imageviewer-edit-next-photo.png"
echo 'PASS  Edit stays open when moving to another photo'

# The crop tool (H2, D-040): drag a corner of the frame, Enter applies; Esc
# undoes only what was changed since the tool was opened.
frame=$(grep 'ui: crop frame' "$profile/app.log" | tail -1 | awk '{print $(NF-3), $(NF-2), $(NF-1), $NF}')
read -r fx fy fw fh <<<"$frame"
(( fw > 40 && fh > 40 ))
import -window "$viewer" "$shots/imageviewer-crop-tool.png"
renders=$(grep -c 'ui: edit preview shown' "$profile/app.log")
xdotool mousemove --window "$viewer" $((fx + 1)) $((fy + 1)) mousedown 1
for step in 1 2 3 4 5 6; do
    xdotool mousemove --window "$viewer" $((fx + 1 + step * fw / 16)) $((fy + 1 + step * fh / 16))
    sleep .05
done
sleep .2
import -window "$viewer" "$shots/imageviewer-crop-drag.png"
xdotool mouseup 1
sleep .3
# Moving the frame (like the angle) only redraws: no new rendering (C2).
(( $(grep -c 'ui: edit preview shown' "$profile/app.log") == renders ))
key Return
wait_log 'ui: crop applied'
applied=$(grep 'ui: crop applied' "$profile/app.log" | tail -1 | awk '{print $NF}')
(( ${applied%x*} < fw && ${applied#*x} < fh ))
key c
sleep .3
xdotool mousemove --window "$viewer" $((fx + fw / 2)) $((fy + fh / 2)) mousedown 1 mousemove --window "$viewer" $((fx + fw / 2 + 15)) $((fy + fh / 2)) mouseup 1
sleep .3
key Escape
wait_log 'ui: crop cancelled'
[[ "$(grep 'ui: crop cancelled' "$profile/app.log" | tail -1 | awk '{print $NF}')" == "$applied" ]]
echo "PASS  The crop frame's corner drags without new rendering, Enter applies ($applied) and Esc cancels only the tool's changes"
key ctrl+z Escape

xdotool windowfocus "$viewer"
xdotool mousemove --window "$viewer" 25 16 click 3
sleep .2
key Down Down Down Return
config=$(wait_window '^Configure Photos Toolbar$')
xdotool windowfocus "$config"
import -window "$config" "$shots/imageviewer-toolbar-options.png"
eval "$(xdotool getwindowgeometry --shell "$config")"
key space
xdotool mousemove --window "$config" 142 "$((HEIGHT - 61))" click 1
key Return
# Open With window: Show in Panero is the first button (D-037 order).
grep -qE '^Hidden=show-in-panero$' "$profile/config/panerorc"
grep -qE '^Order=previous,show-in-panero,next,mark,rating,delete,space,' "$profile/config/panerorc"
echo 'PASS  Viewer toolbar button visibility and order are saved'

xdotool windowfocus "$viewer"
key Escape
for _ in {1..40}; do
    kill -0 "$owner" 2>/dev/null || break
    sleep .12
done
! kill -0 "$owner" 2>/dev/null
wait "$owner"

if [[ -d "$profile/codecs" ]]; then
    launch_photo() {
        local path=$1 trace=$2
        "$bin" --image-viewer "$path" >"$profile/app.log" 2>&1 &
        owner=$!
        viewer=$(wait_window "^${path##*/}( .*Panero)?$")
        xdotool windowfocus "$viewer"
        wait_log "image viewer decoded $trace "
        sleep .6
    }
    save_photo() {
        key ctrl+s
        save=$(wait_window '^Save Edited Photo$')
        xdotool windowfocus "$save"
        key "$@"
    }
    close_editor() {
        xdotool windowfocus "$viewer"
        key Escape Escape
        for _ in {1..50}; do
            kill -0 "$owner" 2>/dev/null || break
            sleep .12
        done
        ! kill -0 "$owner" 2>/dev/null
        wait "$owner"
    }

    launch_photo "$profile/codecs/camera.cr2" cr2
    dimensions=$(grep -oE 'decoded cr2 [0-9]+x[0-9]+' "$profile/app.log" | tail -1 | cut -d' ' -f3)
    key ctrl+r
    save_photo alt+s
    wait_log 'image edit saved camera.cr2.xmp'
    grep -qE 'panero:Recipe' "$profile/codecs/camera.cr2.xmp"
    close_editor

    launch_photo "$profile/codecs/camera.cr2" cr2
    key e
    save_photo alt+x
    copy_as
    wait_log 'image edit saved camera-edited.jpg'
    [[ "$(identify -format '%wx%h' "$profile/codecs/camera-edited.jpg")" == "${dimensions#*x}x${dimensions%x*}" ]]
    close_editor
    echo 'PASS  RAW saves an XMP sidecar and reloads the rotation for JPEG export'

    launch_photo "$profile/codecs/heic.heic" heic
    dimensions=$(grep -oE 'decoded heic [0-9]+x[0-9]+' "$profile/app.log" | tail -1 | cut -d' ' -f3)
    key ctrl+r
    save_photo alt+c
    copy_as
    wait_log 'image edit saved heic-edited.jpg'
    [[ "$(identify -format '%wx%h' "$profile/codecs/heic-edited.jpg")" == "${dimensions#*x}x${dimensions%x*}" ]]
    sha256sum -c "$profile/codec-originals.sha256" >/dev/null
    close_editor
    echo 'PASS  HEIC exports an edited JPEG and leaves the original unchanged'
fi

if [[ -n ${PANERO_EDITOR_FULL_TEST_DIR:-} || -n ${PANERO_EDITOR_READONLY_TEST_DIR:-} ]]; then
    "$bin" --image-viewer "$profile/photos/first.png" >"$profile/app.log" 2>&1 &
    owner=$!
    viewer=$(wait_window '^first\.png( .*Panero)?$')
    xdotool windowfocus "$viewer"
    wait_log 'image viewer decoded png 120x80'
    key ctrl+r
    for path in "${PANERO_EDITOR_FULL_TEST_DIR:-}" "${PANERO_EDITOR_READONLY_TEST_DIR:-}"; do
        [[ -n $path ]] || continue
        xdotool windowfocus "$viewer"
        key ctrl+s
        save=$(wait_window '^Save Edited Photo$')
        xdotool windowfocus "$save"
        key alt+c
        copy_as "$path/unwritable-edit.jpg"
        warning=$(wait_window '^Could Not Save Photo$')
        xdotool windowfocus "$warning"
        key Return
        xdotool windowfocus "$viewer"
        key Escape
        prompt=$(wait_window '^Save Edited Photo$')
        xdotool windowfocus "$prompt"
        key Escape
        head -1 "$profile/original.sha256" | sha256sum -c - >/dev/null
        [[ ! -e "$path/unwritable-edit.jpg" ]]
        [[ -z $(find "$path" -maxdepth 1 -name '.panero-image.*' -print -quit) ]]
        printf 'PASS  An unwritable destination (%s) keeps the photo byte-identical and the edit open\n' "${path##*/}"
    done
fi
X11
