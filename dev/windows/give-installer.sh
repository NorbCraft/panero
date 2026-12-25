#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Gives the newest Windows installer of dist/ to the Windows VM on this computer. For the owner
# of the VM, in a terminal: it serves this one file to the VM's own network until Ctrl+C, and
# says what to open in Windows. Nothing in the VM is changed.
#
#   dev/windows/give-installer.sh [installer.exe [address of this computer in the VM's network]]
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"; port=8123
file="${1:-$(ls -t "$root"/dist/panero-*-windows-x64-setup.exe 2>/dev/null | head -1 || true)}"
[ -f "$file" ] || { echo "There is no installer in $root/dist yet." >&2; exit 1; }
address="${2:-$(ip -4 -o addr show dev virbr0 2>/dev/null | awk '{ sub("/.*", "", $4); print $4; exit }')}"
[ -n "$address" ] || {
  echo "The VM's network (virbr0) is not there. Start the VM and run this again, or name this computer's address:" >&2
  echo "  dev/windows/give-installer.sh \"$file\" ADDRESS" >&2; exit 1; }
folder=$(mktemp -d); trap 'rm -rf "$folder"' EXIT
ln -s "$(realpath "$file")" "$folder/$(basename "$file")"
cat <<T

In Windows, open Edge and type this address:

    http://$address:$port

Click $(basename "$file") there. When it is downloaded, press Ctrl+C here.

T
python3 -I -m http.server "$port" --bind "$address" --directory "$folder" 2>/dev/null || true
echo; echo "Done: the file is no longer offered."
