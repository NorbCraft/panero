#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Copy Share Link (FM-9) in a private Xvfb session with a temporary HOME and
# keyring. The drive is a stand-in (an rclone alias of a temporary folder,
# as in gui-cloud-test.sh), treated as a service with expiring links
# (PANERO_SHARE_LINK_TEST=alias). rclone's "link" is answered by a wrapper
# with a made-up address; every other rclone command runs the real rclone.
# No real cloud drive and no real link are involved.
#
# "plain": a service without expiring links (Google Drive): it is asked first there too
# (D-070 Q4), and a link with an encoded space is copied as it is (review 2-19).
#
#   dev/scripts/gui-share-link-test.sh [plain]
#
# The wrapper is put where Panero looks first (usr/bin/panero-rclone), in this
# test's own copy of the staged build (hard links), never in the shared one.
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
mkdir -p "$ROOT/build"; COPY="$(mktemp -d "$ROOT/build/share-link-stage.XXXXXX")"
cp -al "$STAGE/." "$COPY" 2>/dev/null || cp -a "$STAGE/." "$COPY"
STAGE="$COPY"; export PATH="$STAGE/usr/bin:$PATH"
LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
WORK="$(mktemp -d /tmp/panero-share-link.XXXXXX)"
export PANERO_DEV_HOME="$WORK/home"
DEVHOME="$PANERO_DEV_HOME"
DATA="$WORK/drive"
MODE=${1:-}
SHOTS="$ROOT/build/share-link${MODE:+-$MODE}-shots"
[ "$MODE" = plain ] && export PANERO_SHARE_LINK_TEST_PLAIN=1
rm -rf "$SHOTS"; mkdir -p "$SHOTS"
PASS=0; FAIL=0
check() { # name, command...
  local name="$1"; shift
  if "$@"; then echo "PASS  $name"; PASS=$((PASS+1))
  else echo "FAIL  $name"; FAIL=$((FAIL+1)); import -window root "$SHOTS/fail-${name//[^A-Za-z0-9]/_}.png" 2>/dev/null; fi
}
shot() { import -window root "$SHOTS/$1.png" 2>/dev/null; }

"$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
kwriteconfig5 --file "$DEVHOME/config/panerorc" --group "Panero Appearance" --key "Show Drive Buttons" false
mkdir -p "$DATA/Photos"
printf 'a report\n' > "$DATA/report.txt"
printf 'x\n' > "$DATA/Photos/p1.txt"
mkdir -p "$DEVHOME/config/panero/cloud"; chmod 700 "$DEVHOME/config/panero/cloud"
printf '[TestDrive]\ntype = alias\nremote = %s\n' "$DATA" > "$DEVHOME/config/panero/cloud/rclone.conf"
chmod 600 "$DEVHOME/config/panero/cloud/rclone.conf"

# the wrapper: "link" gets a made-up address (or a refused expiry), the rest the real rclone
REAL="$STAGE/usr/lib/$(dirname "$LIBDIR")/libexec/panero/rclone"
[ -x "$REAL" ] || REAL="$(ls "$STAGE"/usr/lib/*/libexec/panero/rclone 2>/dev/null | head -1)"
LINKS="$WORK/links.txt"; NOEXPIRE="$WORK/no-expiry"; : > "$LINKS"
WRAPPER="$STAGE/usr/bin/panero-rclone"
rm -f "$WRAPPER"
cat > "$WRAPPER" <<EOF
#!/bin/bash
for a in "\$@"; do
  if [ "\$a" = link ]; then
    printf '%s\n' "\$*" >> "$LINKS"
    if [ -e "$NOEXPIRE" ] && [[ " \$* " == *" --expire "* ]]; then
      echo 'ERROR : report.txt: failed to create link: expiring links need a subscription' >&2; exit 1
    fi
    echo "https://share.example.invalid/s/TEST${MODE:+%20}TOKEN123"; exit 0
  fi
done
exec "$REAL" "\$@"
EOF
chmod +x "$WRAPPER"
last_link() { tail -1 "$LINKS"; }

RUNTIME="$WORK/run"; mkdir -p "$RUNTIME"; chmod 700 "$RUNTIME"
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$RUNTIME" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 \
       PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_SHARE_LINK_TEST=alias
