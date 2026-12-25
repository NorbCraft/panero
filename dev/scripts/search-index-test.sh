#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The search inside documents with the desktop's index (FM-2, D-057 S1): a
# private LocalSearch / Tracker 3 indexer in its own D-Bus session and a
# throwaway HOME (build/search-index-home) indexes a few documents; the
# search test then asks it. The real index and the real files are never used.
#   dev/scripts/search-index-test.sh
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
H="$ROOT/build/search-index-home"
MINER=$(ls /usr/libexec/localsearch-3 /usr/libexec/tracker-miner-fs-3 2>/dev/null | head -1)
[ -n "$MINER" ] || { echo "SKIP: no LocalSearch or Tracker 3 indexer"; exit 0; }
rm -rf "${H:?}"
mkdir -p "$H/Documents/Notes" "$H/Projects" "$H/config" "$H/cache" "$H/data" "$H/state" "$H/runtime"
chmod 700 "$H/runtime"
cat > "$H/config/user-dirs.dirs" <<'DIRS'
XDG_DOCUMENTS_DIR="$HOME/Documents"
XDG_DESKTOP_DIR="$HOME/Desktop"
XDG_DOWNLOAD_DIR="$HOME/Downloads"
XDG_MUSIC_DIR="$HOME/Music"
XDG_PICTURES_DIR="$HOME/Pictures"
XDG_VIDEOS_DIR="$HOME/Videos"
DIRS
mkdir -p "$H/Desktop" "$H/Downloads" "$H/Music" "$H/Pictures" "$H/Videos"
printf 'A zebracorn crossed the road.\n' > "$H/Documents/Notes/tale.txt"
printf 'Nothing to see.\n' > "$H/Documents/other.txt"
printf 'zebracorn outside the index\n' > "$H/Projects/elsewhere.txt"
# what the index leaves out without a word: numbers, most kinds of text files, folders with .git (review 8-6)
mkdir -p "$H/Documents/project/.git"
for f in letter.txt table.csv page.html data.json server.log project/plan.txt; do
    printf 'a zebracorn and the order 4711\n' > "$H/Documents/$f"
done
export HOME="$H" XDG_CONFIG_HOME="$H/config" XDG_CACHE_HOME="$H/cache" XDG_DATA_HOME="$H/data" \
       XDG_STATE_HOME="$H/state" XDG_RUNTIME_DIR="$H/runtime" GSETTINGS_BACKEND=memory
export PANERO_INDEX_PROBE="$H/Documents" PANERO_INDEX_WORDS="zebracorn"
dbus-run-session -- bash -c '
  "$0" -s 0 >"$HOME/miner.log" 2>&1 & MPID=$!
  out=""
  for i in $(seq 1 60); do
    out=$("$1" indexProbe 2>/dev/null | grep "^index")
    grep -q "found=.*tale.txt" <<<"$out" && grep -q "covered=.*Documents" <<<"$out" && break
    sleep 1
  done
  echo "$out"
  for w in zebracorn zebra 4711; do
    echo "search $w: $(PANERO_INDEX_WORDS=$w "$1" indexedSearch 2>/dev/null | grep "^found")"
  done | tee "$HOME/searches"
  kill "$MPID" 2>/dev/null; wait "$MPID" 2>/dev/null
  grep -q "found=.*$HOME/Documents/Notes/tale.txt" <<<"$out" && grep -q "covered=.*$HOME/Documents" <<<"$out"' "$MINER" "$ROOT/build/bin/panerosearchtest"
rc=$?
[ $rc -eq 0 ] && echo "PASS  the index knows Documents and finds the document by a word inside it" || { echo "FAIL  the index"; tail -20 "$H/miner.log"; }
if [ "$(grep -c '^search zebra.*: found 7 ' "$H/searches")" = 2 ] && grep -q '^search 4711: found 6 ' "$H/searches"; then
    echo "PASS  Find names every document with the words, also those the index leaves out"
else
    echo "FAIL  Find with the index"; rc=1
fi
exit $rc
