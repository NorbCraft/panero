#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test on Wayland, in a private GNOME Shell (lib/gnome-session.sh): the desktop
# starts Panero itself, as a click in the taskbar or in Zorin's menu does (the owner's T1
# on 0.5.0~rc.1).
#
#   new     "New Window" of the desktop opens a second window beside the first. GNOME and
#           Zorin run the plain start for it (shell_app_open_new_window: a click on the
#           running Panero in Zorin's menu, a middle click or Ctrl+click on its icon, and
#           the right-click menu as long as the desktop knows an older menu file). A click
#           on the icon and a folder from another program still go to the open window.
#   photo   A double click on a photo closes it and brings Panero to the front, whichever
#           program was in front before: one opened from another program, one from the panel.
#
# Needs gnome-shell with --headless; skips without it.
#
#   dev/scripts/gui-wayland-windows-test.sh [new|photo]   (default: both)
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
source "$ROOT/dev/scripts/lib/gnome-session.sh"
CASES=${1:-new photo}
STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
SHOTS="$ROOT/build/wayland-windows${1:+-$1}${PANERO_TEST_TAG:+-$PANERO_TEST_TAG}-shots"
gs_available || { echo "SKIP  needs gnome-shell with --headless"; exit 0; }

GS=$(mktemp -d /tmp/panero-ww.XXXXXX) # a short folder: the session's sockets live in it
BIN=$(mktemp -d /tmp/panero-wb.XXXXXX) # what the desktop finds as "panero"
rm -rf "$SHOTS"; mkdir -p "$SHOTS"
finish() { gs_stop; rm -rf "$GS" "$BIN"; }
test_on_exit finish
PLUGINS=$(ls -d "$STAGE"/usr/lib/*/panero/plugins | head -1)
cat > "$BIN/panero" <<SH
#!/bin/bash
export PANERO_UI_TRACE=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_NO_WHATS_NEW=1 PANERO_PLUGIN_DIR="$PLUGINS"
export XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share"
echo "start: \$*" >> "$GS/starts"
exec "$STAGE/usr/bin/panero" "\$@" >> "$GS/panero-\$\$.log" 2>&1
SH
chmod +x "$BIN/panero"
# the menu file of a Panero without "New Window" (0.4.0); the update to this one comes while
# the desktop runs, and it goes on using what it read
MENU=$STAGE/usr/share/applications/io.github.norbcraft.panero.desktop; mkdir -p "$BIN/share/applications"
sed '/^Actions=/d; /^\[Desktop Action/,$d' "$MENU" > "$BIN/share/applications/${MENU##*/}"
PATH="$BIN:$PATH" gs_start "$GS" "$BIN/share:$STAGE/usr/share:/usr/local/share:/usr/share" || { echo "FAIL  the private GNOME Shell does not start"; tail -20 "$GS/shell.log"; exit 1; }
gs_client
export HOME="$GS/home" XDG_CONFIG_HOME="$GS/home/.config" XDG_DATA_HOME="$GS/home/.local/share" XDG_CACHE_HOME="$GS/home/.cache" LANG=en_US.UTF-8
D="$HOME/Files"; mkdir -p "$D/sub"
convert -size 1200x800 gradient:orange-navy "$D/photo.jpg"
gsettings set org.gnome.mutter center-new-windows true
APP="imports.gi.Shell.AppSystem.get_default().lookup_app('io.github.norbcraft.panero.desktop')"

