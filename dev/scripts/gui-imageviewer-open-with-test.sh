#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
# Exercise the external launcher and D-Bus forwarding without a real profile.
set -euo pipefail
source "$(dirname "$0")/lib/test-env.sh"
root=$(cd "$(dirname "$0")/../.." && pwd)
stage="${PANERO_TEST_STAGE:-$root/build/stage}"
profile=$(mktemp -d /tmp/panero-open-images.XXXXXX)
test_on_exit 'test_remove "$profile"'
PANERO_DEV_HOME="$profile" "$root/dev/scripts/dev-seed-config.sh" >/dev/null
mkdir -p "$profile"/{photos,left,right,cache,data,run}
chmod 700 "$profile/run"
for color in blue green red; do
    convert -size 75x45 "xc:$color" "$profile/photos/$color.png"
done
convert -size 75x45 xc:gray "$profile/left/single.png"

export HOME="$profile" XDG_CONFIG_HOME="$profile/config" XDG_DATA_HOME="$profile/data"
export XDG_CACHE_HOME="$profile/cache" XDG_RUNTIME_DIR="$profile/run"
export XDG_DATA_DIRS="$stage/usr/share:/usr/local/share:/usr/share"
export PANERO_PLUGIN_DIR
PANERO_PLUGIN_DIR=$(find "$stage/usr/lib" -type d -path '*/panero/plugins' -print -quit)
export PANERO_UI_TRACE=1 QT_QPA_PLATFORM=xcb PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_NO_WHATS_NEW=1
unset WAYLAND_DISPLAY SESSION_MANAGER

