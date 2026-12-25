#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Regression test for leaving a path draft and for toolbar sizing. Uses a
# staged build, a private X server and D-Bus bus, and disposable folders.
set -euo pipefail
source "$(dirname "$0")/lib/test-env.sh"
root=$(cd "$(dirname "$0")/../.." && pwd)
stage="${PANERO_TEST_STAGE:-$root/build/stage}"
out="$root/build/verify-followup"
profile=$(mktemp -d /tmp/panero-followup.XXXXXX)
test_on_exit 'test_remove "$profile"'
mkdir -p "$out" "$profile"/{config,cache,data,run,Left,Right,Draft}
mkdir -p "$profile/Draft/Preview Folder"
for name in invoice.txt list.csv notes.md draft.txt; do
    printf '%s\n' 'fixture' > "$profile/Draft/Preview Folder/$name"
done
convert -size 80x80 xc:'#e51a7c' "$profile/Draft/Preview Folder/swatch.png"
chmod 700 "$profile/run"
printf '%s\n' 'fixture' >"$profile/Left/test.txt"
printf '%s\n' 'fixture' >"$profile/Right/test.txt"
export HOME="$profile" XDG_RUNTIME_DIR="$profile/run" XDG_CONFIG_HOME="$profile/config"
export XDG_CACHE_HOME="$profile/cache" XDG_DATA_HOME="$profile/data"
export XDG_DATA_DIRS="$stage/usr/share:/usr/local/share:/usr/share"
export PANERO_PLUGIN_DIR="$(find "$stage/usr/lib" -type d -path '*/panero/plugins' -print -quit)"
export QT_QPA_PLATFORM=xcb PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_NO_WHATS_NEW=1 PANERO_UI_TRACE=1
unset WAYLAND_DISPLAY SESSION_MANAGER
xvfb-run -a -s '-screen 0 1400x900x24' dbus-run-session -- bash -euo pipefail -c '
    out=$1; profile=$2; root=$3; stage=$4
    "$stage/usr/bin/panero" --debug --left="$profile/Left" --right="$profile/Right" >"$out/app.log" 2>&1 &
    app=$!
    trap "kill $app 2>/dev/null || true; wait $app 2>/dev/null || true" EXIT
    for _ in $(seq 1 40); do
        win=$(xdotool search --onlyvisible --class "^panero$" | head -1 || true)
        [[ -n "$win" ]] && break
        sleep .25
    done
    [[ -n "$win" ]]
    xdotool windowfocus "$win"
    sleep 2
    eval "$("$root/dev/scripts/xwin.sh")"
    xdotool mousemove "$((X+400))" "$((Y+250))" click 1
    xdotool key ctrl+l
    sleep .2
    xdotool key ctrl+a
    xdotool type "$profile/Draft"
    xdotool mousemove "$((X+400))" "$((Y+250))" click 1
    sleep .5
    grep -q "ui: path editing panel=left editable=1" "$out/app.log"
    grep -q "ui: path editing panel=left editable=0" "$out/app.log"
    xdotool getwindowname "$win" | grep -q "^Left"
    echo "PASS  Clicking back into the list closes an unconfirmed path draft"
    xdotool key ctrl+l
    sleep .2
    xdotool key ctrl+a
    xdotool type "$profile/Draft"
    xdotool key Return
    sleep .8
    xdotool getwindowname "$win" | grep -q "^Draft"
    echo "PASS  Enter applies the edited path"

    import -window root "$out/breadcrumb.png"
    # the right panel current folder name in its path bar, below the drive bar
    xdotool mousemove "$((X+1106))" "$((Y+104))" click 1
    sleep .5
    grep -q "ui: path editing panel=right editable=1" "$out/app.log"
    xdotool mousemove "$((X+400))" "$((Y+250))" click 1
    echo "PASS  Clicking the current folder name opens the path editor"

    xdotool mousemove "$((X+96))" "$((Y+27))" click 3
    sleep .5
    import -window root "$out/toolbar-menu.png"
    xdotool key Down Right Down Down Return
    sleep .5
    grep -q "ui: toolbar icon size=32" "$out/app.log"
    grep -qx "IconSize=32" "$profile/config/panerorc"
    echo "PASS  Toolbar icon size is available in the context menu and persisted"

    grep -q "Panero tabs: left 1 shown false" "$out/app.log"
    grep -q "Panero tabs: right 1 shown false" "$out/app.log"
    xdotool key ctrl+t
    sleep .8
    grep -q "Panero tabs: left 2 shown true" "$out/app.log"
    xdotool key ctrl+w
    sleep .8
    grep "Panero tabs: left" "$out/app.log" | tail -1 | grep -q "1 shown false"
    echo "PASS  The tab strip opens for two tabs and hides again for one"

    xdotool key alt+shift+t
    for _ in $(seq 1 16); do
        sleep .4
        import -window root "$out/folder-overlay.png"
        if convert "$out/folder-overlay.png" -format %c histogram:info: | grep -i "#E51A7C" >/dev/null; then
            echo "PASS  Folder artwork shows a photo even with other file types present"
            exit 0
        fi
    done
    exit 1
' bash "$out" "$profile" "$root" "$stage"
