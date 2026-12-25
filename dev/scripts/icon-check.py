#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""Checks that every icon the program names for a command is one of Panero's line icons
(app/icons/panero-line/map.txt), and that the light and the dark set hold the same names. A
command with an icon of the desktop's theme looks foreign beside the others (review 10-16).
    dev/scripts/icon-check.py      (exit code 1 when an icon is missing)

A new icon: a line in map.txt, then dev/scripts/make-line-icons.sh."""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
LINE = ROOT / 'app/icons/panero-line'
# the pictures of files, folders and places: they come from the icon theme, in its colours
PLACES = re.compile(r'^(application|audio|folder|image|inode|text|video)(-|$)')
OTHERS = {
    'data-warning',          # a yellow sign on a photo of the sheet
    'document-multiple',     # several files being dragged
    'document-open-remote',  # a bookmark of a server's folder
    'file-broken', 'unknown',  # a file's type that is not known
}
CALL = re.compile(r'(?<![\w:])(?:QIcon::fromTheme|PaneroToolIcons::icon|Icon|icon|themeIcon)\(\s*(?:QStringLiteral\(|QLatin1String\()?"([\w-]+)"')

sets = {name: {f.stem for f in (LINE / name).glob('*.svg')} for name in ('light', 'dark')}
found = 0
for name in sorted(sets['light'] ^ sets['dark']):
    print(f'{name}: only in one of light/ and dark/')
    found += 1
for path in sorted((ROOT / 'app').rglob('*')):
    if path.suffix not in ('.cpp', '.h'):
        continue
    source = path.read_text(encoding='utf-8')
    for call in CALL.finditer(source):
        name = call.group(1)
        before = source[max(0, call.start() - 2):call.start()]
        if name in sets['light'] or name in OTHERS or PLACES.match(name) or before == ', ':  # (", ": the second choice)
            continue
        line = source.count('\n', 0, call.start()) + 1
        print(f'{path.relative_to(ROOT)}:{line}: "{name}" is not in app/icons/panero-line/map.txt')
        found += 1
print(f'{found} icons to add' if found else 'every command has a line icon')
sys.exit(1 if found else 0)