xvfb-run -a -s '-screen 0 1400x960x24' dbus-run-session -- bash -euo pipefail -c '
    bin=$1; profile=$2; shots=$3
    owner=
    cleanup() {
        if [[ -n "$owner" ]]; then kill "$owner" 2>/dev/null || true; wait "$owner" 2>/dev/null || true; fi
    }
    trap cleanup EXIT
    wait_window() {
        local mode=$1 expression=$2 window
        for _ in $(seq 1 60); do
            window=$(xdotool search --onlyvisible "$mode" "$expression" 2>/dev/null | tail -1 || true)
            if [[ -n "$window" ]]; then printf "%s\n" "$window"; return 0; fi
            kill -0 "$owner" 2>/dev/null || break
            sleep .13
        done
        tail -20 "$profile/app.log" >&2
        return 1
    }
    photo() { wait_window --name "^$1\.png( .*Panero)?$"; }
    close_viewer() { xdotool windowfocus "$1" key Escape >/dev/null; sleep .22; }
    cd "$profile/photos"
    "$bin" --image-viewer green.png >"$profile/app.log" 2>&1 &
    owner=$!
    first=$(photo green)
    if xdotool search --onlyvisible --class "^panero$" >/dev/null 2>&1; then
        echo "FAIL  Standalone launch showed a file-manager window"
        exit 1
    fi
    [[ "$(xdotool getwindowpid "$first")" == "$owner" ]]
    xdotool windowfocus "$first" key Left >/dev/null
    photo blue >/dev/null
    echo "PASS  Standalone Open With browses the folder without starting the file manager"

    timeout 6 "$bin" --image-viewer "$profile/photos/red.png" "$profile/photos/green.png"
    second=$(photo red)
    [[ "$(xdotool getwindowpid "$second")" == "$owner" ]]
    xdotool windowfocus "$second" key Right >/dev/null
    photo green >/dev/null
    xdotool key space >/dev/null
    photo red >/dev/null
    echo "PASS  A second invocation reuses the process and keeps the supplied file order"
    close_viewer "$second"
    close_viewer "$first"
    for _ in $(seq 1 45); do
        kill -0 "$owner" 2>/dev/null || break
        sleep .14
    done
    ! kill -0 "$owner" 2>/dev/null
    wait "$owner"
    echo "PASS  The last viewer closes the standalone process"

    "$bin" --left="$profile/left" --right="$profile/right" --image-viewer "$profile/photos/green.png" >"$profile/app.log" 2>&1 &
    owner=$!
    viewer=$(photo green)
    xdotool windowfocus "$viewer" key Insert Right >/dev/null
    photo red >/dev/null
    xdotool key --clearmodifiers ctrl+Return >/dev/null
    main=$(wait_window --class "^panero$")
    [[ "$(xdotool getwindowpid "$main")" == "$owner" ]]
    sleep .8
    import -window "$main" "$shots/imageviewer-show-in-panero.png"
    xdotool windowfocus "$main" key F5 >/dev/null
    sleep .6
    "$4/dev/scripts/xfocus-top.sh" >/dev/null
    xdotool key Return >/dev/null
    for _ in $(seq 1 32); do
        [[ -f "$profile/left/green.png" || -f "$profile/right/green.png" ]] && break
        sleep .15
    done
    if [[ ( ! -f "$profile/left/green.png" && ! -f "$profile/right/green.png" )
       || -e "$profile/left/red.png" || -e "$profile/right/red.png" ]]; then
        find "$profile/left" "$profile/right" -maxdepth 1 -type f -printf "%P\n" >&2
        tail -16 "$profile/app.log" >&2
        exit 1
    fi
    echo "PASS  Show in Panero opens the file manager and transfers the viewer marks"
    cleanup

    "$bin" --left="$profile/left" --right="$profile/right" --image-viewer "$profile/photos/green.png" >"$profile/app.log" 2>&1 &
    owner=$!
    viewer=$(photo green)
    sleep .6
    eval "$(xdotool getwindowgeometry --shell "$viewer")"
    xdotool mousemove "$((X + WIDTH / 2))" "$((Y + HEIGHT / 2))" click --repeat 2 --delay 80 1 >/dev/null
    main=$(wait_window --class "^panero$")
    [[ "$(xdotool getwindowpid "$main")" == "$owner" ]]
    for _ in $(seq 1 30); do
        xdotool search --onlyvisible --name "^green\.png( .*Panero)?$" >/dev/null 2>&1 || break
        sleep .15
    done
    ! xdotool search --onlyvisible --name "^green\.png( .*Panero)?$" >/dev/null 2>&1
    echo "PASS  A double-click on the photo goes back to Panero and closes the viewer"
    # the tabs that were open stay (owner, 0.12.0~dev.1): a new tab on the left, used again
    for _ in $(seq 1 30); do grep -q "ui: reveal folder=$profile/photos current=green.png .*side=left" "$profile/app.log" && break; sleep .15; done
    grep -q "ui: reveal folder=$profile/photos current=green.png .*side=left" "$profile/app.log"
    [[ "$(grep -c "ui: reveal tab=new" "$profile/app.log")" == 1 ]]
    import -window "$main" "$shots/imageviewer-new-left-tab.png"
    timeout 6 "$bin" --image-viewer "$profile/photos/red.png"
    viewer=$(photo red)
    xdotool windowfocus "$viewer"; sleep .3; xdotool key --clearmodifiers ctrl+Return >/dev/null
    for _ in $(seq 1 30); do grep -q "ui: reveal folder=$profile/photos current=red.png .*side=left" "$profile/app.log" && break; sleep .15; done
    grep -q "ui: reveal folder=$profile/photos current=red.png .*side=left" "$profile/app.log"
    grep -q "ui: reveal tab=open" "$profile/app.log"
    echo "PASS  The photo shows in a new tab on the left; the next one uses that tab"
    cleanup

    "$bin" --left="$profile/left" --right="$profile/right" >"$profile/app.log" 2>&1 &
    owner=$!
    main=$(wait_window --class "^panero$")
    timeout 6 "$bin" --image-viewer "$profile/photos/red.png"
    viewer=$(photo red)
    [[ "$(xdotool getwindowpid "$viewer")" == "$owner" ]]
    import -window "$viewer" "$shots/imageviewer-open-with.png"
    close_viewer "$viewer"
    kill -0 "$owner"
    [[ "$(xdotool getwindowpid "$main")" == "$owner" ]]
    echo "PASS  Open With reuses a running file manager and closing the viewer leaves it open"
' bash "$stage/usr/bin/panero" "$profile" "$root/build" "$root"
