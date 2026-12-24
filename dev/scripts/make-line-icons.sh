#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Generate the "Panero Line" icons listed in app/icons/panero-line/map.txt
# from lucide-static 0.460.0 (ISC): light and dark stroke colours, stroke
# width 1.75, licence comment removed (the licence is recorded in
# LICENSING.md and .reuse/dep5).
#
# Usage: dev/scripts/make-line-icons.sh <lucide-static package dir> [icon-name...]
#   The package is https://registry.npmjs.org/lucide-static/-/lucide-static-0.460.0.tgz
#   (sha256 24ec818481591e6795c48cd5d8466d1632c02050aa317801c207f91de9747ae4).
#   Without names, every mapped icon is written.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
SRC=${1:?lucide-static package directory}
shift
MAP=$ROOT/app/icons/panero-line/map.txt
wanted=" $* "
while read -r name lucide; do
  [[ -z "$name" || "$name" == \#* || "$lucide" == \(* ]] && continue # (Panero's own drawings)
  [[ $# -gt 0 && "$wanted" != *" $name "* ]] && continue
  svg=$SRC/icons/$lucide.svg
  [[ -f "$svg" ]] || { echo "missing $svg" >&2; exit 1; }
  for variant in light:#1f2328 dark:#e4e7eb; do
    dir=${variant%%:*}
    colour=${variant#*:}
    sed -e '/^<!-- @license/d' -e "s/stroke=\"currentColor\"/stroke=\"$colour\"/" -e 's/stroke-width="2"/stroke-width="1.75"/' \
      "$svg" > "$ROOT/app/icons/panero-line/$dir/$name.svg"
  done
  echo "$name <- $lucide"
done < "$MAP"
