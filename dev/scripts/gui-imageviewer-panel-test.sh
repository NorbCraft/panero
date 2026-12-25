#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
# Test the viewer entry points and cursor return in a disposable Xvfb session.
set -euo pipefail
source "$(dirname "$0")/lib/test-env.sh"
root=$(cd "$(dirname "$0")/../.." && pwd)
build=$(realpath "${1:-$root/build}")
stage="${PANERO_TEST_STAGE:-$build/stage}"
[ -x "$stage/usr/bin/panero" ] || { echo "Stage the app in $stage first." >&2; exit 2; }

profile=$(mktemp -d /tmp/panero-viewer-panel.XXXXXX)
test_on_exit 'chmod u+w "$profile/blocked" 2>/dev/null || true; test_remove "$profile"'
PANERO_DEV_HOME="$profile" "$root/dev/scripts/dev-seed-config.sh" >/dev/null
chmod 700 "$profile"
mkdir -p "$profile"/{data,cache,left,right,multiframe,single,blocked,panero-cloud/fixture}
kwriteconfig5 --file "$profile/config/panerorc" --group Advanced --key "Confirm Delete" true
kwriteconfig5 --file "$profile/config/panerorc" --group Advanced --key "Confirm Trash" true   # the Trash question is optional since D-045 B15
kwriteconfig5 --file "$profile/config/panerorc" --group "Panero Appearance" --key "Show Drive Buttons" false   # click positions assume no drive bar (on by default since D-046)
for color in red green blue; do
    convert -size 500x300 "xc:$color" "$profile/left/$color.png"
done
for color in orange violet; do
    convert -size 500x300 "xc:$color" "$profile/right/$color.png"
done
printf 'plain text\n' >"$profile/left/note.txt"
convert -delay 40 -size 160x120 xc:red xc:blue -loop 0 "$profile/multiframe/animated.gif"
convert -size 160x120 xc:green xc:yellow "$profile/multiframe/pages.tiff"
cp "$profile/left/blue.png" "$profile/single/last.png"
cp "$profile/left/blue.png" "$profile/blocked/locked.png"
cp "$profile/left/blue.png" "$profile/panero-cloud/fixture/remote.png"
export HOME="$profile" XDG_CONFIG_HOME="$profile/config" XDG_DATA_HOME="$profile/data"
export XDG_CACHE_HOME="$profile/cache" XDG_RUNTIME_DIR="$profile"
export XDG_DATA_DIRS="$stage/usr/share:/usr/local/share:/usr/share"
export PANERO_PLUGIN_DIR
PANERO_PLUGIN_DIR=$(find "$stage/usr/lib" -type d -path '*/panero/plugins' -print -quit)
export QT_QPA_PLATFORM=xcb PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_NO_WHATS_NEW=1 PANERO_UI_TRACE=1
unset WAYLAND_DISPLAY SESSION_MANAGER