unset WAYLAND_DISPLAY SESSION_MANAGER XDG_CURRENT_DESKTOP DESKTOP_SESSION KDE_FULL_SESSION
MNT="$RUNTIME/panero-cloud/TestDrive"
Xvfb -displayfd 3 -screen 0 1400x900x24 -nolisten tcp 3>"$RUNTIME/display" >/dev/null 2>&1 & XPID=$!
for _ in $(seq 1 20); do [ -s "$RUNTIME/display" ] && break; sleep 0.2; done
[ -s "$RUNTIME/display" ] || { echo "FAIL  Xvfb could not start" >&2; exit 1; }
export DISPLAY=":$(cat "$RUNTIME/display")"
RUNLOG="$WORK/run.log"
PIDFILE="$RUNTIME/panero.pid"
APID=
test_on_exit cleanup
k() { xdotool key --clearmodifiers "$@"; sleep 0.5; }
lastline() { grep "ui: $1" "$RUNLOG" | tail -1; }
count() { grep -c "ui: $1" "$RUNLOG"; }
wait_more() { # pattern before-count [tries]
  for _ in $(seq 1 "${3:-40}"); do [ "$(grep -c -- "$1" "$RUNLOG")" -gt "$2" ] && return 0; sleep 0.25; done; return 1
}
menu_entries() { lastline "menu file" | sed 's/^.*ui: menu file: //' | tr '|' '\n' | grep -v -e '^---$' -e '^Marked:'; }
open_menu() {
  local before; before=$(count "menu file")
  k shift+F10
  wait_more "ui: menu file" "$before" >/dev/null
}
menu_choose() { # entry text
  local index
  open_menu
  index=$(menu_entries | grep -nx "$1" | head -1 | cut -d: -f1)
  [ -n "$index" ] || { k Escape; return 1; }
  for _ in $(seq 1 "$index"); do xdotool key Down; sleep 0.08; done
  k Return
}
focus_drive() { xdotool windowfocus --sync "$win" 2>/dev/null; sleep 0.2; xdotool mousemove $((X+1000)) $((Y+500)) click 1; sleep 0.5; }
stop() {
  [ -n "$APID" ] || return 0
  local p; p=$(cat "$PIDFILE" 2>/dev/null)
  [ -n "$p" ] && kill "$p" 2>/dev/null
  sleep 2
  [ -n "$p" ] && kill -9 "$p" 2>/dev/null
  kill "$APID" 2>/dev/null; sleep 0.5; kill -9 "$APID" 2>/dev/null; wait "$APID" 2>/dev/null
  APID=
}
cleanup() {
  stop
  fusermount3 -u "$MNT" 2>/dev/null
  cp "$RUNLOG" "$ROOT/build/share-link${MODE:+-$MODE}-test.log" 2>/dev/null
  kill "$XPID" 2>/dev/null
  test_remove "$WORK" "$COPY"
}
: > "$RUNLOG"
# a private session bus with a test keyring below the temporary HOME
dbus-run-session -- bash -c '
  printf "%s" "panero-test-keyring" | gnome-keyring-daemon --unlock --components=secrets >/dev/null
  gnome-keyring-daemon --start --components=secrets >/dev/null
  "$1/usr/bin/panero" --left="$2" --right="$2" & p=$!; echo $p > "$3"; wait $p' \
  bash "$STAGE" "$DEVHOME" "$PIDFILE" >>"$RUNLOG" 2>&1 & APID=$!
win=
for _ in $(seq 1 60); do win=$(xdotool search --onlyvisible --class panero 2>/dev/null | head -1); [ -n "$win" ] && break; sleep 0.25; done
check "Panero starts" test -n "$win"
sleep 3
xdotool windowactivate --sync "$win" 2>/dev/null; sleep 0.3
eval "$("$ROOT/dev/scripts/xwin.sh")"

# a local file: no share link
focus_drive
k End
open_menu; entries=$(menu_entries); k Escape
check "a local file's menu has no Copy Share Link" bash -c "! grep -q 'Share Link' <<<'$entries'"

drive_xy() { # the first cloud drive's row in the sidebar (traced), as x,y
  local xy=
  for _ in $(seq 1 40); do
    xy=$(grep 'ui: cloud rows' "$1" 2>/dev/null | tail -1 | grep -o 'rclone:TestDrive=[0-9]*,[0-9]*' | cut -d= -f2)
    [ -n "$xy" ] && break; sleep 0.25
  done
  echo "${xy:-0,0}"
}
# open the drive: the first entry of the sidebar's Cloud section
DRIVE=$(drive_xy "$RUNLOG")
xdotool mousemove "${DRIVE%,*}" "${DRIVE#*,}" click 1
for _ in $(seq 1 40); do mountpoint -q "$MNT" && break; sleep 0.5; done
sleep 2
check "the stand-in drive is mounted" mountpoint -q "$MNT"
shot 01-drive

