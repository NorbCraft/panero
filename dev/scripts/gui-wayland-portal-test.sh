#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test of Panero in other programs on Wayland, in a private GNOME Shell
# (lib/gnome-session.sh); gui-portal-test.sh and gui-chooser-test.sh run on Xvfb.
#
#   A  Programs' Open and Save dialogs (FM-8, D-069) through the real desktop portal:
#      Panero's dialog has the keyboard, stays above the program's window (xdg-foreign)
#      and closes with it; the program gets the file. The programs are two small ones,
#      made here with GTK 3 and GTK 4.
#   B  Panero started by the bus for a cloud drive in a dialog (panero --background) is
#      minimised and takes no focus.
#
# Needs gnome-shell with --headless, xdg-desktop-portal and Python's GTK 3 and 4;
# skips without them. Nothing reaches the user's session.
#
#   dev/scripts/gui-wayland-portal-test.sh
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
source "$ROOT/dev/scripts/lib/gnome-session.sh"
STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
SHOTS="$ROOT/build/wayland-portal-shots"
PASS=0; FAIL=0
check() { local what="$1"; shift; if "$@"; then echo "PASS  $what"; PASS=$((PASS + 1)); else echo "FAIL  $what"; FAIL=$((FAIL + 1)); fi; }
FRONTEND=/usr/libexec/xdg-desktop-portal
if ! gs_available || [ ! -x "$FRONTEND" ] || ! python3 -I -c 'import gi; gi.require_version("Gtk", "3.0"); from gi.repository import Gtk' 2>/dev/null \
   || ! python3 -I -c 'import gi; gi.require_version("Gtk", "4.0"); from gi.repository import Gtk' 2>/dev/null; then
  echo "SKIP  needs gnome-shell with --headless, xdg-desktop-portal and Python's GTK 3 and 4"; exit 0
fi

