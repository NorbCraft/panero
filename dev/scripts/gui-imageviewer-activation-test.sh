#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window activation of the image viewer under a real window manager (H8):
# runs GNOME Shell (Mutter) as the X11 window manager of a private Xvfb
# display, with a cleared environment, a throw-away home and its own D-Bus
# session, so nothing reaches the desktop session it is started from.
# (Panero runs as an X11 client under Mutter on Zorin, D-031. A headless
# Wayland shell would start Xwayland through systemd user units, which an
# isolated session does not have.)
#
# - A photo opened from another application while Panero runs (the second
#   process forwards its startup id over D-Bus) comes to the front, although
#   that application has the focus: Mutter's focus-stealing prevention lets
#   it through because the click that asked for it is newer.
# - The image viewer's launcher without a photo opens Panero in Pictures (N8).
set -euo pipefail
source "$(dirname "$0")/lib/test-env.sh"

root=$(cd "$(dirname "$0")/../.." && pwd)
stage="${PANERO_TEST_STAGE:-$root/build/stage}"
[ -x "$stage/usr/bin/panero" ] || { echo "Stage the app in $stage first." >&2; exit 2; }
command -v gnome-shell >/dev/null || { echo "SKIP  gnome-shell is not installed"; exit 0; }
profile=$(mktemp -d /tmp/panero-activation.XXXXXX)
# The document portal of the test session mounts run/doc; unmount it first.
test_on_exit 'fusermount3 -u "$profile/run/doc" 2>/dev/null || fusermount -u "$profile/run/doc" 2>/dev/null || true; test_remove "$profile"'
PANERO_DEV_HOME="$profile" "$root/dev/scripts/dev-seed-config.sh" >/dev/null
mkdir -p "$profile"/{photos,cache,data/applications,run,Pictures}
chmod 700 "$profile/run"
convert -size 160x120 gradient:red-blue "$profile/photos/a.png"
convert -size 160x120 gradient:green-yellow "$profile/photos/b.png"
plugins=$(find "$stage/usr/lib" -type d -path '*/panero/plugins' -print -quit)
# The launcher a file manager would use: the staged viewer, with startup notification.
cat >"$profile/data/applications/panero-test-viewer.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Panero Image Viewer (test)
Exec=$stage/usr/bin/panero --image-viewer %F
StartupNotify=true
EOF
# A small GTK window whose button opens a photo with the launcher, as
# "Open" in another application would.
cat >"$profile/launcher.py" <<'EOF'
import sys
import gi
gi.require_version('Gtk', '3.0')
from gi.repository import Gio, Gtk

desktop, photo = sys.argv[1], sys.argv[2]

def clicked(button):
    context = button.get_display().get_app_launch_context()
    context.set_timestamp(Gtk.get_current_event_time())
    Gio.DesktopAppInfo.new_from_filename(desktop).launch([Gio.File.new_for_path(photo)], context)
    print('launched', flush=True)

window = Gtk.Window(title='other application')
button = Gtk.Button(label='Open photo')
button.connect('clicked', clicked)
window.add(button)
window.set_default_size(320, 200)
window.connect('destroy', Gtk.main_quit)
window.show_all()
Gtk.main()
EOF

test_system_bus "$profile/run"
env -i PATH="${PATH%%:*}:/usr/bin:/bin" PANERO_TEST_RUN="$PANERO_TEST_RUN" DBUS_SYSTEM_BUS_ADDRESS="$DBUS_SYSTEM_BUS_ADDRESS" HOME="$profile" XDG_CONFIG_HOME="$profile/config" XDG_DATA_HOME="$profile/data" \
    XDG_CACHE_HOME="$profile/cache" XDG_RUNTIME_DIR="$profile/run" LANG=C.UTF-8 \
    XDG_DATA_DIRS="$profile/data:$stage/usr/share:/usr/local/share:/usr/share" PANERO_PLUGIN_DIR="$plugins" \
    PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_NO_WHATS_NEW=1 PANERO_UI_TRACE=1 \
    xvfb-run -a -s '-screen 0 1400x900x24 +extension GLX' \
    dbus-run-session -- bash -euo pipefail -s -- "$stage/usr/bin/panero" "$profile" <<'SESSION'
bin=$1; profile=$2
gnome-shell --x11 >"$profile/shell.log" 2>&1 &
shell=$!
pids=()
cleanup() {
    status=$?
    for pid in "${pids[@]}"; do kill "$pid" 2>/dev/null || true; done
    kill "$shell" 2>/dev/null || true
    wait 2>/dev/null || true
    if [[ $status != 0 ]]; then
        tail -12 "$profile/app.log" >&2 2>/dev/null || true
        echo "--- launcher:" >&2; cat "$profile/python.log" >&2 2>/dev/null || true
        grep -iE 'warning|error' "$profile/shell.log" | tail -8 >&2 || true
    fi
}
trap cleanup EXIT
for _ in {1..80}; do
    xprop -root _NET_SUPPORTING_WM_CHECK 2>/dev/null | grep -q 'window id' && break
    sleep .25
done
xprop -root _NET_SUPPORTING_WM_CHECK | grep -q 'window id' || { echo 'FAIL  GNOME Shell did not start' >&2; exit 1; }
# GNOME starts in the Activities overview; leave it.
sleep 3
xdotool key Escape
sleep 1
export QT_QPA_PLATFORM=xcb GDK_BACKEND=x11
unset WAYLAND_DISPLAY
wait_window() {
    for _ in {1..80}; do
        window=$(xdotool search --onlyvisible --name "$1" 2>/dev/null | tail -1 || true)
        if [[ -n $window ]]; then printf '%s\n' "$window"; return; fi
        sleep .15
    done
    printf 'FAIL  No window matched %s\n' "$1" >&2
    return 1
}

"$bin" --image-viewer >"$profile/launcher.log" 2>&1 &
pids+=($!)
wait_window '^Pictures — Panero$' >/dev/null
kill "${pids[-1]}"
wait "${pids[-1]}" 2>/dev/null || true
echo 'PASS  The viewer launcher without a photo opens Panero in Pictures'

"$bin" --image-viewer "$profile/photos/a.png" >"$profile/app.log" 2>&1 &
pids+=($!)
first=$(wait_window '^a\.png( .*Panero)?$')
python3 "$profile/launcher.py" "$profile/data/applications/panero-test-viewer.desktop" "$profile/photos/b.png" >"$profile/python.log" 2>&1 &
pids+=($!)
other=$(wait_window '^other application$')
sleep .5
# The user switches to the other application and presses its Open button
# (Return on the focused button): that application now has the focus.
xdotool windowactivate --sync "$other"
sleep .3
[[ $(xdotool getactivewindow) == "$other" ]] || { echo 'FAIL  The other application did not get the focus' >&2; exit 1; }
xdotool key Return
for _ in {1..30}; do grep -q launched "$profile/python.log" && break; sleep .1; done
grep -q launched "$profile/python.log" || { echo 'FAIL  The other application did not launch the viewer' >&2; exit 1; }
second=$(wait_window '^b\.png( .*Panero)?$')
[[ $second != "$first" ]]
for _ in {1..30}; do
    [[ $(xdotool getactivewindow 2>/dev/null) == "$second" ]] && break
    sleep .1
done
[[ $(xdotool getactivewindow) == "$second" ]] || { echo "FAIL  Active window is $(xdotool getactivewindow), not the new viewer $second" >&2; exit 1; }
echo 'PASS  A photo opened from another application comes to the front in the running Panero'
SESSION