rects() { # every main window, the oldest first: x,y,w,h
  gs_eval "global.get_window_actors().map(a => a.meta_window).filter(w => (w.get_title() || '').endsWith('— Panero')).sort((a, b) => a.get_id() - b.get_id())
    .map(w => { const r = w.get_frame_rect(); return [r.x, r.y, r.width, r.height].join(','); }).join(' ')"
}
windows() { # number: so many main windows within 10 s, and not more a moment later
  local i; for ((i = 0; i < 40; i++)); do [ "$(rects | wc -w)" = "$1" ] && { sleep 1; [ "$(rects | wc -w)" = "$1" ] && return 0; }; sleep 0.25; done
  echo "      windows: $(rects)"; return 1
}
beside() { # the last window leaves an edge of the first one on every side
  python3 -I - $(rects) <<'PY'
import sys
r = [tuple(map(int, a.split(','))) for a in sys.argv[1:]]; x, y, w, h = r[-1]; a, b, c, d = r[0]
ok = len(r) > 1 and x - a >= 20 and y - b >= 20 and a + c - x - w >= 20 and b + d - y - h >= 20
print('' if ok else '      windows: ' + ' '.join(sys.argv[1:]), end='' if ok else '\n'); sys.exit(not ok)
PY
}
front() { gs_eval "const w = global.display.focus_window; w ? w.get_title() : ''"; }
focused() { # the end or a part of the title: that window has the keyboard within 8 s, and keeps it
  local i; for ((i = 0; i < 32; i++)); do [[ $(front) == *"$1"* ]] && { sleep 0.6; [[ $(front) == *"$1"* ]] && return 0; }; sleep 0.25; done
  echo "      in front: $(front)"; return 1
}
gone() { local i; for ((i = 0; i < 24; i++)); do [ -z "$(gs_window_rect "$1")" ] && return 0; sleep 0.25; done; return 1; }
activate() { gs_eval "$(_gs_find "$1").activate(global.get_current_time()); true" >/dev/null; sleep 0.8; }
double_click() { # the middle of the window with this title part
  local x y w h; read -r x y w h <<< "$(gs_window_rect "$1")"; x=$((x + w / 2)); y=$((y + h / 2)); gs_move $x $y
  # each press at its real time: the window closes at once, and GNOME ends itself when the
  # last input lies in the future then
  gs_eval "const {Clutter: C, GLib} = imports.gi; const d = $(_gs_device POINTER);
    for (const [at, state] of [[1, 'PRESSED'], [50, 'RELEASED'], [140, 'PRESSED'], [190, 'RELEASED']])
      GLib.timeout_add(GLib.PRIORITY_HIGH, at, () => { d.notify_button(GLib.get_monotonic_time(), 1, C.ButtonState[state]); return false; }); true" >/dev/null
  sleep 0.4
}
# another program: its button starts a command, as a file manager or a mail program does
cat > "$GS/other.py" <<'PY'
import gi, sys
gi.require_version('Gtk', '4.0')
from gi.repository import Gtk, Gio
def activate(app):
    window = Gtk.ApplicationWindow(application=app, title='Other program'); window.set_default_size(700, 400)
    button = Gtk.Button(label='Open'); window.set_child(button)
    def clicked(_button):
        command = open(sys.argv[1]).read().strip()
        Gio.AppInfo.create_from_commandline(command, 'Panero', Gio.AppInfoCreateFlags.SUPPORTS_STARTUP_NOTIFICATION).launch([], window.get_display().get_app_launch_context())
    button.connect('clicked', clicked); window.present(); button.grab_focus()
app = Gtk.Application(application_id='org.example.PaneroOther')
app.connect('activate', activate); app.run([])
PY
other() { # command: the other program is in front and starts it
  echo "$BIN/panero $1" > "$GS/command"
  [ -n "$(gs_window_rect 'Other program')" ] || { python3 -I "$GS/other.py" "$GS/command" >> "$GS/other.log" 2>&1 & }
  gs_wait_window "Other program"; activate "Other program"; focused "Other program" && gs_key Return
}
panero() { gs_eval "$APP.activate(); true" >/dev/null; } # a click on the icon

case_new() {
  gs_eval "$APP.get_name()" >/dev/null; cp "$MENU" "$BIN/share/applications/"; sleep 2
  panero; check "new: the icon opens Panero" windows 1
  focused "— Panero" >/dev/null; sleep 2
  gs_eval "$APP.open_new_window(-1); true" >/dev/null
  check "new: the desktop's New Window opens a second one" windows 2
  check "new: … in front, and the first one is seen around it" beside
  echo "      the desktop ran: $(tail -1 "$GS/starts")"; gs_shot "$SHOTS/new-1.png"
  panero; check "new: a click on the icon opens none" windows 2
  other "$D/sub"
  check "new: a folder from another program opens none" windows 2
  check "new: … it is shown in the window that is open" bash -c "for i in {1..40}; do grep -aqF 'ui: filemanager1 folder=$D/sub tab=new' '$GS'/panero-*.log && exit; sleep .25; done; exit 1"
  check "new: … which is in front" focused "— Panero"
  gs_shot "$SHOTS/new-2.png"
}
case_photo() {
  [ -n "$(rects)" ] || { panero; windows 1; focused "— Panero" >/dev/null; sleep 2; }
  other "--image-viewer $D/photo.jpg"
  check "photo: opened from another program: in front" focused "photo.jpg"
  sleep 1; gs_shot "$SHOTS/photo-1.png"; double_click "photo.jpg"
  check "photo: a double click closes it" gone "photo.jpg"
  check "photo: … and Panero is in front, not the other program" focused "— Panero"
  gs_shot "$SHOTS/photo-2.png"
  # from the panel, with another program in front in between
  gs_key Return; check "photo: opened from the panel" focused "photo.jpg"
  activate "Other program"; activate "photo.jpg"; double_click "photo.jpg"
  check "photo: a double click closes it" gone "photo.jpg"
  check "photo: … and Panero is in front again" focused "— Panero"
  gs_key Return; focused "photo.jpg"; activate "Other program"; activate "photo.jpg"; gs_key Escape
  check "photo: Esc does the same" focused "— Panero"
}
for c in $CASES; do "case_$c"; done
cp "$GS"/panero-*.log "$GS/starts" "$GS/shell.log" "$SHOTS/" 2>/dev/null
echo "wayland-windows: $PASS passed, $FAIL failed (pictures: $SHOTS)"
[ "$FAIL" -eq 0 ]
