#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The test of the tests (review 9-1, 9-5, 9-12, 9-13): what a window test and the
# suite must do before their "passed" means something. No window is opened and no
# Panero is needed.
# - window-suite.sh with small stand-in tests: a wrong word, a missing number, a test
#   that prints nothing, one that skips, one that passes only the second time; a check
#   that belongs to the one before it.
# - lib/test-env.sh: no system bus, no session manager, the test build first in PATH;
#   what a test leaves running is stopped, also when it ends early or is stopped.
# - dev-seed-config.sh never deletes through a mounted drive (a stand-in drive with a
#   space in its name; needs rclone).
#   dev/scripts/suite-self-test.sh
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
WORK="$(mktemp -d /tmp/panero-suite-self.XXXXXX)"
PASS=0; FAIL=0
check() { # name, command...
  local name="$1"; shift
  if "$@"; then echo "PASS  $name"; PASS=$((PASS+1)); else echo "FAIL  $name"; FAIL=$((FAIL+1)); fi
}
MOUNTED=()
cleanup() {
  local m
  for m in "${MOUNTED[@]}"; do fusermount3 -u "$m" 2>/dev/null || fusermount -u "$m" 2>/dev/null; done
  rm -rf --one-file-system "$WORK"
}
trap cleanup EXIT

# ---------- 1. the suite with stand-in tests ----------
TREE="$WORK/tree"; mkdir -p "$TREE/dev/scripts" "$TREE/build"
cp "$ROOT/dev/scripts/window-suite.sh" "$TREE/dev/scripts/"
cp -r "$ROOT/dev/scripts/lib" "$TREE/dev/scripts/"
standin() { # name, body: a stand-in test that uses the shared environment
  printf '#!/usr/bin/env bash\nsource "$(dirname "$0")/lib/test-env.sh"\n%s\n' "$2" > "$TREE/dev/scripts/gui-$1-test.sh"
  chmod +x "$TREE/dev/scripts/gui-$1-test.sh"
}
suite() { # arguments; sets OUT and CODE
  OUT=$("$TREE/dev/scripts/window-suite.sh" "$@" 2>&1); CODE=$?
}
last() { tail -1 <<<"$OUT"; }
standin zzgood 'echo "PASS  one thing"'
suite 2 zzgood
check "one good test: all passed, exit 0" test "$CODE" -eq 0 -a "$(last)" = "all passed"
suite 2 pfd
check "a word that fits no test is an error, not \"all passed\" (exit $CODE)" test "$CODE" -eq 2
suite zzgood
check "a missing number of jobs is an error (exit $CODE)" test "$CODE" -eq 2
standin zznothing 'true'
suite 2 zznothing
check "a test without one result fails (exit $CODE)" test "$CODE" -eq 1
standin zzskip 'echo "SKIP  no phone here"'
suite 2 zzskip
check "only skipped tests: not \"all passed\" (exit $CODE: $(last))" test "$CODE" -ne 0
suite 2 zzgood zzskip
check "a skipped test is named in the last line (exit $CODE: $(last))" grep -q 'skipped.*zzskip' <<<"$(last)"
standin zzfollows 'check "Panero opens" false; check "… no error" true; check "keys: … nor another" true; check "alone" true; [ "$FAIL" = 0 ]'
follows() { local out; out=$("$TREE/dev/scripts/gui-zzfollows-test.sh"); [ $? = 1 ] && [ "$(grep -c '^FAIL' <<<"$out")" = 3 ] && [ "$(grep '^PASS' <<<"$out")" = "PASS  alone" ]; }
check "a check whose name starts with \"… \" fails with the one before it (review 9-6)" follows
standin zzsometimes 'F="$(dirname "$0")/../../build/zz-second"; [ -e "$F" ] && { echo "PASS  thing"; exit 0; }; touch "$F"; echo "FAIL  thing"; exit 1'
suite 2 zzsometimes
check "passed only the second time: its own exit code and words (exit $CODE: $(last))" test "$CODE" -eq 3
standin zzleaves "trap - EXIT; setsid sleep 300 & echo \$! > '$WORK/left0.pid'; echo 'PASS  thing'"
suite 2 zzleaves
check "a test that leaves a program running fails and names it (exit $CODE)" test "$CODE" -eq 1 -a "$(grep -c 'left running: 1 sleep' <<<"$OUT")" -ge 1
check "… and the suite stops it" bash -c "[ -s '$WORK/left0.pid' ] && ! kill -0 \$(cat '$WORK/left0.pid') 2>/dev/null"
printf '#!/usr/bin/env bash\necho "PASS  one"\n' > "$TREE/dev/scripts/gui-zzopen-test.sh"; chmod +x "$TREE/dev/scripts/gui-zzopen-test.sh"
suite 2 zzopen
check "a test without the shared environment is refused (exit $CODE)" test "$CODE" -eq 2
rm -f "$TREE/dev/scripts/gui-zzopen-test.sh"

# ---------- 2. the shared environment ----------
ENVSH="$ROOT/dev/scripts/lib/test-env.sh"
probe() { # commands run in a test that uses the shared environment
  bash -c 'source "$1"; eval "$2"' _ "$ENVSH" "$1" 2>/dev/null
}
check "the system bus cannot be reached from a test" \
  test "$(probe 'gdbus call --system --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus --method org.freedesktop.DBus.GetId >/dev/null 2>&1 && echo open || echo closed')" = closed