xvfb-run -a -s '-screen 0 1400x960x24' dbus-run-session -- bash -euo pipefail -c '
    root=$1; build=$2; profile=$3; stage=$4
    "$stage/usr/bin/panero" --left="$profile/left" --right="$profile/right" >"$profile/panero.log" 2>&1 &
    pid=$!
    cleanup() { kill "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; }
    trap cleanup EXIT

    wait_window() {
        local query="$1" mode="${2:---name}" window
        for _ in $(seq 1 60); do
            window=$(xdotool search --onlyvisible "$mode" "$query" 2>/dev/null | tail -1 || true)
            if [ -n "$window" ]; then
                printf "%s\n" "$window"
                return 0
            fi
            sleep 0.15
        done
        echo "FAIL  missing window: $query" >&2
        xwininfo -root -tree | head -25 >&2 || true
        tail -14 "$profile/panero.log" >&2
        return 1
    }

    focus() { xdotool windowfocus "$1" >/dev/null; }
    key() { xdotool key --clearmodifiers "$@" >/dev/null; sleep 0.2; }
    photo() { wait_window "^$1\\.png( .*Panero)?$"; }
    main=$(wait_window "^panero$" --class)
    focus "$main"
    eval "$("$root/dev/scripts/xwin.sh")"
    xdotool mousemove "$((X+490))" "$((Y+175))" click 1 >/dev/null
    key Home Down F3
    viewer=$(photo blue)
    focus "$viewer"
    wm_class=$(xprop -id "$viewer" WM_CLASS)
    printf "%s\n" "$wm_class"
    grep -q "io.github.norbcraft.panero.imageviewer" <<<"$wm_class"
    echo "PASS  F3 from the left panel and distinct X11 window class"
    key Right
    photo green >/dev/null
    key Right Right
    photo red >/dev/null
    key space
    photo blue >/dev/null
    key BackSpace
    photo red >/dev/null
    echo "PASS  Session order, arrow stop, and Space/Backspace wrap"
    key F11 Escape
    photo red >/dev/null
    key Escape
    focus "$main"
    key F3
    viewer=$(photo red)
    echo "PASS  Escape leaves full screen first and the cursor returns to the last photo"
    focus "$viewer"
    key Escape

    focus "$main"
    xdotool mousemove "$((X+975))" "$((Y+175))" click 1 >/dev/null
    key Home Down Return
    viewer=$(photo orange)
    focus "$viewer"
    key Right
    photo violet >/dev/null
    import -window "$viewer" "$build/imageviewer-window.png"
    key Escape
    echo "PASS  Enter opens and browses the right panel"

    focus "$main"
    key ctrl+q
    sleep 0.6
    key F3
    viewer=$(photo violet)
    focus "$viewer"
    key Escape
    echo "PASS  F3 opens the image while Quick View is enabled"

    focus "$main"
    key ctrl+q
    xdotool mousemove "$((X+490))" "$((Y+160))" click --repeat 2 --delay 80 1 >/dev/null
    viewer=$(photo blue)
    focus "$viewer"
    key Escape
    echo "PASS  Double-click opens the image"

    focus "$main"
    key ctrl+i
    xdotool type --clearmodifiers green >/dev/null
    sleep 0.5
    xdotool mousemove "$((X+490))" "$((Y+160))" click 1 >/dev/null
    key F3
    viewer=$(photo green)
    focus "$viewer"
    key space
    photo green >/dev/null
    key Escape
    echo "PASS  The viewer uses the filtered panel order"

    focus "$main"
    key ctrl+l
    xdotool type --clearmodifiers "$profile/multiframe" >/dev/null
    key Return
    xdotool mousemove "$((X+490))" "$((Y+175))" click 1 >/dev/null
    key Home Down F3
    viewer=$(wait_window "^animated\.gif( .*Panero)?$")
    focus "$viewer"
    frame_color() {
        import -window "$viewer" -crop 1x1+500+295 -depth 8 rgb:- | od -An -tx1 | tr -d " \n"
    }
    saw_red=0
    saw_blue=0
    for _ in $(seq 1 32); do
        case "$(frame_color)" in
            ff0000) saw_red=1 ;;
            0000ff) saw_blue=1 ;;
        esac
        [[ "$saw_red$saw_blue" == 11 ]] && break
        sleep .08
    done
    [[ "$saw_red$saw_blue" == 11 ]]
    echo "PASS  GIF playback changes the visible frame"

    key Right
    viewer=$(wait_window "^pages\.tiff( .*Panero)?$")
    sleep .5
    [[ "$(frame_color)" == 008000 ]]
    key ctrl+Next
    [[ "$(frame_color)" == ffff00 ]]
    key ctrl+Prior
    [[ "$(frame_color)" == 008000 ]]
    key Escape
    echo "PASS  Multipage TIFF opens on page one and switches pages without changing photos"

    # Open a temporary source tab, then close it while its viewer stays open.
    focus "$main"
    key ctrl+t
    key ctrl+l
    xdotool type --clearmodifiers "$profile/left" >/dev/null
    key Return
    sleep .6
    key Home Down F3
    viewer=$(photo blue)
    focus "$viewer"
    key Right
    photo green >/dev/null
    focus "$main"
    key ctrl+shift+Prior
    key ctrl+Next
    focus "$viewer"
    key Escape
    focus "$main"
    key F3
    viewer=$(photo green)
    echo "PASS  Closing the viewer follows its reordered source tab"
    focus "$main"
    key ctrl+w
    focus "$viewer"
    key Escape
    focus "$main"
    key F3
    viewer=$(photo green)
    echo "PASS  Closing the source tab restores the folder and photo in the active panel"

    focus "$viewer"
    key Left Insert Right Insert Delete
    prompt=$(wait_window "^Move to Trash")
    focus "$prompt"
    key Escape
    photo green >/dev/null
    [[ -f "$profile/left/green.png" && -f "$profile/left/blue.png" ]]
    echo "PASS  Cancelling deletion leaves the photo and session unchanged"

    focus "$viewer"
    key Delete
    prompt=$(wait_window "^Move to Trash")
    focus "$prompt"
    key Return
    viewer=$(photo red)
    [[ ! -e "$profile/left/green.png" && -f "$profile/left/blue.png" ]]
    echo "PASS  Trash removes only the displayed photo and advances to the next"
    # the panel has to see the photo go, or its mark is still there after Undo: at once with
    # a file watcher, within half a second when none is free on this computer
    sleep 1.2

    focus "$viewer"
    key Escape
    focus "$main"
    key ctrl+z
    for _ in $(seq 1 32); do
        [[ -f "$profile/left/green.png" ]] && break
        sleep .15
    done
    [[ -f "$profile/left/green.png" ]]
    echo "PASS  The file manager Undo restores the Trashed photo"
    key F5
    wait_window "^Copy" >/dev/null
    "$root/dev/scripts/xfocus-top.sh" >/dev/null
    key Return
    for _ in $(seq 1 80); do
        [[ -f "$profile/right/blue.png" ]] && break
        sleep .15
    done
    if ! [[ -f "$profile/right/blue.png" && ! -e "$profile/right/green.png" && ! -e "$profile/right/red.png" ]]; then
        echo "FAIL  the copy of the marked photo; the other folder has: $(ls "$profile/right" | tr "\n" " ")"
        grep "ui:" "$profile/panero.log" | tail -25
        exit 1
    fi
    echo "PASS  The viewer mark survives closing and is used by file-manager copy"

    left_folder() {
        focus "$main"
        key Escape
        xdotool mousemove "$((X+490))" "$((Y+175))" click 1 >/dev/null
        key ctrl+l
        xdotool type --clearmodifiers "$1" >/dev/null
        key Return
        sleep .6
        key Home Down F3
    }

    left_folder "$profile/single"
    viewer=$(photo last)
    focus "$viewer"
    key Delete
    prompt=$(wait_window "^Move to Trash")
    focus "$prompt"
    key Return
    for _ in $(seq 1 32); do
        [[ ! -e "$profile/single/last.png" ]] && break
        sleep .15
    done
    [[ ! -e "$profile/single/last.png" ]]
    sleep .5
    ! xdotool search --onlyvisible --name "^last\.png( .*Panero)?$" >/dev/null 2>&1
    echo "PASS  Trashing the last photo closes the empty viewer"

    left_folder "$profile/blocked"
    viewer=$(photo locked)
    chmod a-w "$profile/blocked"
    focus "$viewer"
    key Insert Delete
    prompt=$(wait_window "^Move to Trash")
    focus "$prompt"
    key Return
    sleep 1
    # D-046: a failed Trash move is reported, never silent (D-060 B3: a
    # Panero pop-up named by its heading)
    error=$(wait_window "^Could not move .*locked\.png.* to the Trash")
    focus "$error"
    key Return
    sleep .5
    [[ -f "$profile/blocked/locked.png" ]]
    photo locked >/dev/null
    chmod u+w "$profile/blocked"
    echo "PASS  A failed Trash job is reported and leaves the photo in the viewer"
    focus "$viewer"
    key Escape

    left_folder "$profile/panero-cloud/fixture"
    viewer=$(photo remote)
    focus "$viewer"
    key Delete
    prompt=$(wait_window "^Delete Permanently")
    focus "$prompt"
    key Return
    [[ -f "$profile/panero-cloud/fixture/remote.png" ]]
    photo remote >/dev/null
    echo "PASS  Permanent deletion on a slow path defaults to Cancel"
    focus "$viewer"
    # D-045: a cloud photo is read once it is shown (as in Windows); no Load step
    key i
    for _ in $(seq 1 30); do
        grep -qE "image properties ready remote.png" "$profile/panero.log" && break
        sleep .15
    done
    grep -qE "image properties ready remote.png" "$profile/panero.log"
    import -window "$viewer" "$build/imageviewer-properties.png"
    echo "PASS  The Info pane shows the properties of a cloud photo once it is shown"
' bash "$root" "$build" "$profile" "$stage"
