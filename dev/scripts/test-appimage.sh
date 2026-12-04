#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Tests Panero's AppImage (D-045 Stage D) on a clean ubuntu:24.04 without KDE
# or Qt: the AppImage is extracted (no FUSE in the container), the libraries it
# leaves to the system are listed, `--version` runs through AppRun, and the
# window tests that accept another build (PANERO_TEST_STAGE) run against the
# extracted AppImage under Xvfb, with a temporary HOME as always.
#
# Only what every Linux desktop has is installed besides the test tools: X11 and
# Wayland client libraries, OpenGL/EGL, fontconfig with one font, HarfBuzz and
# FriBidi, GLib, D-Bus, ALSA, libusb (linuxdeploy leaves these to the system on
# purpose) and the freedesktop MIME database. The test tools are those of a
# development machine (zip, unzip, strace); archivers such as unzip or 7z come
# from the system for the AppImage as for the .deb.
#
# Usage: dev/scripts/test-appimage.sh <Panero-*.AppImage> [--tests "panel jobs ..."]
# Result: build/appimage-test/RESULT.txt, logs and screenshots under build/
set -euo pipefail

if ! docker info >/dev/null 2>&1 && [ -z "${PANERO_SG_REEXEC:-}" ] \
        && id -nG "$(id -un)" 2>/dev/null | grep -qw docker; then
    export PANERO_SG_REEXEC=1
    exec sg docker -c "$(printf '%q ' "$0" "$@")"
fi

repo_root=$(git -C "$(dirname "${BASH_SOURCE[0]}")" rev-parse --show-toplevel)
appimage=$(readlink -f "${1:?usage: test-appimage.sh <Panero-*.AppImage> [--tests \"...\"]}")
shift
tests="panel jobs quickview imageviewer-view imageviewer-editor filemanager"
while [ $# -gt 0 ]; do
    case "$1" in
        --tests) tests=$2; shift 2 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done
image=${PANERO_BUILD_IMAGE:-ubuntu:24.04}
work="$repo_root/build/appimage-test"
rm -rf "$work"; mkdir -p "$work"
# our own build: its runtime unpacks it without FUSE
(cd "$work" && "$appimage" --appimage-extract >/dev/null)
appdir="$work/squashfs-root"
[ -x "$appdir/AppRun" ] || { echo "extraction failed" >&2; exit 1; }

cache_args=()
if [ -n "${PANERO_APT_CACHE:-}" ]; then
    mkdir -p "$PANERO_APT_CACHE"
    cache_args=(-v "$(cd "$PANERO_APT_CACHE" && pwd):/var/cache/apt/archives")
fi

echo "==> Testing $(basename "$appimage") in $image: $tests"
set +e
docker run --rm -i \
    -v "$repo_root:$repo_root" -w "$repo_root" \
    -e APPDIR="$appdir" -e WORK="$work" -e TESTS="$tests" -e HOST_UID="$(id -u)" \
    "${cache_args[@]}" "$image" bash -s <<'EOF' 2>&1 | tee "$work/test.log"
set -uo pipefail
ulimit -c 0   # no core files in the repository when a check aborts
export DEBIAN_FRONTEND=noninteractive
rm -f /etc/apt/apt.conf.d/docker-clean
apt-get update -qq
# the test tools
apt-get install -y -qq --no-install-recommends xvfb xkb-data x11-xkb-utils xauth xdotool x11-utils imagemagick \
    python3 python3-dbus python3-gi dbus dbus-bin libglib2.0-bin procps file psmisc zip unzip strace >/dev/null
RESULT="$WORK/RESULT.txt"; : > "$RESULT"
note() { echo "$*" | tee -a "$RESULT"; }
problems=0

# 1. what the AppImage leaves to the system, before and after a desktop's basics
missing() {
    find "$APPDIR" -type f \( -name '*.so*' -o -perm -u+x \) -exec file {} + 2>/dev/null \
        | awk -F: '/ELF/ { print $1 }' \
        | while read -r f; do LD_LIBRARY_PATH="$APPDIR/usr/lib" ldd "$f" 2>/dev/null | awk '/not found/ { print $1 }'; done \
        | sort -u
}
note "== libraries the AppImage expects from the system (clean container):"
missing | sed 's/^/   /' | tee -a "$RESULT"
apt-get install -y -qq --no-install-recommends libx11-6 libx11-xcb1 libxcb1 libxext6 libxrender1 \
    libgl1 libegl1 libopengl0 libfontconfig1 fonts-dejavu-core libfreetype6 libharfbuzz0b \
    libglib2.0-0t64 libdbus-1-3 libasound2t64 libfribidi0 libusb-1.0-0 libwayland-client0 \
    shared-mime-info >/dev/null
