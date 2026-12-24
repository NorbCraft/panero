# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Unmounts what is mounted below a test's folder, before the folder is deleted (review
# 9-13: a drive with a space in its name stayed mounted, and rm went through it).
#
#   mounts_below DIR     the mount points below DIR, one per line, the deepest first
#   unmount_below DIR    false when something is still mounted afterwards. Panero keeps the
#                        folder of its drives read-only (review 2-1); it is made writable
#                        again here, so that DIR can be removed
mounts_below() { # dir
  local dir line
  dir=$(realpath -m -- "$1")
  # /proc writes a space as \040
  cut -d' ' -f2 /proc/self/mounts | while IFS= read -r line; do
    line=$(printf '%b' "${line//\\/\\0}")
    [[ $line == "$dir"/* ]] && printf '%s\n' "$line"
  done | sort -r
}

unmount_below() { # dir
  local m
  while IFS= read -r m; do
    fusermount3 -u -- "$m" 2>/dev/null || fusermount -u -- "$m" 2>/dev/null ||
      fusermount3 -uz -- "$m" 2>/dev/null || fusermount -uz -- "$m" 2>/dev/null
  done < <(mounts_below "$1")
  [ -z "$(mounts_below "$1")" ] || return 1
  [ ! -d "$1" ] || find "$1" -xdev -type d -name panero-cloud ! -perm -u+w -exec chmod u+w {} + 2>/dev/null
  return 0
}
