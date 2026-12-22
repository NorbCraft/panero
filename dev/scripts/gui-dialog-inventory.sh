#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# FM-11 inventory (D-057 FM11, TOOLS-SPEC §5.6): opens every dialog Panero still
# shows in Krusader's or KDE's style, in the real build, and saves a picture of
# each window in light and dark. Not a pass/fail test: it lists which dialogs
# opened (inventory.txt) for the design page.
#
#   dev/scripts/gui-dialog-inventory.sh [light|dark|both]   (default both)
#   ONLY='08|29' dev/scripts/gui-dialog-inventory.sh        (only those pictures)
#
# Xvfb, a throwaway HOME (build/dialog-inventory/home-<theme>), the staged build
# (build/stage). Dialogs are opened through KXmlGui's D-Bus activateAction, so
# actions without a shortcut are reached too. Pictures: build/dialog-inventory/.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/build/dialog-inventory"
STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
THEMES="${1:-both}"; [ "$THEMES" = both ] && THEMES="light dark"

if [ "${1:-}" = --driver ]; then
  # ---------- runs inside dbus-run-session ----------
  theme="$2"; S="$HOME/Sample"; SHOTS="$OUT/$theme"; LIST="$OUT/inventory-$theme.txt"
  [ -z "${ONLY:-}" ] && rm -rf "$SHOTS"
  mkdir -p "$SHOTS"; LIST="$LIST${ONLY:+.part}"; : > "$LIST"
  start() {
    "$STAGE/usr/bin/panero" --left="$S" --right="$S/Target" >>"$HOME/run.log" 2>&1 & APID=$!
    MAIN=""   # the main window: the largest visible window
    for _ in $(seq 1 60); do
      best=0
      for w in $(xdotool search --onlyvisible --class panero 2>/dev/null); do
        eval "$(xdotool getwindowgeometry --shell "$w" | sed 's/^/W_/')"
        [ $((W_WIDTH*W_HEIGHT)) -gt $best ] && { best=$((W_WIDTH*W_HEIGHT)); MAIN=$w; }
      done
      [ $best -gt 400000 ] && break; sleep 0.25
    done
    sleep 1.5
    eval "$(xdotool getwindowgeometry --shell "$MAIN" | sed 's/^/M_/')"
  }
  stop() { kill "$APID" 2>/dev/null; wait "$APID" 2>/dev/null; sleep 0.3; }
  act() { gdbus call --session --dest io.github.norbcraft.panero --object-path /panero/MainWindow_1 \
            --method org.kde.KMainWindow.activateAction "$1" >/dev/null 2>&1 & sleep "${2:-2}"; }
  # visible top-level windows larger than a tooltip
  windows() { local w
    for w in $( (xdotool search --onlyvisible --class panero; xdotool search --onlyvisible --name '.') 2>/dev/null | sort -nu); do
      eval "$(xdotool getwindowgeometry --shell "$w" 2>/dev/null | sed 's/^/G_/')"
      [ "${G_WIDTH:-0}" -ge 160 ] && [ "${G_HEIGHT:-0}" -ge 80 ] && echo "$w"
    done; }
  # the left panel: rows are 24 px from ".." (sorted: .., Holiday, Target, big, big.bin.000,
  # big.bin.001, docs, locked, notes, report, secret)
  row() { xdotool mousemove $((M_X+440)) $((M_Y+168+24*$1)) click 1; sleep 0.5; }
  ROW_HOLIDAY=1; ROW_BIG=3; ROW_PART=4; ROW_DOCS=6; ROW_LOCKED=7; ROW_NOTES=8; ROW_SECRET=10
  # picture every window except the main window
  grab() { local name="$1" what="$2" i=0 w found="" title
    for w in $(windows); do
      [ "$w" = "$MAIN" ] && continue
      i=$((i+1)); found=1; title=$(xdotool getwindowname "$w")
      xdotool windowraise "$w" 2>/dev/null; sleep 0.4   # no window manager: windows overlap at 0,0
      timeout 5 import -window "$w" "$SHOTS/$name${i/#1/}.png" 2>/dev/null
      printf '%s\t%s\t%s\n' "$name${i/#1/}" "$what" "$title" >> "$LIST"
    done
    [ -z "$found" ] && printf '%s\t%s\t(nothing opened)\n' "$name" "$what" >> "$LIST"
  }
  # one dialog: a fresh Panero, the cursor on a row, the action, optional keys, the pictures
  one() { local name="$1" what="$2" r="$3" a="$4" wait="${5:-2.5}" keys="${6:-}" k
    [ -n "${ONLY:-}" ] && ! [[ "$name" =~ $ONLY ]] && return
    start; xdotool windowfocus "$MAIN" 2>/dev/null; [ "$r" != - ] && row "$r"
    act "$a" "$wait"
    for k in $keys; do
      case "$k" in
        click:*) local xy="${k#click:}" d; d=$(windows | grep -vx "$MAIN" | tail -1)
                 xdotool mousemove --window "$d" "${xy%,*}" "${xy#*,}" click 1 ;;
        *) xdotool key "$k" ;;
      esac; sleep 1.5
    done
    [ -n "$keys" ] && sleep 3
    grab "$name" "$what"; stop; }

  [ -z "${ONLY:-}" ] && { start; timeout 5 import -window "$MAIN" "$SHOTS/00-main.png"; stop; }
  one 01-new-folder   "New Folder (F7)"                      $ROW_NOTES  F7_Mkdir
  one 02-new-file     "New Text File (Shift+F4)"             $ROW_NOTES  edit_new_file
  one 03-new-symlink  "New Symlink"                          $ROW_NOTES  "new symlink"
  one 04-redirect     "Redirect Link (on a file that is not a link)" $ROW_NOTES "redirect link"
  one 05-pack         "Compress (Pack)"                      $ROW_NOTES  pack
  one 06-unpack       "Extract (Unpack)"                     $ROW_DOCS   unpack
  one 07-properties   "Properties (Alt+Return)"              $ROW_NOTES  properties
  # Change Attributes = the Permissions page of Properties
  one 08-attributes   "Change Attributes (Properties, Permissions page)" $ROW_NOTES properties 2.5 "click:185,36"
  one 09-split        "Split File (right-click)"             $ROW_BIG    split
  one 10-combine      "Combine Files"                        $ROW_PART   combine
  one 11-checksum     "Create Checksum"                      $ROW_NOTES  "create checksum" 3
  one 12-verify       "Verify Checksum"                      $ROW_NOTES  "match checksum" 3
  one 13-calculate    "Calculate Folder Sizes"               $ROW_HOLIDAY calculate 1
  one 14-mark-group   "Mark Group (+)"                       $ROW_NOTES  "select group"
  one 15-unmark-group "Unmark Group (-)"                     $ROW_NOTES  "unselect group"
  one 16-pin          "Pin Current Folder (Ctrl+D)"          -           "add bookmark"
  one 17-frequent     "Frequent Folders"                     -           Popular_Urls
  one 18-search       "Search (Ctrl+S)"                      -           find 3
  one 19-locate       "Locate (Ctrl+Shift+L)"                -           locate
  one 20-sync         "Synchronize Folders (Ctrl+Y)"         -           "sync dirs" 3
  # 21: Disk Usage is no window now: What Takes Space over the other panel (FM-6)
  one 23-useractions  "Manage User Actions"                  -           "manage useractions" 3
  one 24-mountman     "Mount Manager"                        -           mountman 3
  one 25-connect      "Connect to Server (Panero's, reference)" -        "ftp new connection"
  one 26-copy         "Copy (F5, Panero's, reference)"       $ROW_NOTES  F5_Copy
  # KIO's "file exists": copy notes.txt to Target, which has an older notes.txt
  one 27-file-exists  "KIO: file exists (copy onto an existing file)" $ROW_NOTES F5_Copy 2 Return
  # KIO's error with Skip: a file that cannot be read
  one 28-cannot-read  "KIO: cannot read (Skip / Cancel)"     $ROW_LOCKED F5_Copy 2 Return
  # archive password: an encrypted ZIP
  one 29-password     "Archive password (Extract an encrypted ZIP)" $ROW_SECRET unpack 2 Return
  one 30-delete       "Move to Trash (F8, Panero's, reference)" $ROW_NOTES F8_Delete
  one 31-delete-perm  "Delete Permanently (Panero's, reference)" $ROW_NOTES "alternative delete"
  # the bigger windows (D-065: Panero's window style)
  one 32-multirename  "Multi-Rename (Shift+F2)"              $ROW_NOTES  multirename 3
  one 33-settings     "Settings"                             -           konfigurator 3
  one 34-whatsnew     "What's New"                           -           "panero whats new"
  one 35-report       "Report a Problem"                     -           "panero report problem"
  one 36-export       "Export Settings"                      -           "panero export settings"
  one 37-import       "Import Krusader's Settings"           -           "panero import krusader settings"
  one 38-first-start  "First-Start Assistant"                -           "panero first start"
  one 39-shortcuts    "Keyboard Shortcuts"                   -           options_configure_keybinding 3
  one 40-toolbars     "Configure Toolbars"                   -           options_configure_toolbars 3
  one 41-colors       "Colours of the view"                  -           "panero view colors"

  kill "$APID" 2>/dev/null; wait "$APID" 2>/dev/null
  exit 0
