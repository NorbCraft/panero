# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# What every window test needs before it starts anything (review 9-5, 9-12). Source it
# as the first command of a dev/scripts/gui-*-test.sh; window-suite.sh refuses a test
# that does not (lib/tool-window-test.sh does it for the tests that use that helper):
#
#   source "$(dirname "$0")/lib/test-env.sh"
#
# - The test cannot reach the computer it runs on: no system bus (no password question,
#   no real disk, no login manager), no session manager, not the desktop's display.
# - "panero" is the test build ($PANERO_TEST_STAGE, else build/stage), never the
#   installed one.
# - Whatever the test starts carries PANERO_TEST_RUN in its environment. When the test
#   ends, also early, with an error or at the suite's time limit, exactly those
#   processes are stopped and what they mounted is unmounted.
#
#   test_system_bus DIR        a system bus of the test's own, without any service (GNOME
#                              Shell does not start without a system bus)
#   test_on_exit 'commands'    the test's own clean-up (in place of `trap … EXIT`), run
#                              after its processes are stopped
#   test_remove DIR...         rm -rf that never goes into a mounted drive
#   check NAME COMMAND...      prints PASS or FAIL and counts it in $PASS and $FAIL; the test
#                              ends with [ "$FAIL" = 0 ]. CHECK_LOG=FILE keeps the lines, too;
#                              a failure leaves a picture in $SHOTS when that folder is there.
#                              (tw_check of lib/tool-window-test.sh follows the same rule:)
#
# A check that something did NOT happen passes also when nothing happened at all (review
# 9-6). Let it follow a check that the test got that far, and begin its name with "… " (or
# "case: … "): such a check belongs to the one before it and fails when that one failed.

export DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent/panero-test
unset SESSION_MANAGER DESKTOP_STARTUP_ID XDG_ACTIVATION_TOKEN DISPLAY WAYLAND_DISPLAY WAYLAND_SOCKET
_test_scripts="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export PATH="${PANERO_TEST_STAGE:-$(dirname "$(dirname "$_test_scripts")")/build/stage}/usr/bin:$PATH"
source "$_test_scripts/lib/mounts.sh"

test_remove() { # folders
  local d
  for d in "$@"; do
    [ -e "$d" ] || continue
    unmount_below "$d" || { echo "NOTE  $d is kept: something is still mounted in it" >&2; continue; }
    rm -rf --one-file-system "$d" 2>/dev/null || { sleep 1; rm -rf --one-file-system "$d"; } # Xvfb may still write its shader cache
  done
}

test_system_bus() { # a short folder (the bus's socket lives in it)
  cat > "$1/system-bus.conf" <<CONF
<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig>
  <listen>unix:path=$1/system-bus</listen>
  <policy context="default"><allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/></policy>
</busconfig>
CONF
  dbus-daemon --config-file="$1/system-bus.conf" --fork
  export DBUS_SYSTEM_BUS_ADDRESS="unix:path=$1/system-bus"
}

_test_pids() { # the processes this test started (by their environment), never the test itself
  local id="$PANERO_TEST_RUN"
  ( unset PANERO_TEST_RUN; grep -lzx -- "PANERO_TEST_RUN=$id" /proc/[0-9]*/environ 2>/dev/null | cut -d/ -f3 )
}

test_stop_all() {
  local pids p i
  pids=$(_test_pids)
  [ -n "$pids" ] || return 0
  for p in $pids; do
    [ "$(readlink "/proc/$p/exe" 2>/dev/null)" = /usr/bin/panero ] && echo "FAIL  this test started the installed Panero (process $p)"
  done
  kill $pids 2>/dev/null; kill -CONT $pids 2>/dev/null
  for i in $(seq 1 20); do pids=$(_test_pids); [ -n "$pids" ] || return 0; sleep 0.1; done
  kill -9 $pids 2>/dev/null
  return 0
}

_test_unmount() { # drives the test mounted in its own folders (never the user's: those are elsewhere)
  local d
  for d in "${PANERO_DEV_HOME:-}" "${HOME:-}" "${XDG_RUNTIME_DIR:-}"; do
    case "$d" in "$(dirname "$(dirname "$_test_scripts")")"/build/*|/tmp/?*) unmount_below "$d" ;; esac
  done
}

test_on_exit() { _test_own_cleanup="$1"; } # commands without an exit: the test's own exit code stays

PASS=0 FAIL=0 CHECK_LAST=0 CHECK_WHY=
check_true() { # name command...: does the check pass? (CHECK_WHY: for the line of a failure)
  local _what="$1"; shift # (a name of its own: the command may be a function that reads the test's variables)
  CHECK_WHY=
  if [[ $_what =~ (^|: )"… " && $CHECK_LAST != 0 ]]; then CHECK_WHY=" (the check before it failed)"
  elif "$@"; then CHECK_LAST=0; return 0; fi
  CHECK_LAST=1; return 1
}

check() { # name command...
  local _what="$1" _line
  if check_true "$@"; then _line="PASS  $_what"; PASS=$((PASS + 1))
  else
    _line="FAIL  $_what$CHECK_WHY"; FAIL=$((FAIL + 1))
    [ -d "${SHOTS:-}" ] && timeout 5 import -window root "$SHOTS/fail-${_what//[^A-Za-z0-9]/_}.png" 2>/dev/null
  fi
  if [ -n "${CHECK_LOG:-}" ]; then echo "$_line" | tee -a "$CHECK_LOG"; else echo "$_line"; fi
  return "$CHECK_LAST"
}

_test_exit() {
  local code=$?
  trap - EXIT INT TERM
  set +eu
  test_stop_all
  _test_unmount
  eval "${_test_own_cleanup:-}"
  exit "$code"
}

if [ -z "${PANERO_TEST_RUN:-}" ]; then # not inside another test
  export PANERO_TEST_RUN="${PANERO_SUITE_RUN:-}$$-$(date +%s%N)" # (the suite looks for its part of the mark)
  trap _test_exit EXIT
  trap 'exit 143' TERM
  trap 'exit 130' INT
  python3 -I -c 'import ctypes, sys; sys.exit(ctypes.CDLL(None).inotify_init() < 0)' 2>/dev/null ||
    echo "NOTE  no file watcher is free on this computer (fs.inotify.max_user_instances): Panero will not see what other programs change" >&2 # (a probe reads what the test prints)
fi
