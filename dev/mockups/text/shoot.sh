#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Pictures of the Panero Text mockup (branch mockup/txt only, never merged) for
# the TXT options page: panero --mockup-text VARIANT FILE... under Xvfb with a
# throwaway HOME (tool-window-test.sh). Pictures: build/text-mockup-shots.
set -u
source "$(dirname "$0")/../../scripts/lib/tool-window-test.sh"
tw_setup text-mockup
export PANERO_UI_TRACE=1
F="$TW_HOME/files"; mkdir -p "$F"

cat > "$F/main.cpp" <<'X'
// A small program that counts the words in its input.
#include <iostream>
#include <map>
#include <string>

int main()
{
    std::map<std::string, int> count;
    std::string word;
    int total = 0;
    while (std::cin >> word) {
        ++count[word];
        ++total;
    }
    for (const auto &entry : count)
        std::cout << entry.first << ": " << entry.second << '\n';
    std::cout << "total: " << total << '\n';
    return 0;
}
X
cat > "$F/notes.txt" <<'X'
Shopping
- bread, milk, apples
- batteries (AA)

Call the garage about the winter tyres.
X
cat > "$F/README.md" <<'X'
# Garden notes

A short plan for the **spring**, kept next to the photos.

## To do

1. Cut back the roses
2. Sow tomatoes *indoors* in March
3. Fix the gate

## Seeds

| Plant    | Sow    | Harvest   |
|----------|--------|-----------|
| Tomato   | March  | August    |
| Basil    | April  | July      |
| Carrot   | April  | September |

> Water in the morning, not at noon.

See the [weather page](https://example.org/weather) before planting.

```
watering: 06:30, 2 litres a row
```
X
cat > "$F/hosts" <<'X'
127.0.0.1	localhost
127.0.1.1	garden-pc

# The following lines are desirable for IPv6 capable hosts
::1     ip6-localhost ip6-loopback
fe00::0 ip6-localnet
ff00::0 ip6-mcastprefix
ff02::1 ip6-allnodes
ff02::2 ip6-allrouters
X
chmod 444 "$F/hosts"

shoot() { # name variant file...
  local name="$1" variant="$2" i
  shift 2
  tw_start --mockup-text "$variant" "$@"
  for ((i = 0; i < 80; i++)); do
    grep -q "ui: text mockup ready variant=$variant" "$TW_LOG" 2>/dev/null && break
    sleep 0.25
  done
  tw_check "$name: the mockup is ready" grep -q "ui: text mockup ready variant=$variant" "$TW_LOG"
  sleep 0.5
  tw_shot "$name"
  kill "$TW_PID" 2>/dev/null; wait "$TW_PID" 2>/dev/null
}

shoot 01-tabs tabs "$F/main.cpp" "$F/notes.txt" "$F/README.md"
shoot 02-single single "$F/main.cpp"
shoot 03-md-side md-side "$F/README.md"
shoot 04-md-switch md-switch "$F/README.md"
shoot 05-find find "$F/main.cpp"
shoot 06-readonly readonly "$F/hosts"
grep -o "ui: text mockup kate actions .*" "$TW_LOG" | head -1 | cut -c1-2000 > "$TW_SHOTS/kate-actions.txt"
printf '\n[Panero Appearance]\nTheme=2\n' >> "$TW_HOME/config/panerorc"
shoot 07-dark-md md-side "$F/README.md"
shoot 08-dark-code single "$F/main.cpp"
tw_finish
