#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""Checks the texts of the program against dev/STYLE.md: every i18n() text of app/ and
plugins/. It finds what a search can find: "..." for "…", "Do you really want", names of
Krusader's parts, British spellings.
    dev/scripts/text-check.py      (exit code 1 when a text is to be changed)"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
RULES = [
    (re.compile(r'\.\.\.(</b>|\\n|$)'), 'write … (one character), not three dots'),
    (re.compile(r'Do you really want|Are you sure'), 'name what happens instead: "Delete 2 items permanently?"'),
    (re.compile(r'MountMan|ActionMan|(?<!settings:)useraction|Konfigurator'), 'Mount Manager, Manage User Actions, user action, Settings'),
    (re.compile(r'\b(colour|favourite|centred|centre|minimis|organis|recognis|behaviour|grey)', re.I), 'US spelling'),
    (re.compile(r'\bdirector(y|ies)\b', re.I), 'folder'),
]
CALL = re.compile(r'\b(i18n(?:c|p|cp)?|I18N_NOOP)\s*\(')
LITERAL = re.compile(r'\s*"((?:[^"\\]|\\.)*)"')



def end_of(source, position):
    """The place behind the call whose bracket opens at @p position."""
    depth, quote = 0, False
    while position < len(source):
        c = source[position]
        if quote:
            position += c == '\\'
            quote = c != '"'
        elif c == '"':
            quote = True
        elif c in '()':
            depth += 1 if c == '(' else -1
            if not depth:
                break
        position += 1
    return position


found = 0
for folder in ('app', 'plugins'):
    for path in sorted((ROOT / folder).rglob('*')):
        if path.suffix not in ('.cpp', '.h'):
            continue
        source = path.read_text(encoding='utf-8')
        # the words of Windows and Linux beside each other; what is built on Linux only needs none
        both = [(m.start(), end_of(source, m.end() - 1)) for m in re.finditer(r'PANERO_TEXT\s*\(', source)]
        linux = path.parent.name in ('Cloud', 'Portal') or path.name in ("krusader.cpp", "krbookmark.cpp")
        for call in CALL.finditer(source):
            texts, position = [], call.end()
            while True:  # "a" "b", "c": the literals of the call's first arguments
                text = ''
                literal = LITERAL.match(source, position)
                while literal:
                    text += literal.group(1)
                    position = literal.end()
                    literal = LITERAL.match(source, position)
                if not text:
                    break
                texts.append(text)
                comma = re.compile(r'\s*,').match(source, position)
                if not comma:
                    break
                position = comma.end()
            if call.group(1) in ('i18nc', 'i18ncp'):
                texts = texts[1:]  # the first is the context
            if not linux and any(re.search(r'\bTrash\b', t) for t in texts) and not any(a < call.start() < b for a, b in both):
                print(f'{path.relative_to(ROOT)}:{source.count(chr(10), 0, call.start()) + 1}: "{texts[0][:90]}": Windows says Recycle Bin: PANERO_TEXT')
                found += 1
            for text in texts:
                for rule, advice in RULES:
                    if rule.search(text):
                        line = source.count('\n', 0, call.start()) + 1
                        print(f'{path.relative_to(ROOT)}:{line}: "{text[:90]}": {advice}')
                        found += 1
print(f'{found} texts to change' if found else 'the texts follow dev/STYLE.md')
sys.exit(1 if found else 0)