# rows at the drive's top: Photos, report.txt
focus_drive
k Home; k Down
open_menu; entries=$(menu_entries); shot 02-menu; k Escape
check "a drive file's menu has Copy Share Link… once, after Copy Path" \
  bash -c "e=\$(cat <<'EOT'
$entries
EOT
); [ \$(grep -cx 'Copy Share Link…' <<<\"\$e\") -eq 1 ] && a=\$(grep -nx 'Copy Path' <<<\"\$e\" | cut -d: -f1) && b=\$(grep -nx 'Copy Share Link…' <<<\"\$e\" | cut -d: -f1) && [ \$b -eq \$((a+1)) ]"

if [ "$MODE" = plain ]; then
  before=$(count 'popup tone=question heading="Share “report.txt”"')
  menu_choose 'Copy Share Link…'
  check "plain: it asks first" wait_more 'ui: popup tone=question heading="Share “report.txt”"' "$before"
  sleep 0.4; shot 03-ask-plain
  check "plain: no link is made before the answer" test ! -s "$LINKS"
  k Escape; sleep 1
  check "plain: Esc: no link is made" test ! -s "$LINKS"
  focus_drive; k Home; k Down
  menu_choose 'Copy Share Link…'; sleep 0.8; k Return
  check "plain: Copy Link: the link as the service gave it, with its %20" wait_more "ui: share link copied host=share.example.invalid chars=47 expire=none" 0
  stop
  echo "share link: $PASS passed, $FAIL failed (screenshots: $SHOTS)"
  [ "$FAIL" -eq 0 ]; exit
fi

# without an expiry
before=$(count 'popup tone=question heading="Share “report.txt”"')
menu_choose 'Copy Share Link…'
check "it asks for the expiry first" wait_more 'ui: popup tone=question heading="Share “report.txt”"' "$before"
sleep 0.4; shot 03-ask
before=$(count "share link copied host=share.example.invalid chars=44 expire=none")
k Return
check "Copy Link makes the link and copies it (no expiry)" wait_more "ui: share link copied host=share.example.invalid chars=44 expire=none" "$before"
check "rclone was asked for the file's link" bash -c "last=\$(tail -1 '$LINKS'); [[ \"\$last\" == *' link TestDrive:report.txt'* && \"\$last\" != *'--expire'* ]]"
sleep 0.4; shot 04-notice

# with 7 days: the expiry field has the focus, Down twice
focus_drive
k Home; k Down
before=$(count "share link copied host=share.example.invalid chars=44 expire=7d")
menu_choose 'Copy Share Link…'
sleep 0.8
k Down; k Down; sleep 0.3; shot 05-seven-days
k Return
check "In 7 days: the link expires in 7 days" wait_more "ui: share link copied host=share.example.invalid chars=44 expire=7d" "$before"
check "rclone got --expire 7d" bash -c "tail -1 '$LINKS' | grep -q -- '--expire 7d'"

# a plan without expiring links: offered without one
touch "$NOEXPIRE"
focus_drive
k Home; k Down
before=$(count 'popup tone=question heading="No link with an expiry')
copied=$(count "share link copied host=share.example.invalid chars=44 expire=none")
menu_choose 'Copy Share Link…'
sleep 0.8
k Down; k Return
check "a refused expiry is said, with a link without one offered" wait_more 'ui: popup tone=question heading="No link with an expiry for “report.txt”"' "$before"
sleep 0.4; shot 06-refused
k Return
check "… which is then copied" wait_more "ui: share link copied host=share.example.invalid chars=44 expire=none" "$copied"

# a folder of the drive
focus_drive
k Home
open_menu; entries=$(menu_entries); k Escape
check "a drive folder's menu has Copy Share Link… too" bash -c "grep -qx 'Copy Share Link…' <<<'$entries'"
check "the link itself is never traced" bash -c "! grep -q TESTTOKEN '$RUNLOG'"

stop
echo "share link: $PASS passed, $FAIL failed (screenshots: $SHOTS)"
[ "$FAIL" -eq 0 ]