mkdir -p "$WORK/bus"
check "… nor a login manager on the empty one GNOME Shell gets" \
  test "$(probe "test_system_bus '$WORK/bus'; gdbus call --system --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus --method org.freedesktop.DBus.GetId >/dev/null 2>&1 && printf 'a bus, '; gdbus call --system --dest org.freedesktop.login1 --object-path /org/freedesktop/login1 --method org.freedesktop.DBus.Peer.Ping >/dev/null 2>&1 && echo open || echo closed")" = "a bus, closed"
check "the session manager and the display of the desktop are out of reach" \
  test "$(SESSION_MANAGER=local/x DISPLAY=:0 WAYLAND_DISPLAY=wayland-0 probe 'echo "${SESSION_MANAGER-}${DISPLAY-}${WAYLAND_DISPLAY-}none"')" = none
mkdir -p "$WORK/stage/usr/bin"; printf '#!/bin/sh\necho the test build\n' > "$WORK/stage/usr/bin/panero"; chmod +x "$WORK/stage/usr/bin/panero"
check "\"panero\" is the test build, not the installed one" test "$(PANERO_TEST_STAGE="$WORK/stage" probe 'panero')" = "the test build"
alive() { [ -s "$1" ] && kill -0 "$(cat "$1")" 2>/dev/null; }
probe "setsid sleep 300 & echo \$! > '$WORK/left.pid'; echo done" >/dev/null
check "a process a test leaves behind is stopped with it" bash -c "[ -s '$WORK/left.pid' ] && ! kill -0 \$(cat '$WORK/left.pid') 2>/dev/null"
probe "set -u; setsid sleep 300 & echo \$! > '$WORK/left2.pid'; sleep 0.2; echo \"\$NOT_SET\"" >/dev/null
check "… also when the test stops with an error" bash -c "[ -s '$WORK/left2.pid' ] && ! kill -0 \$(cat '$WORK/left2.pid') 2>/dev/null"
timeout 1 bash -c 'source "$1"; setsid sleep 300 & echo $! > "$2"; sleep 30' _ "$ENVSH" "$WORK/left3.pid" 2>/dev/null
sleep 3
check "… also when the suite's time limit stops it" bash -c "[ -s '$WORK/left3.pid' ] && ! kill -0 \$(cat '$WORK/left3.pid') 2>/dev/null"
for p in left left2 left3; do alive "$WORK/$p.pid" && kill "$(cat "$WORK/$p.pid")"; done
sleep 300 & OTHER=$!
probe 'true'
check "… and nothing that the test did not start" kill -0 "$OTHER"
kill "$OTHER"; wait "$OTHER" 2>/dev/null

# ---------- 3. the cloud tests: a test program that fails is not a pass ----------
FAKE="$WORK/fake-build"; mkdir -p "$FAKE/bin"
printf '#!/bin/sh\nexit "$(cat "$(dirname "$0")/code")"\n' > "$FAKE/bin/panerocloudsecuritytest"
cp "$FAKE/bin/panerocloudsecuritytest" "$FAKE/bin/panerocloudofflinetest"; cp /bin/true "$FAKE/bin/panero-rclone"
chmod +x "$FAKE"/bin/*
cloud_code() { echo "$1" > "$FAKE/bin/code"; "$ROOT/dev/scripts/cloud-security-test.sh" "$FAKE" > "$WORK/cloud.log" 2>&1; echo $?; }
if command -v dbus-run-session >/dev/null && command -v gnome-keyring-daemon >/dev/null; then
  check "cloud-security-test.sh ends with 0 when its programs do" test "$(cloud_code 0)" = 0
  check "… and with an error when one of them fails" test "$(cloud_code 3)" != 0
else
  echo "SKIP  no dbus-run-session or gnome-keyring: the exit code of the cloud tests"
fi

# ---------- 4. a test home with a mounted drive ----------
RCLONE=$(ls "$ROOT"/build/stage/usr/lib/*/libexec/panero/rclone 2>/dev/null | head -1); RCLONE=${RCLONE:-$(command -v rclone)}
if [ -n "$RCLONE" ]; then
  H="$WORK/home with a space"; MNT="$H/runtime/panero-cloud/Test Drive"; DATA="$WORK/drive"
  mkdir -p "$MNT" "$DATA"; for f in 1 2 3; do echo "$f" > "$DATA/$f.txt"; done
  printf '[Drive]\ntype = alias\nremote = %s\n' "$DATA" > "$WORK/rclone.conf"
  MOUNTED+=("$MNT")
  "$RCLONE" --config "$WORK/rclone.conf" mount Drive: "$MNT" >/dev/null 2>&1 & RPID=$!
  for _ in $(seq 1 40); do mountpoint -q "$MNT" && break; sleep 0.25; done
  check "(the stand-in drive is mounted)" mountpoint -q "$MNT"
  PANERO_DEV_HOME="$H" "$ROOT/dev/scripts/dev-seed-config.sh" > "$WORK/seed.log" 2>&1
  check "a new test home does not delete the files of a drive mounted in the old one" test "$(ls "$DATA" | wc -l)" -eq 3
  check "… and the new home is there" test -s "$H/config/panerorc"
  kill "$RPID" 2>/dev/null; wait "$RPID" 2>/dev/null
else
  echo "SKIP  no rclone: the check with a mounted drive"
fi

echo "suite self-test: $PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ]
