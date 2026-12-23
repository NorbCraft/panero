#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Drag & drop from Panero into a sandboxed application (D-048, dev.4 owner test:
# files did not arrive in the Flatpak Thunderbird and Firefox). The Flatpak Firefox
# (installed system-wide) runs under Xvfb with a temporary HOME, a new profile, no
# network and a private D-Bus session with its own document portal; the real
# desktop, its portal and the user's Firefox profile are never touched.
#
# A test page in the sandbox's Downloads folder reports in its window title what
# a drop brought: the files the page can read (name, size, first line) and the
# data types offered. Files from a folder the sandbox cannot see (/tmp) can only
# arrive through the document portal.
#
#   dev/scripts/gui-dnd-flatpak-test.sh [app-id]   (default org.mozilla.firefox;
#   after a staged build: DESTDIR=build/stage ninja -C build install)
set -uo pipefail
source "$(dirname "$0")/lib/test-env.sh"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
APP="${1:-org.mozilla.firefox}"
flatpak info "$APP" >/dev/null 2>&1 || { echo "SKIP: the Flatpak $APP is not installed"; exit 0; }
export PANERO_DEV_HOME="$ROOT/build/dev-dnd"
"$ROOT/dev/scripts/dev-seed-config.sh" >/dev/null
DEVHOME="$PANERO_DEV_HOME"
# the row that is dragged has a fixed place: no drive row, which grows by a line while another
# test has a cloud drive mounted
kwriteconfig5 --file "$DEVHOME/config/panerorc" --group "Panero Appearance" --key "Show Drive Buttons" false
SHOTS="$ROOT/build/dnd-shots"
LOG="$ROOT/build/dnd-test.log"
STAGE="${PANERO_TEST_STAGE:-$ROOT/build/stage}"
OPS="$(mktemp -d /tmp/panero-dnd-XXXXXX)"
rm -rf "$SHOTS"; mkdir -p "$SHOTS" "$OPS/L" "$OPS/R"
printf 'hello from panero\n' > "$OPS/L/hello.txt"
: > "$LOG"
PASS=0; FAIL=0
check() { local name="$1"; shift
  if "$@"; then echo "PASS  $name" | tee -a "$LOG"; PASS=$((PASS+1)); else echo "FAIL  $name" | tee -a "$LOG"; FAIL=$((FAIL+1)); fi; }
shot() { import -window root "$SHOTS/$1.png" 2>/dev/null; }

LIBDIR=$(cd "$STAGE/usr/lib" && ls -d */panero | head -1)
export HOME="$DEVHOME" XDG_CONFIG_HOME="$DEVHOME/config" XDG_DATA_HOME="$DEVHOME/data" XDG_CACHE_HOME="$DEVHOME/cache" \
       XDG_RUNTIME_DIR="$DEVHOME/Downloads/run" XDG_DATA_DIRS="$STAGE/usr/share:/usr/local/share:/usr/share" \
       PANERO_PLUGIN_DIR="$STAGE/usr/lib/$LIBDIR/plugins" QT_QPA_PLATFORM=xcb GIO_USE_VFS=local GIO_USE_VOLUME_MONITOR=unix GVFS_DISABLE_FUSE=1 PANERO_UI_TRACE=1 \
       PANERO_NO_WHATS_NEW=1 MOZ_ENABLE_WAYLAND=0 XDG_SESSION_TYPE=x11
rm -rf "$XDG_RUNTIME_DIR"; mkdir -p "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"; unset WAYLAND_DISPLAY
RUNLOG="$DEVHOME/dnd-run.log"; : > "$RUNLOG"

# the page: what a drop brought, in the window title. It lives in Downloads, which the
# sandbox may read (Flatpak finds that folder through user-dirs.dirs)
mkdir -p "$HOME/Downloads"
printf 'XDG_DOWNLOAD_DIR="$HOME/Downloads"\n' > "$XDG_CONFIG_HOME/user-dirs.dirs"
cat > "$HOME/Downloads/drop.html" <<'HTML'
<!DOCTYPE html><html><head><meta charset="utf-8"><title>READY</title></head>
<body style="margin:0;height:100vh;background:#dde;font:20px sans-serif">
<p id="out">drop here</p>
<script>
document.addEventListener('dragover', e => { e.preventDefault(); e.dataTransfer.dropEffect = 'copy'; document.title = 'OVER'; });
document.addEventListener('drop', e => {
  e.preventDefault();
  const types = Array.from(e.dataTransfer.types).join(',');
  const files = Array.from(e.dataTransfer.files);
  if (!files.length) { document.title = 'DROP:nofiles:' + types; out.textContent = document.title; return; }
  Promise.all(files.map(f => f.text().then(t => f.name + '=' + f.size + '=' + t.split('\n')[0],
                                           err => f.name + '=' + f.size + '=ERROR ' + err)))
    .then(parts => { document.title = 'DROP:' + parts.join('|') + ':' + types; out.textContent = document.title; });
});
</script></body></html>
HTML

Xvfb -displayfd 3 -screen 0 1800x1000x24 -nolisten tcp 3>"$DEVHOME/display" >/dev/null 2>&1 & XPID=$!
for i in $(seq 1 20); do [ -s "$DEVHOME/display" ] && break; sleep 0.3; done
export DISPLAY=":$(cat "$DEVHOME/display")"
dbus-run-session -- bash -c 'echo "$DBUS_SESSION_BUS_ADDRESS" > "$0/bus"; exec sleep 900' "$DEVHOME" >>"$RUNLOG" 2>&1 & BUSPID=$!
for i in $(seq 1 20); do [ -s "$DEVHOME/bus" ] && break; sleep 0.2; done
export DBUS_SESSION_BUS_ADDRESS="$(cat "$DEVHOME/bus")"
mkdir -p "$DEVHOME/system-bus"; test_system_bus "$DEVHOME/system-bus" # Flatpak does not start without one
descendants() { local p; for p in $(pgrep -P "$1"); do descendants "$p"; echo "$p"; done; }

