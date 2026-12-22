# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# A private X display for a window test (sourced): Xvfb takes a number that is free
# (-displayfd), so tests can run at the same time.
#
#   start_xvfb 1400x900x24     sets XPID and DISP and exports DISPLAY
start_xvfb() {
  local file i
  file=$(mktemp /tmp/panero-display.XXXXXX)
  Xvfb -displayfd 3 -screen 0 "$1" -nolisten tcp 3>"$file" >/dev/null 2>&1 &
  XPID=$!
  for ((i = 0; i < 100; i++)); do [ -s "$file" ] && break; sleep 0.1; done
  DISP=":$(tr -d '[:space:]' < "$file")"; rm -f "$file"
  if [ "$DISP" = ":" ]; then echo "FAIL  Xvfb could not start" >&2; kill "$XPID" 2>/dev/null; exit 1; fi
  export DISPLAY="$DISP"
}
