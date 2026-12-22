# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# What a window test's private session can leave running when the test stops
# Panero: its session bus, the accessibility bus, the test keyring and GVfs
# helpers. Only processes whose HOME is the test's own home, by PID; never a
# broad pkill (AGENTS.md).
#
#   source "$ROOT/dev/scripts/lib/stop-home.sh"; stop_home_helpers "$DEVHOME"
stop_home_helpers() { # home
  local p
  for p in $(pgrep -u "$(id -u)" -f '^(/usr/bin/)?(dbus-daemon|gnome-keyring-daemon)|at-spi|/gvfs'); do
    tr '\0' '\n' 2>/dev/null < "/proc/$p/environ" | grep -qx "HOME=$1" && kill "$p" 2>/dev/null
  done
  return 0
}
