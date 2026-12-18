#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The picture of the Activity's look H (PANERO_ACTIVITY_LOOK=h,
# paneroactivitylooks.h): during a long copy the window title starts with the
# percentage, and the taskbar shows it (com.canonical.Unity.LauncherEntry: a
# count on Zorin's taskbar, a bar on Ubuntu's dock and KDE's taskbar). Runs
# under GNOME Shell (X11) in a private Xvfb display with Zorin's taskbar
# extension, as on Zorin OS, and a throw-away profile:
# build/activity-outside-shots/{taskbar,title,screen}.png
#
#   dev/scripts/make-activity-outside-mockup.sh   (after staging the build)
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
stage="${PANERO_TEST_STAGE:-$root/build/stage}"
shots="$root/build/activity-outside-shots"
[ -x "$stage/usr/bin/panero" ] || { echo "Stage the app in $stage first." >&2; exit 2; }
command -v gnome-shell >/dev/null || { echo "SKIP  gnome-shell is not installed"; exit 0; }
[ -d /usr/share/gnome-shell/extensions/zorin-taskbar@zorinos.com ] || { echo "SKIP  Zorin's taskbar is not installed"; exit 0; }
rm -rf "$shots"; mkdir -p "$shots"
profile=$(mktemp -d /tmp/panero-aout.XXXXXX)
trap 'fusermount3 -u "$profile/run/doc" 2>/dev/null || fusermount -u "$profile/run/doc" 2>/dev/null || true; rm -rf "$profile"' EXIT
PANERO_DEV_HOME="$profile" "$root/dev/scripts/dev-seed-config.sh" >/dev/null
mkdir -p "$profile"/{cache,data,run} "$profile/Data/L/Holiday photos" "$profile/Data/R"
chmod 700 "$profile/run"
python3 -I -c "
import os, sys
d = sys.argv[1]
for i in range(80000):
    with open(os.path.join(d, 'IMG_%05d.jpg' % i), 'wb') as f:
        f.write(os.urandom(4096))
" "$profile/Data/L/Holiday photos"
plugins=$(find "$stage/usr/lib" -type d -path '*/panero/plugins' -print -quit)

env -i PATH="$stage/usr/bin:/usr/bin:/bin" HOME="$profile" XDG_CONFIG_HOME="$profile/config" XDG_DATA_HOME="$profile/data" \
    XDG_CACHE_HOME="$profile/cache" XDG_RUNTIME_DIR="$profile/run" LANG=C.UTF-8 \
    XDG_DATA_DIRS="$stage/usr/share:/usr/local/share:/usr/share" PANERO_PLUGIN_DIR="$plugins" \
    PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_NO_WHATS_NEW=1 PANERO_UI_TRACE=1 PANERO_ACTIVITY_LOOK=h \
    xvfb-run -a -s '-screen 0 1400x900x24 +extension GLX' \
    dbus-run-session -- bash -euo pipefail -s -- "$stage/usr/bin/panero" "$profile" "$shots" <<'SESSION'
bin=$1; profile=$2; shots=$3
# Zorin's taskbar, as on Zorin OS (in this throw-away profile's settings only)
gsettings set org.gnome.shell disable-user-extensions false
gsettings set org.gnome.shell enabled-extensions "['zorin-taskbar@zorinos.com']"
gsettings set org.gnome.shell favorite-apps "['io.github.norbcraft.panero.desktop']"
gnome-shell --x11 >"$profile/shell.log" 2>&1 &
shell=$!
app=
cleanup() {
    [ -n "$app" ] && kill "$app" 2>/dev/null || true
    kill "$shell" 2>/dev/null || true
    wait 2>/dev/null || true
}
trap cleanup EXIT
for _ in {1..80}; do
    xprop -root _NET_SUPPORTING_WM_CHECK 2>/dev/null | grep -q 'window id' && break
    sleep .25
done
sleep 4
xdotool key Escape; sleep 1
export QT_QPA_PLATFORM=xcb GDK_BACKEND=x11
"$bin" --left="$profile/Data/L" --right="$profile/Data/R" >"$profile/app.log" 2>&1 &
app=$!
for _ in {1..80}; do
    w=$(xdotool search --onlyvisible --name 'Panero$' 2>/dev/null | tail -1 || true)
    [ -n "$w" ] && break
    sleep .25
done
[ -n "$w" ] || { echo "FAIL  no Panero window"; exit 1; }
sleep 2
eval "$(xdotool getwindowgeometry --shell "$w")"
xdotool mousemove $((X + 300)) $((Y + 300)) click 1; sleep .5
xdotool key Home; sleep .3; xdotool key Down; sleep .3
xdotool key F5; sleep 1.5; xdotool key Return; sleep 3
xdotool key Escape; sleep 1.5
import -window root "$shots/screen.png"
# Zorin's taskbar shows the count only while another window is active (as for
# notifications): minimize Panero, the copy goes on
xdotool windowminimize "$w"; sleep 1.5
import -window root "$shots/screen-minimized.png"
grep "ui: activity outside" "$profile/app.log" | tail -1
grep 'ui: activity outside' "$profile/app.log" | tail -2
echo "title: $(xdotool getwindowname "$w")"
SESSION
cd "$shots"
# the taskbar (Zorin's: at the bottom) and the window's title bar
convert screen-minimized.png -crop 180x48+0+852 +repage -resize 200% taskbar.png
convert screen.png -crop 700x36+350+0 +repage title.png
# for the page: the title bar, and the taskbar (twice as large) under it
convert title.png \( taskbar.png -background black -gravity west -extent 700x96 \) -append look-h.png
ls "$shots"
