#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Sets up the access to the Windows VM that dev/windows/vm.sh needs, once per computer. For the
# owner of the VM, in a terminal: it makes a key of its own, shows what to paste in Windows,
# and writes ~/.config/panero-dev/vm.env. The key opens this VM only; to take the access back,
# remove its line from C:\ProgramData\ssh\administrators_authorized_keys in Windows.
#
#   dev/windows/vm-access.sh [name of the VM]      default: win11
set -euo pipefail
vm="${1:-win11}"; dir="$HOME/.config/panero-dev"; key="$dir/vm_key"
[ -t 0 ] || { echo "run it in a terminal: it asks one question" >&2; exit 2; }
state=$(virsh -c qemu:///system domstate "$vm" 2>/dev/null || true)
[[ $state == running* ]] || { echo "The VM \"$vm\" is not running. Start it, sign in to Windows and run this again." >&2; exit 1; }
host=$(virsh -c qemu:///system domifaddr "$vm" | grep -oE '([0-9]+\.){3}[0-9]+' | head -1)
[ -n "$host" ] || { echo "The VM has no network address yet. Wait a moment and run this again." >&2; exit 1; }
umask 077; mkdir -p "$dir"
[ -f "$key" ] || ssh-keygen -q -t ed25519 -N "" -C panero-vm -f "$key"
cat <<T

1. In Windows, right-click the Start button and choose "Terminal (Admin)".
2. Paste this there, all of it, and press Enter. The first line can take some minutes.

Add-WindowsCapability -Online -Name OpenSSH.Server~~~~0.0.1.0 | Out-Null
Set-Service sshd -StartupType Automatic; Start-Service sshd
\$f = "\$env:ProgramData\\ssh\\administrators_authorized_keys"
Add-Content -Path \$f -Value '$(cat "$key.pub")'
icacls \$f /inheritance:r /grant '*S-1-5-32-544:F' '*S-1-5-18:F' | Out-Null
"Your name in Windows: \$env:USERNAME"

3. Its last line shows your name in Windows.

T
read -r -p "Type that name here and press Enter: " user
[[ $user =~ ^[A-Za-z0-9._\ -]+$ ]] || { echo "\"$user\" is not a name this script can use." >&2; exit 1; }
opts=(-i "$key" -o IdentitiesOnly=yes -o BatchMode=yes -o ConnectTimeout=10 -o StrictHostKeyChecking=accept-new)
home=$(ssh "${opts[@]}" -l "$user" "$host" 'echo %USERPROFILE%' | tr -d '\r') || {
  echo "Windows did not let the key in. Run this again and check that every line was pasted in \"Terminal (Admin)\"." >&2; exit 1; }
root=$(sed -E 's|^([A-Za-z]):|/\L\1|; s|\\|/|g' <<<"$home")/panero-dev
printf 'PANERO_VM_HOST=%q\nPANERO_VM_USER=%q\nPANERO_VM_KEY=%q\nPANERO_VM_ROOT=%q\n' "$host" "$user" "$key" "$root" > "$dir/vm.env"
echo "The access works. You can close the terminal in Windows; leave the VM running."