# the sandboxed application: a new profile in its own data folder, no network. The
# portal answers with paths in its own mount ($XDG_RUNTIME_DIR/doc); on a desktop the
# sandbox has that folder at the same place (/run/user/<uid>/doc). Here the runtime
# folder is in Downloads, which the sandbox sees at the same path (its /tmp is its
# own, and Flatpak refuses a runtime folder inside the application's data folder).
PROFILE="$HOME/.var/app/$APP/panero-test-profile"
mkdir -p "$PROFILE"
cat > "$PROFILE/user.js" <<'PREFS'
user_pref("browser.shell.checkDefaultBrowser", false);
user_pref("browser.aboutwelcome.enabled", false);
user_pref("browser.startup.homepage_override.mstone", "ignore");
user_pref("datareporting.policy.dataSubmissionEnabled", false);
user_pref("toolkit.telemetry.reportingpolicy.firstRun", false);
user_pref("browser.tabs.warnOnClose", false);
user_pref("mail.shell.checkDefaultClient", false);
user_pref("browser.preonboarding.enabled", false);
user_pref("termsofuse.bypassNotification", true);
user_pref("termsofuse.acceptedVersion", 999);
user_pref("termsofuse.acceptedDate", "1700000000000");
user_pref("datareporting.policy.dataSubmissionPolicyBypassNotification", true);
PREFS
flatpak run --unshare=network ${PANERO_DND_APP_LOG:+--env=MOZ_LOG=WidgetDrag:5} "$APP" --new-instance --no-remote --profile "$PROFILE" "file://$HOME/Downloads/drop.html" \
  >"$DEVHOME/app.log" 2>&1 & FPID=$!
WIN=
for i in $(seq 1 90); do WIN=$(xdotool search --onlyvisible --name 'READY' 2>/dev/null | head -1); [ -n "$WIN" ] && break; sleep 0.5; done
[ -z "$WIN" ] && { echo "windows: $(xdotool search --onlyvisible --name . getwindowname %@ 2>/dev/null | tr '\n' '|')" | tee -a "$LOG"; shot 00-no-page; }
check "the sandboxed application shows the drop page" test -n "$WIN"
[ -n "$WIN" ] && { xdotool windowmove "$WIN" 1000 0 windowsize "$WIN" 800 1000; sleep 1; }

"$STAGE/usr/bin/panero" --left="$OPS/L" --right="$OPS/R" >>"$RUNLOG" 2>&1 & APID=$!
PWIN=
for i in $(seq 1 40); do PWIN=$(xdotool search --onlyvisible --pid "$APID" 2>/dev/null | head -1); [ -n "$PWIN" ] && break; sleep 0.5; done
for i in $(seq 1 60); do grep -q "ui: panel left shows .*/L ok=1" "$RUNLOG" && break; sleep 0.5; done # the folder is shown
sleep 2
xdotool windowmove "$PWIN" 0 0 windowsize "$PWIN" 1000 1000; sleep 2
shot 01-ready

# drag hello.txt (the row below "..") onto the page
eval "$(xdotool getwindowgeometry --shell "$PWIN")"
SX=$((X + 400)); SY=$((Y + 161))
xdotool mousemove "$SX" "$SY" click 1; sleep 0.5
xdotool mousemove "$SX" "$SY" mousedown 1; sleep 0.3
for step in $(seq 1 25); do xdotool mousemove $((SX + step * 24)) $((SY + step * 8)); sleep 0.04; done
# hold the file over the page until the page has seen it, as a person does
over=
for i in $(seq 1 30); do
  xdotool mousemove $((1400 + i % 2 * 5)) $((500 + i % 2 * 5)); sleep 0.4
  [[ $(xdotool getwindowname "$WIN" 2>/dev/null) == OVER* ]] && { over=1; break; }
done
[ -n "$over" ] || echo "      the page never saw the file above it (the drag did not start, or did not get there)" | tee -a "$LOG"
sleep 0.4
shot 02-over-page
xdotool mouseup 1
TITLE=
for i in $(seq 1 30); do TITLE=$(xdotool getwindowname "$WIN" 2>/dev/null); [[ $TITLE == DROP:* ]] && break; sleep 0.5; done
echo "page title: $TITLE" | tee -a "$LOG"
shot 03-dropped
check "the drop reached the page" bash -c "[[ '$TITLE' == DROP:* ]]"
check "the page received the file and can read it" bash -c "[[ '$TITLE' == *'hello.txt=18=hello from panero'* ]]"

# stop what this test started (by PID)
kill "$APID" 2>/dev/null
kill $(descendants "$FPID") "$FPID" 2>/dev/null; sleep 2; kill -9 $(descendants "$FPID") "$FPID" "$APID" 2>/dev/null
kill $(descendants "$BUSPID") "$BUSPID" 2>/dev/null; sleep 1; kill -9 $(descendants "$BUSPID") "$BUSPID" 2>/dev/null
mountpoint -q "$XDG_RUNTIME_DIR/doc" && fusermount3 -u "$XDG_RUNTIME_DIR/doc"
kill "$XPID" 2>/dev/null
rm -rf "$OPS" "$XDG_RUNTIME_DIR" 2>/dev/null
echo "RESULT: $PASS passed, $FAIL failed (log $LOG, run log $RUNLOG, app log $DEVHOME/app.log, screenshots $SHOTS)" | tee -a "$LOG"
[[ $FAIL == 0 ]]
