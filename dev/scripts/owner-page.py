#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Makes an owner page (a test build's checklist and decisions) from a JSON spec, as ONE
# self-contained HTML file (pictures inside) that the owner opens from the disk: no account
# or server is needed, and a sandboxed browser (Firefox as a Flatpak) can open it too.
# The answers stay in the owner's browser; "Save results" writes <id>-results.json
# (normally to ~/Downloads), which the next session reads. See dev/pages/README.md.
#
#   dev/scripts/owner-page.py dev/pages/<id>.json [--out build/owner-pages]
#
# Writes <out>/<id>.html and prints the command that opens it.
import argparse
import base64
import html
import json
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TEMPLATE = os.path.join(ROOT, 'dev', 'pages', 'template.html')


def esc(text):
    return html.escape(str(text), quote=True)


def picture(item, img_dir):
    """Converts item['src'] (optional crop and resize) to a JPEG in img_dir; returns
    (data URI, width, height)."""
    src = os.path.join(ROOT, item['src'])
    dest = os.path.join(img_dir, os.path.splitext(os.path.basename(item['src']))[0] + '.jpg')
    if not os.path.isfile(src):
        sys.exit('missing picture: ' + item['src'])
    if item.get('crop') or item.get('resize') or not src.lower().endswith(('.jpg', '.jpeg')):
        cmd = ['convert', src]
        if item.get('crop'):
            cmd += ['-crop', item['crop'], '+repage']
        if item.get('resize'):
            cmd += ['-resize', item['resize']]
        subprocess.run(cmd + ['-strip', '-quality', '88', dest], check=True)
    else:
        shutil.copyfile(src, dest)
    size = subprocess.run(['identify', '-format', '%w %h', dest], check=True, capture_output=True, text=True).stdout.split()
    with open(dest, 'rb') as f:
        uri = 'data:image/jpeg;base64,' + base64.b64encode(f.read()).decode('ascii')
    return uri, int(size[0]), int(size[1])


def setup_section(setup):
    if not setup:
        return ''
    parts = []
    for n, item in enumerate(setup.get('items', [])):
        if item.get('heading'):
            parts.append('      <h3>%s</h3>' % esc(item['heading']))
        if item.get('cmd'):
            cid = 'cmd%d' % n
            parts.append('      <div class="cmd"><code id="%s">%s</code><button type="button" data-copy="%s">Copy</button></div>'
                         % (cid, esc(item['cmd']), cid))
        if item.get('hint'):
            parts.append('      <p class="hint">%s</p>' % item['hint'])  # HTML from the spec
    return ('\n  <section class="group" aria-labelledby="setup-h">\n    <h2 id="setup-h">%s</h2>\n    <div class="card">\n%s\n    </div>\n  </section>\n'
            % (esc(setup.get('title', 'Install and prepare')), '\n'.join(parts)))


def gallery_section(images, img_dir):
    if not images or not images.get('items'):
        return ''
    figures = []
    for item in images['items']:
        uri, w, h = picture(item, img_dir)
        figures.append('        <figure><img src="%s" width="%d" height="%d" alt="%s" tabindex="0"><figcaption>%s</figcaption></figure>'
                       % (uri, w, h, esc(item.get('alt', '')), esc(item.get('caption', ''))))
    return ('\n  <section class="group" aria-labelledby="pics-h">\n    <h2 id="pics-h">%s</h2>\n    <div class="card">\n      <div class="gallery">\n%s\n      </div>\n    </div>\n  </section>\n'
            % (esc(images.get('title', 'What it looks like')), '\n'.join(figures)))


def main():
    parser = argparse.ArgumentParser(description='Make an owner page from a JSON spec.')
    parser.add_argument('spec')
    parser.add_argument('--out', default=os.path.join(ROOT, 'build', 'owner-pages'))
    args = parser.parse_args()
    spec = json.load(open(args.spec, encoding='utf-8'))
    page_id = spec['id']
    os.makedirs(args.out, exist_ok=True)
    out = os.path.join(args.out, page_id + '.html')
    img_dir = tempfile.mkdtemp(prefix='owner-page-')

    checks = spec.get('checks', [])
    for check in checks:  # a check's own picture, embedded like the gallery's
        if check.get('img'):
            uri, w, h = picture(check['img'], img_dir)
            check['img'] = {'uri': uri, 'w': w, 'h': h, 'alt': check['img'].get('alt', '')}
    count = len([c for c in checks if c.get('id')])
    facts = '\n'.join('      <span class="fact"><b>%s</b>%s</span>' % (esc(count if value == 'auto' else value), esc(label))
                      for value, label in spec.get('facts', []))
    data = '\n'.join([
        'const CHECKS = ' + json.dumps(checks, ensure_ascii=False, indent=1) + ';',
        'const QUESTIONS = ' + json.dumps(spec.get('questions', []), ensure_ascii=False, indent=1) + ';',
        'const GROUP_NOTES = ' + json.dumps(spec.get('groupNotes', {}), ensure_ascii=False, indent=1) + ';',
        'const SUMMARY_TITLE = ' + json.dumps(spec.get('summaryTitle', spec['title']), ensure_ascii=False) + ';',
        'const PAGE_ID = ' + json.dumps(page_id) + ';',
        'const DOC_PATH = ' + json.dumps('tests/' + page_id) + ';',
        'const LOCAL_KEY = ' + json.dumps('panero-' + page_id) + ';',
    ]).replace('</', '<\\/')  # no "</script>" inside the data

    page = open(TEMPLATE, encoding='utf-8').read()
    for key, value in [('{{TITLE}}', esc(spec['title'])), ('{{EYEBROW}}', esc(spec.get('eyebrow', ''))),
                       ('{{HEADING}}', esc(spec.get('heading', spec['title']))), ('{{LEAD}}', spec.get('lead', '')),
                       ('{{FACTS}}', facts), ('{{SETUP}}', setup_section(spec.get('setup'))),
                       ('{{GALLERY}}', gallery_section(spec.get('images'), img_dir)), ('{{DATA}}', data)]:
        page = page.replace(key, value)
    shutil.rmtree(img_dir)
    open(out, 'w', encoding='utf-8').write(page)
    print('%d checks, %d questions, %d KB' % (count, len(spec.get('questions', [])), len(page) // 1024))
    print('Open it:  xdg-open ' + out.replace(os.path.expanduser('~'), '~', 1))


if __name__ == '__main__':
    main()