note "== still missing with the desktop basics installed:"
left=$(missing)
if [ -n "$left" ]; then echo "$left" | sed 's/^/   /' | tee -a "$RESULT"; problems=$((problems+1)); else note "   (none)"; fi

# 2. the AppImage's own start
userdel -r ubuntu >/dev/null 2>&1 || true
useradd -m -u "$HOST_UID" -s /bin/bash tester
version=$(su tester -c "QT_QPA_PLATFORM=offscreen '$APPDIR/AppRun' --version" 2>/dev/null)
note "== AppRun --version: ${version:-FAILED}"
[ -n "$version" ] || problems=$((problems+1))

# 2b. KIO's password prompts: without KDE on the bus Panero starts the kiod5 inside,
# its password module loads, and it ends with Panero
cat > /tmp/kiod-check.sh <<'KIOD'
set -u
export HOME=$(mktemp -d) XDG_RUNTIME_DIR=$(mktemp -d) PANERO_UI_TRACE=1 PANERO_NO_WHATS_NEW=1 QT_QPA_PLATFORM=xcb
chmod 700 "$XDG_RUNTIME_DIR"
Xvfb :9 -screen 0 1280x800x24 -nolisten tcp >/dev/null 2>&1 & X=$!
export DISPLAY=:9; sleep 1
APPIMAGE=/tmp/Panero-test.AppImage "$APPDIR/AppRun" --left="$HOME" --right="$HOME" > /tmp/kiod-run.log 2>&1 & P=$!
for i in $(seq 1 40); do grep -q 'ui: appimage kiod5=' /tmp/kiod-run.log && break; sleep 0.5; done
sleep 2
echo "trace: $(grep -o 'ui: appimage kiod5=[a-z-]*' /tmp/kiod-run.log | head -1)"
echo "kiod5 on the bus: $(gdbus call --session --dest org.freedesktop.DBus --object-path /org/freedesktop/DBus --method org.freedesktop.DBus.NameHasOwner org.kde.kiod5 2>&1)"
gdbus introspect --session --dest org.kde.kiod5 --object-path /modules/kpasswdserver 2>&1 | grep -q 'org.kde.KPasswdServer' \
    && echo "password module: loaded" || echo "password module: MISSING"
K=$(pgrep -P "$P" -x kiod5 || pgrep -x kiod5 | head -1)
kill -9 "$P"; sleep 2
[ -n "$K" ] && { kill -0 "$K" 2>/dev/null && echo "kiod5 after Panero was killed: STILL RUNNING" || echo "kiod5 after Panero was killed: ended"; }
kill "$X"
KIOD
note "== kiod5 (AppImage on a desktop without KDE):"
su tester -c "APPDIR='$APPDIR' dbus-run-session -- bash /tmp/kiod-check.sh" 2>/dev/null > /tmp/kiod.txt
sed 's/^/   /' /tmp/kiod.txt | tee -a "$RESULT"
grep -q 'kiod5=bundled' /tmp/kiod.txt && grep -q 'password module: loaded' /tmp/kiod.txt \
    && grep -q 'killed: ended' /tmp/kiod.txt || problems=$((problems+1))

# 3. the window tests against the extracted AppImage
for t in $TESTS; do
    su tester -c "cd '$PWD' && PANERO_TEST_STAGE='$APPDIR' timeout 1500 dev/scripts/gui-$t-test.sh" > "$WORK/gui-$t.log" 2>&1
    rc=$?
    summary=$(grep -E "RESULT|passed [0-9]+, failed" "$WORK/gui-$t.log" | tail -1)
    fails=$(grep -c '^FAIL' "$WORK/gui-$t.log")
    note "== gui-$t: exit $rc, ${summary:-no summary}, $fails FAIL line(s)"
    grep '^FAIL' "$WORK/gui-$t.log" | sed 's/^/   /' | tee -a "$RESULT"
    [ "$rc" = 0 ] && [ "$fails" = 0 ] || problems=$((problems+1))
done
note "== problems: $problems"
[ "$problems" = 0 ]
EOF
status=${PIPESTATUS[0]}
set -e
echo "==> Result: $work/RESULT.txt (exit $status)"
exit "$status"