fi

# ---------- outer part: one throwaway home and Xvfb per theme ----------
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
mkdir -p "$OUT"
for theme in $THEMES; do
  H="$OUT/home-$theme"
  PANERO_DEV_HOME="$H" "$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
  printf '\n[Panero Appearance]\nTheme=%s\n' "$([ "$theme" = dark ] && echo 2 || echo 1)" >> "$H/config/panerorc"
  S="$H/Sample"; mkdir -p "$S/Holiday" "$S/Target"
  head -c 2500000 /dev/urandom > "$S/big.bin"
  (cd "$S" && split -b 1M -d -a 3 big.bin big.bin. && rm big.bin.002)
  printf 'Shopping list\n- bread\n- milk\n' > "$S/notes.txt"; printf 'Report\n' > "$S/report.txt"
  echo older > "$S/Target/notes.txt"; echo secret > "$S/locked.txt"; chmod 000 "$S/locked.txt"
  (cd "$S" && zip -q docs.zip notes.txt report.txt && zip -q -P panero secret.zip report.txt)
  cp "$ROOT/dev/mockups/"*.png "$S/Holiday/" 2>/dev/null || true
  DISP=":$((70 + RANDOM % 9))"
  Xvfb "$DISP" -screen 0 1600x1000x24 -nolisten tcp >/dev/null 2>&1 & XPID=$!
  sleep 1
  env HOME="$H" XDG_CONFIG_HOME="$H/config" XDG_DATA_HOME="$H/data" XDG_CACHE_HOME="$H/cache" \
      XDG_RUNTIME_DIR="$H/runtime" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
      PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 \
      DISPLAY="$DISP" OUT="$OUT" STAGE="$STAGE" ONLY="${ONLY:-}" WAYLAND_DISPLAY= LANG=en_US.UTF-8 LC_ALL=en_US.UTF-8 LANGUAGE=en \
      bash -c 'mkdir -p "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"; exec dbus-run-session -- "$0" --driver "$1"' \
      "$0" "$theme" >"$OUT/driver-$theme.log" 2>&1
  kill "$XPID" 2>/dev/null
  chmod 600 "$S/locked.txt" 2>/dev/null
  echo "== $theme"; cat "$OUT/inventory-$theme.txt${ONLY:+.part}"
done
