#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Panero's look with the qt5ct platform theme (as on Linux Mint, D-024), in a
# clean ubuntu:24.04 container with the built .deb: qt5ct is set to a dark
# colour scheme, DejaVu Serif 14, the hicolor icons, the Windows style and a
# style sheet. With Panero's look on, Panero must keep Inter, Papirus, its
# light colours and Fusion (the guard applies them again after qt5ct's own
# apply at start); with Panero's look off, qt5ct's look shows. Screenshots of
# both go to build/qt5ct-shots.
#
# Usage: dev/scripts/gui-qt5ct-test.sh [--deb <panero.deb>]
set -euo pipefail

if ! docker info >/dev/null 2>&1 && [ -z "${PANERO_SG_REEXEC:-}" ] \
        && id -nG "$(id -un)" 2>/dev/null | grep -qw docker; then
    export PANERO_SG_REEXEC=1
    exec sg docker -c "$(printf '%q ' "$0" "$@")"
fi

repo_root=$(git -C "$(dirname "${BASH_SOURCE[0]}")" rev-parse --show-toplevel)
deb=
while [ $# -gt 0 ]; do
    case "$1" in
        --deb) deb=$2; shift 2 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
done
[ -n "$deb" ] || deb=$(ls -t "$repo_root"/build/deb/panero_*_amd64.deb "$repo_root"/dist/panero_*_amd64.deb 2>/dev/null | head -n 1 || true)
[ -n "$deb" ] && [ -f "$deb" ] || { echo "no .deb found (use --deb)" >&2; exit 2; }
out="$repo_root/build/qt5ct-shots"
rm -rf "$out"; mkdir -p "$out"
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
cp "$deb" "$stage/"; chmod -R a+rX "$stage"

read -r -d '' script <<'EOF' || true
set -uo pipefail
export DEBIAN_FRONTEND=noninteractive
fails=0
check() { local d=$1; shift; if "$@"; then echo "PASS: $d"; else echo "FAIL: $d"; fails=$((fails + 1)); fi; }
apt-get update -qq
apt-get install -y -q /debs/*.deb qt5ct xvfb imagemagick x11-utils dbus-x11 fonts-dejavu-core > /tmp/apt.log 2>&1 || { tail -20 /tmp/apt.log; exit 1; }
Xvfb :5 -screen 0 1400x900x24 -nolisten tcp >/dev/null 2>&1 &
export DISPLAY=:5
sleep 1
run() { # name, Panero style (true/false)
    local home; home=$(mktemp -d)
    mkdir -p "$home/.config/qt5ct"
    printf 'First Time=false\nConfig Version=1\n[Panero]\nFirst Start Assistant Shown=true\n[Panero Appearance]\nTheme=1\nIcon Set=line\nPanero Style=%s\n' "$2" > "$home/.config/panerorc"
    cat > "$home/.config/qt5ct/qt5ct.conf" <<'QT5CT'
[Appearance]
color_scheme_path=/usr/share/qt5ct/colors/darker.conf
custom_palette=true
icon_theme=hicolor
style=Windows
standard_dialogs=default

[Fonts]
fixed="DejaVu Sans Mono,13,-1,5,50,0,0,0,0,0"
general="DejaVu Serif,14,-1,5,50,0,0,0,0,0"

[Interface]
stylesheets=/usr/share/qt5ct/qss/fusion-fixes.qss
QT5CT
    mkdir -p /tmp/data/L/Documents /tmp/data/L/.config /tmp/data/R
    for f in notes.txt photo.png report.pdf archive.zip; do echo x > /tmp/data/L/$f; done
    HOME=$home XDG_RUNTIME_DIR=$home QT_QPA_PLATFORMTHEME=qt5ct PANERO_NO_FIRST_START_ASSISTANT=1 PANERO_NO_WHATS_NEW=1 \
        dbus-launch --exit-with-session panero --debug --left=/tmp/data/L --right=/tmp/data/R > /tmp/$1.log 2>&1 &
    local pid=$!
    sleep 14
    import -window root /out/$1.png
    kill "$pid" 2>/dev/null
    sleep 2
    kill -9 "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
    grep 'Panero appearance' /tmp/$1.log | sed 's/^.*# /    /'
    cp /tmp/$1.log /out/
}
run qt5ct-panero-look true
check "qt5ct changed the look and Panero applied its own again" grep -q 'applied again after a platform theme change' /tmp/qt5ct-panero-look.log
check "Inter, Papirus, Panero's light colours and Fusion kept" \
    grep -q 'now icon theme = "panero-line-light-panero-files-Papirus-.*font = "Inter" window colour = "#f5f6f8" fusion = true' /tmp/qt5ct-panero-look.log
run qt5ct-panero-style-off false
check "with Panero's look off nothing is applied again (qt5ct's look)" bash -c "! grep -q 'applied again' /tmp/qt5ct-panero-style-off.log"
echo "RESULT: $fails failure(s)"
exit $((fails > 0))
EOF

docker run --rm -i -v "$stage:/debs:ro" -v "$out:/out" ubuntu:24.04 bash -c \
    'bash -c "$1"; status=$?; chown -R "$2:$3" /out; exit "$status"' bash "$script" "$(id -u)" "$(id -g)"
echo "screenshots: $out"
