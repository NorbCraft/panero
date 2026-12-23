#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Window test of Panero as the only file manager (the owner's idea on 0.12.0~dev.1:
# "theoretically able to remove Files"), on Wayland in a private GNOME Shell
# (lib/gnome-session.sh). bubblewrap hides Files (nautilus) and puts the staged Panero in
# the places of an installed one, for the processes of this test only.
#
#   What the desktop and other programs ask a file manager for: open a folder, "Show in
#   folder" with Panero closed, right after it closed and while it runs, Properties, the
#   Trash, the network, "Other Locations", and a sandboxed program's "Show in folder"
#   through the desktop portal. Files must not be started by any of it.
#
# Needs gnome-shell with --headless, bubblewrap, gio and Python's GIO; skips without them.
#
#   dev/scripts/gui-without-files-test.sh
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}/usr"
source "$ROOT/dev/scripts/lib/gnome-session.sh"
if [ -z "${PANERO_WITHOUT_FILES:-}" ]; then
  if ! gs_available || ! command -v bwrap >/dev/null || ! bwrap --dev-bind / / true 2>/dev/null; then
    echo "SKIP  needs gnome-shell with --headless and bubblewrap"; exit 0
  fi
  LIB=$(cd "$STAGE/lib" && ls -d */panero | head -1); LIB=lib/${LIB%/panero}
  binds=()
  for f in /usr/bin/nautilus /usr/share/applications/org.gnome.Nautilus.desktop /usr/share/dbus-1/services/org.gnome.Nautilus.service \
           /usr/share/dbus-1/services/org.freedesktop.FileManager1.service; do
    [ -e "$f" ] && binds+=(--ro-bind /dev/null "$f")
  done
  # an installed Panero is needed for its places (/usr/bin/panero …)
  for f in bin/panero "$LIB/panero" "$LIB/libexec/panero" share/panero; do
    [ -e "/usr/$f" ] || { echo "SKIP  needs an installed Panero (its files are replaced for this test only)"; exit 0; }
    binds+=(--ro-bind "$STAGE/$f" "/usr/$f")
  done
  # without the mark of this shell: "exec" drops its cleanup, the one inside needs its own
  exec env -u PANERO_TEST_RUN PANERO_WITHOUT_FILES=1 bwrap --dev-bind / / "${binds[@]}" bash "${BASH_SOURCE[0]}"
fi

SHOTS="$ROOT/build/without-files-shots"
PASS=0; FAIL=0
check() { local what="$1"; shift; if "$@"; then echo "PASS  $what"; PASS=$((PASS + 1)); else echo "FAIL  $what"; FAIL=$((FAIL + 1)); fi; }
GS=$(mktemp -d /tmp/panero-wo.XXXXXX) # a short folder: the session's sockets live in it
rm -rf "$SHOTS"; mkdir -p "$SHOTS"
finish() { gs_stop; rm -rf "$GS"; }
test_on_exit finish
export GS_DESKTOP=zorin:GNOME
DIRS="$STAGE/share:/usr/local/share:/usr/share"
gs_start "$GS" "$DIRS" || { echo "FAIL  the private GNOME Shell does not start"; tail -20 "$GS/shell.log"; exit 1; }
gs_client
export HOME="$GS/home" XDG_CONFIG_HOME="$GS/home/.config" XDG_DATA_HOME="$GS/home/.local/share" XDG_CACHE_HOME="$GS/home/.cache" XDG_DATA_DIRS="$DIRS"
export PANERO_UI_TRACE=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_NO_WHATS_NEW=1 LANG=en_US.UTF-8
D="$HOME/Documents"; mkdir -p "$D" "$XDG_CONFIG_HOME"
printf 'a\n' > "$D/a.txt"; printf 'b\n' > "$D/b.txt"; printf 't\n' > "$D/thrown away.txt"
# Settings › Desktop Integration › default file manager, as it leaves the files
printf '[Default Applications]\ninode/directory=io.github.norbcraft.panero.desktop\n' > "$XDG_CONFIG_HOME/mimeapps.list"
printf '[Panero Integration]\nDefault File Manager=true\n' > "$XDG_CONFIG_HOME/panerorc"
dbus-update-activation-environment WAYLAND_DISPLAY XDG_CURRENT_DESKTOP XDG_SESSION_TYPE XDG_RUNTIME_DIR HOME XDG_CONFIG_HOME XDG_DATA_HOME \
  XDG_CACHE_HOME XDG_DATA_DIRS PANERO_UI_TRACE PANERO_NO_FIRST_START_ASSISTANT PANERO_NO_WHATS_NEW LANG