GS=$(mktemp -d /tmp/panero-wp.XXXXXX) # a short folder: the session's sockets live in it
rm -rf "$SHOTS"; mkdir -p "$SHOTS"
finish() { gs_stop; rm -rf "$GS"; }
test_on_exit finish
gs_start "$GS" || { echo "FAIL  the private GNOME Shell does not start"; tail -20 "$GS/shell.log"; exit 1; }
gs_client
export HOME="$GS/home" XDG_CONFIG_HOME="$GS/home/.config" XDG_DATA_HOME="$GS/home/.local/share" XDG_CACHE_HOME="$GS/home/.cache"
export PANERO_UI_TRACE=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_NO_WHATS_NEW=1 LANG=en_US.UTF-8
export PANERO_PLUGIN_DIR; PANERO_PLUGIN_DIR=$(ls -d "$STAGE"/usr/lib/*/panero/plugins | head -1)
DOCS="$HOME/Documents"; mkdir -p "$DOCS/Sub" "$XDG_CONFIG_HOME" "$GS/portals"
printf 'one\n' > "$DOCS/a.txt"

# ---- the desktop portal of this session, with the staged panero-portal as its dialog
cp /usr/share/xdg-desktop-portal/portals/*.portal "$GS/portals/" 2>/dev/null
cp "$STAGE/usr/share/xdg-desktop-portal/portals/panero.portal" "$GS/portals/"
printf '[preferred]\ndefault=gnome;gtk;\norg.freedesktop.impl.portal.FileChooser=panero;\n' > "$GS/portals/portals.conf"
cp "$GS/portals/portals.conf" "$GS/portals/zorin-portals.conf"; cp "$GS/portals/portals.conf" "$GS/portals/gnome-portals.conf"
dbus-update-activation-environment WAYLAND_DISPLAY XDG_CURRENT_DESKTOP XDG_SESSION_TYPE XDG_RUNTIME_DIR HOME XDG_CONFIG_HOME XDG_DATA_HOME XDG_CACHE_HOME
# one that the shell started already ends first: found by this session's runtime folder
for p in $(pgrep -x xdg-desktop-por); do
  tr '\0' '\n' < "/proc/$p/environ" 2>/dev/null | grep -qx "XDG_RUNTIME_DIR=$GS/run" && kill "$p"
done
sleep 0.5
PLOG="$GS/portal.log"
"$(find "$STAGE/usr/lib" -name panero-portal -type f | head -1)" > "$PLOG" 2>&1 &
sleep 0.7
XDG_DESKTOP_PORTAL_DIR="$GS/portals" "$FRONTEND" > "$GS/frontend.log" 2>&1 &
sleep 2

cat > "$GS/gtk3.py" <<'PY'
import gi, sys
gi.require_version('Gtk', '3.0')
from gi.repository import Gtk, GLib
window = Gtk.Window(title='Program GTK3'); window.set_default_size(900, 600); window.add(Gtk.Entry())
window.connect('destroy', Gtk.main_quit); window.show_all()
def ask():
    window.dialog = Gtk.FileChooserNative.new('Open in GTK3', window, Gtk.FileChooserAction.OPEN, None, None)
    window.dialog.connect('response', lambda dialog, answer: print('ANSWER', dialog.get_filename(), flush=True))
    window.dialog.show()
GLib.timeout_add(1000, ask)
Gtk.main()
PY
cat > "$GS/gtk4.py" <<'PY'
import gi
gi.require_version('Gtk', '4.0')
from gi.repository import Gtk, GLib
def activate(app):
    window = Gtk.ApplicationWindow(application=app, title='Program GTK4'); window.set_default_size(900, 600); window.present()
    def saved(dialog, result):
        try:
            print('ANSWER', dialog.save_finish(result).get_path(), flush=True)
        except GLib.Error as error:
            print('ANSWER none', error.message, flush=True)
    def ask():
        app.dialog = Gtk.FileDialog(title='Save in GTK4', initial_name='new.txt')
        app.dialog.save(window, None, saved)
    GLib.timeout_add(1000, ask)
app = Gtk.Application(application_id='org.example.PaneroPortalTest')
app.connect('activate', activate); app.run([])
PY
wait_for() { local i; for ((i = 0; i < ${3:-8} * 4; i++)); do grep -q -- "$2" "$1" 2>/dev/null && return 0; sleep 0.25; done; return 1; }
has() { local all; all=$(gs_windows); [[ $all == *"$1"* ]] || { echo "      windows: $all"; return 1; }; }

# ======================================================================= A: other programs' dialogs
if grep -qa 'KF5WaylandClient' "$STAGE/usr/bin/panero"; then TIED=1; else TIED=0; echo "note  built without KWayland: the dialog is a window of its own"; fi
GTK_USE_PORTAL=1 python3 -I "$GS/gtk3.py" > "$GS/gtk3.txt" 2>&1 & P3=$!
check "GTK 3: Panero's dialog opens" gs_wait_window "Open in GTK3" 12
sleep 1; gs_shot "$SHOTS/a1-gtk3.png"
check "… it has the keyboard" bash -c "[[ \"\$1\" == *'Open in GTK3 — Panero,io.github.norbcraft.panero,FOCUS'* ]]" _ "$(gs_windows)"
[ $TIED = 1 ] && check "… and stays above the program's window" has "FOCUS,,child of Program GTK3"
gs_eval "$(_gs_find 'Program GTK3').activate(global.get_current_time()); true" >/dev/null; sleep 0.6
[ $TIED = 1 ] && check "… also after a click on the program's window" bash -c \
  "[[ \$1 == *'Open in GTK3'* ]]" _ "$(gs_eval "global.display.sort_windows_by_stacking(global.get_window_actors().map(a => a.meta_window)).pop().get_title()")"
gs_eval "$(_gs_find 'Open in GTK3').activate(global.get_current_time()); true" >/dev/null; sleep 0.4
gs_key Control_L+l; gs_type "$DOCS/a.txt"; gs_key Return
check "… the program gets the file" wait_for "$GS/gtk3.txt" "ANSWER $DOCS/a.txt"
kill "$P3"
python3 -I "$GS/gtk4.py" > "$GS/gtk4.txt" 2>&1 & P4=$!
check "GTK 4: Panero's Save dialog opens" gs_wait_window "Save in GTK4" 12
sleep 1; gs_shot "$SHOTS/a2-gtk4-save.png"
[ $TIED = 1 ] && check "… above the program's window, with the keyboard" has "FOCUS,,child of Program GTK4"
gs_key Control_L+a; gs_type "$DOCS/Sub/kept.txt"; gs_key Return
check "… the program gets the name" wait_for "$GS/gtk4.txt" "ANSWER $DOCS/Sub/kept.txt"
kill "$P4"; sleep 0.5
python3 -I "$GS/gtk4.py" > "$GS/gtk4b.txt" 2>&1 & P4=$!
gs_wait_window "Save in GTK4" 12; sleep 0.8; kill "$P4"; sleep 1.5
check "the program ends: its dialog closes too" bash -c "[[ \"\$1\" != *'Save in GTK4'* ]]" _ "$(gs_windows)"

# ======================================================================= B: started by the bus
python3 -I "$GS/gtk3.py" > /dev/null 2>&1 & P3=$! # a window that has the focus
gs_wait_window "Program GTK3"; sleep 2; gs_key Escape
"$STAGE/usr/bin/panero" --background > "$GS/background.log" 2>&1 &
check "Panero in the background: its window is there" gs_wait_window "— Panero" 15
sleep 2; gs_shot "$SHOTS/b1-background.png"
check "… minimised, and the program keeps the keyboard" bash -c "[[ \"\$1\" == *'Panero,'*',,minimized'* && \"\$1\" == *'GTK3,'*',FOCUS'* ]]" _ "$(gs_windows)"
check "… and it is on the bus for the dialogs" bash -c \
  "gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus --method org.freedesktop.DBus.NameHasOwner io.github.norbcraft.panero.Cloud | grep -q true"
echo "      windows: $(gs_windows)"
kill "$P3" 2>/dev/null
cp "$PLOG" "$GS/background.log" "$SHOTS/" 2>/dev/null
echo "wayland-portal: $PASS passed, $FAIL failed (pictures: $SHOTS)"
[ "$FAIL" -eq 0 ]