ours() { # program name: its processes in this session
  local p
  for p in $(pgrep -x "$1"); do tr '\0' '\n' 2>/dev/null < "/proc/$p/environ" | grep -qx "XDG_RUNTIME_DIR=$GS/run" && echo "$p"; done
} 2>/dev/null
quit_panero() { local p i; for p in $(ours panero); do kill "$p"; for ((i = 0; i < 40; i++)); do kill -0 "$p" 2>/dev/null || break; sleep 0.1; done; done; }
titled() { local i; for ((i = 0; i < 32; i++)); do [[ "$(gs_windows)" == *"$1"* ]] && return 0; sleep 0.25; done; echo "      windows: $(gs_windows)"; return 1; }
logged() { local i; for ((i = 0; i < 24; i++)); do grep -q -- "$1" "$GS/shell.log" "$GS/first.log" 2>/dev/null && return 0; sleep 0.25; done; return 1; }
ask() { # method file: org.freedesktop.FileManager1, as browsers and mail programs do
  gdbus call --session --timeout 20 --dest org.freedesktop.FileManager1 --object-path /org/freedesktop/FileManager1 \
    --method "org.freedesktop.FileManager1.$1" "['file://$2']" "" > "$GS/ask.txt" 2>&1 || { cat "$GS/ask.txt"; return 1; }
}

/usr/bin/panero > "$GS/first.log" 2>&1 &
check "Panero, the switch on: the bus starts it for \"Show in folder\"" bash -c "for i in \$(seq 40); do [ -s '$XDG_DATA_HOME/dbus-1/services/org.freedesktop.FileManager1.service' ] && exit 0; sleep 0.25; done; exit 1"
titled "Panero"; sleep 1; quit_panero
timeout 10 gio open "$D" >> "$GS/gio.log" 2>&1
check "a folder opened by the desktop: Panero shows it" titled "Documents — Panero"
quit_panero
check "\"Show in folder\" with Panero closed is answered" ask ShowItems "$D/b.txt"
check "… its window shows the folder" titled "Documents — Panero"
check "… with the file under the cursor" logged "ui: filemanager1 current=b.txt"
gs_shot "$SHOTS/1-show-in-folder.png"
P=$(ours panero | head -1); kill "$P" # and at once, while it closes
check "\"Show in folder\" in the moment Panero closes" ask ShowItems "$D/a.txt"
check "… a new Panero shows the folder" titled "Documents — Panero"
check "Properties from another program" ask ShowItemProperties "$D/a.txt"
check "… opens" titled "Properties for a.txt"
gs_key Escape
gio trash "$D/thrown away.txt"
timeout 10 gio open trash:/// >> "$GS/gio.log" 2>&1
check "the Trash" titled "Trash — Panero"
sleep 0.7; gs_shot "$SHOTS/2-trash.png"
timeout 10 gio open computer:/// >> "$GS/gio.log" 2>&1
check "Other Locations: the computer's root" logged "ui: filemanager1 folder=/ tab"
timeout 10 gio open network:/// >> "$GS/gio.log" 2>&1
check "the network" logged "ui: filemanager1 folder=smb:/ tab"
sleep 0.7; gs_shot "$SHOTS/3-network.png"
python3 -I - "$D/a.txt" > "$GS/portal.txt" 2>&1 <<'PY'
import gi, os, sys, time
gi.require_version('Gio', '2.0')
from gi.repository import Gio, GLib
bus = Gio.bus_get_sync(Gio.BusType.SESSION)
files = Gio.UnixFDList.new()
index = files.append(os.open(sys.argv[1], os.O_RDONLY))
bus.call_with_unix_fd_list_sync('org.freedesktop.portal.Desktop', '/org/freedesktop/portal/desktop', 'org.freedesktop.portal.OpenURI', 'OpenDirectory',
                                GLib.Variant('(sha{sv})', ('', index, {})), None, 0, 8000, files, None)
time.sleep(2)
PY
check "a sandboxed program's \"Show in folder\" (the portal)" titled "Documents — Panero"
check "Files was never started" test -z "$(ours nautilus)"
cp "$GS/shell.log" "$SHOTS/shell.log"
echo "without-files: $PASS passed, $FAIL failed (pictures: $SHOTS)"
[ "$FAIL" -eq 0 ]
