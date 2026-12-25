#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Tests an owner page made by owner-page.py in a real browser engine (WebKitGTK, under
# Xvfb), opened from the disk as the owner opens it: it starts in the local mode, the
# pictures show and enlarge, marks and notes are kept, "Save results" writes the results
# file, and "Load results" fills a fresh page from that file.
#
#   xvfb-run -a dev/scripts/owner-page-test.py build/owner-pages/<id>.html [shot.png]
#
# With shot.png, the top of the page as opened is saved there to look at.
import atexit
import json
import os
import shutil
import sys
import tempfile

# no GPU under Xvfb: WebKit draws in software
for key in ('WEBKIT_DISABLE_COMPOSITING_MODE', 'WEBKIT_DISABLE_DMABUF_RENDERER', 'LIBGL_ALWAYS_SOFTWARE'):
    os.environ.setdefault(key, '1')

import gi  # noqa: E402
gi.require_version('Gtk', '3.0')
gi.require_version('WebKit2', '4.1')
from gi.repository import GLib, Gtk, WebKit2  # noqa: E402

PAGE = os.path.abspath(sys.argv[1])
DOWNLOADS = tempfile.mkdtemp(prefix='owner-page-test-')
atexit.register(shutil.rmtree, DOWNLOADS, True)  # the saved results are only checked here
passed = failed = 0
view = None


def check(name, ok):
    global passed, failed
    print(('PASS  ' if ok else 'FAIL  ') + name)
    if ok:
        passed += 1
    else:
        failed += 1


def js(script):
    """Runs script (its last expression is the result) and returns that result, via JSON."""
    loop = GLib.MainLoop()
    out = {}

    def done(webview, result):
        try:
            out['value'] = webview.evaluate_javascript_finish(result).to_string()
        except GLib.Error as e:
            out['error'] = e.message
        loop.quit()
    view.evaluate_javascript('JSON.stringify((() => { ' + script + ' })())', -1, None, None, None, done)
    loop.run()
    if 'error' in out:
        raise RuntimeError(out['error'])
    return json.loads(out['value']) if out['value'] not in (None, 'undefined') else None


def wait(ms):
    loop = GLib.MainLoop()
    GLib.timeout_add(ms, loop.quit)
    loop.run()


def wait_status(text, ms=5000):
    """Waits until the status line contains text (reading a file is asynchronous)."""
    for _ in range(ms // 100):
        if text in js('return document.getElementById("status").textContent;'):
            return True
        wait(100)
    return False


def load(url):
    loop = GLib.MainLoop()
    handler = view.connect('load-changed', lambda v, e: e == WebKit2.LoadEvent.FINISHED and loop.quit())
    view.load_uri(url)
    loop.run()
    view.disconnect(handler)
    wait(800)


saved = []


def on_download(context, download):
    def destination(d, name):
        d.set_destination('file://' + os.path.join(DOWNLOADS, name))
        return True
    download.connect('decide-destination', destination)
    download.connect('finished', lambda d: saved.append(d.get_destination()))


def decisions_only():
    """A page with questions only: a changed answer and a note reach the file and come back."""
    wanted = js('return QUESTIONS.map(q => (q.options.find(o => o.rec) || {}).v || "");')
    chosen = js('return QUESTIONS.map(q => document.querySelector(\'input[name="\' + q.id + \'"]:checked\')?.value || "");')
    check('every recommendation is preselected (%d)' % len(wanted), wanted == chosen and '' not in wanted)
    check('no empty list of checks', js('return document.getElementById("checksSection").hidden;'))
    qid, other = js('const q = QUESTIONS[0]; return [q.id, q.options.find(o => !o.rec).v];')
    js('''const r = document.getElementById("%s-%s"); r.checked = true; r.dispatchEvent(new Event("change"));
          const note = document.getElementById("%s-note"); note.value = "only <b>this</b>"; note.dispatchEvent(new Event("input"));
          document.getElementById("saveFileBtn").click(); return true;''' % (qid, other, qid))
    for _ in range(50):
        if saved:
            break
        wait(100)
    data = json.load(open(GLib.filename_from_uri(saved[0])[0], encoding='utf-8')) if saved else {}
    answer = data.get('state', {}).get('answers', {}).get(qid)
    check('the file has the changed answer and its note', answer == {'choice': other, 'note': 'only <b>this</b>'})
    check('the summary names it as not the recommendation', '[not the recommendation] — note: only <b>this</b>' in data.get('summary', ''))
    js('localStorage.clear(); return true;')
    load('file://' + PAGE)
    js('''const dt = new DataTransfer(); dt.items.add(new File([%s], "results.json"));
          const input = document.getElementById("loadFile"); input.files = dt.files; input.dispatchEvent(new Event("change")); return true;'''
       % json.dumps(json.dumps(data)))
    wait_status('loaded')
    back = js('return [document.querySelector(\'input[name="%s"]:checked\').value, document.getElementById("%s-note").value];' % (qid, qid))
    check('Load results fills the page from the file', back == [other, 'only <b>this</b>'])
    print('owner page: %d passed, %d failed' % (passed, failed))
    return 1 if failed else 0


def main():
    global view
    context = WebKit2.WebContext.new_ephemeral()  # nothing kept on the disk, nothing from a run before
    context.connect('download-started', on_download)
    view = WebKit2.WebView.new_with_context(context)
    window = Gtk.OffscreenWindow()
    window.set_default_size(1100, 900)
    window.add(view)
    window.show_all()

    load('file://' + PAGE)
    if len(sys.argv) > 2:
        loop = GLib.MainLoop()

        def shot(webview, result):
            webview.get_snapshot_finish(result).write_to_png(sys.argv[2])
            loop.quit()
        view.get_snapshot(WebKit2.SnapshotRegion.VISIBLE, WebKit2.SnapshotOptions.NONE, None, shot)
        loop.run()
    state = js('''const b = id => !document.getElementById(id).hidden;
        const imgs = [...document.querySelectorAll(".gallery img, img.shot")];
        return { save: b("saveFileBtn"), submit: b("submitBtn"), load: b("loadBtn"),
                 checks: document.querySelectorAll(".check").length, total: CHECKS.filter(c => c.id).length,
                 questions: document.querySelectorAll("[role=radiogroup]").length, total_q: QUESTIONS.length,
                 imgs: imgs.length, gallery: document.querySelectorAll(".gallery img").length,
                 rowImgs: CHECKS.filter(c => c.img).length, shown: imgs.filter(i => i.complete && i.naturalWidth > 0).length,
                 status: document.getElementById("status").textContent };''')
    check('opened from the disk: Save results shown, Submit hidden', state['save'] and not state['submit'] and state['load'])
    check('every check has a row (%d)' % state['total'], state['checks'] == state['total'] and state['total'] + state['total_q'] > 0)
    check('every question has a card (%d)' % state['total_q'], state['questions'] == state['total_q'])
    check('the pictures show (%d of %d)' % (state['shown'], state['imgs']), state['shown'] == state['imgs'] == state['gallery'] + state['rowImgs'])
    check('the status says how to finish', 'Save results' in state['status'])

    if state['gallery']:
        opened = js('document.querySelector(".gallery img").click(); return document.getElementById("zoom").open;')
        closed = js('document.getElementById("zoom").click(); return !document.getElementById("zoom").open;')
        check('a picture enlarges and closes again', opened and closed)

    # a check with its own picture: Accept / Reject / Skip, and "accepted" in the summary
    shot = js('''const c = CHECKS.find(c => c.id && c.img); if (!c) return null;
        const row = document.querySelector('.verdict[data-id="' + c.id + '"]');
        const img = row.parentElement.querySelector("img.shot");
        const labels = [...row.querySelectorAll("button")].map(b => b.textContent);
        row.querySelector('button[data-v="works"]').click();
        const line = summary().split("\\n").find(l => l.startsWith(c.id + " "));
        row.querySelector('button[data-v="works"]').click();
        return { id: c.id, labels: labels.join("|"), shown: !!img && img.complete && img.naturalWidth > 0, line: line };''')
    if shot:
        check('a check with a picture shows it, Accept / Reject / Skip (%s)' % shot['id'],
              shot['shown'] and shot['labels'] == 'Accept|Reject|Skip')
        check('… and the summary says "accepted"', shot['line'].endswith(': accepted'))

    if not state['total']:
        return decisions_only()

    # two checks without a picture if there are (their Problem reads "PROBLEM" in the summary)
    first, second = js('''const plain = CHECKS.filter(c => c.id && !c.img).map(c => c.id);
        const ids = plain.length >= 2 ? plain : CHECKS.filter(c => c.id).map(c => c.id); return [ids[0], ids[1]];''')
    q = js('const q = QUESTIONS[0]; return q ? [q.id, q.options[q.options.length - 1].v] : null;')
    js('''document.querySelector('.verdict[data-id="%s"] button[data-v="works"]').click();
          document.querySelector('.verdict[data-id="%s"] button[data-v="problem"]').click();
          const note = document.getElementById("%s-note"); note.value = "the list <b>flickers</b>"; note.dispatchEvent(new Event("input"));
          %s
          document.getElementById("general").value = "all fine"; document.getElementById("general").dispatchEvent(new Event("input"));
          return true;''' % (first, second, second,
                             ('const r = document.getElementById("%s-%s"); r.checked = true; r.dispatchEvent(new Event("change"));' % (q[0], q[1])) if q else ''))
    count = js('return document.getElementById("checkCount").textContent;')
    check('the count follows the marks (%s)' % count.strip(), '2 of' in count and '1 with problems' in count)

    js('document.getElementById("saveFileBtn").click(); return true;')
    for _ in range(50):
        if saved:
            break
        wait(100)
    check('Save results writes a file', len(saved) == 1)
    data = {}
    if saved:
        path = GLib.filename_from_uri(saved[0])[0]
        data = json.load(open(path, encoding='utf-8'))
        page_id = js('return PAGE_ID;')
        check('the file is named after the page (%s)' % os.path.basename(path), os.path.basename(path) == page_id + '-results.json')
        st = data.get('state', {})
        ok = (data.get('page') == page_id and st['checks'][first]['verdict'] == 'works'
              and st['checks'][second] == {'verdict': 'problem', 'note': 'the list <b>flickers</b>'}
              and st.get('general') == 'all fine' and (not q or st['answers'][q[0]]['choice'] == q[1]))
        check('the file has the marks, the note, the answer and the notes', ok)
        # a rejected picture check reads "REJECTED", a plain check's problem "PROBLEM"
        summary_text = data.get('summary', '')
        check('the file has the readable summary', ('PROBLEM' in summary_text or 'REJECTED' in summary_text) and data.get('savedAt'))

    # a fresh page (nothing kept in this browser) filled from the file
    js('localStorage.clear(); return true;')
    load('file://' + PAGE)
    empty = js('return document.querySelectorAll(\'.verdict button[aria-pressed="true"]\').length;')
    check('a fresh page starts empty', empty == 0)
    if data:
        text = json.dumps(data)
        js('''const dt = new DataTransfer(); dt.items.add(new File([%s], "results.json", { type: "application/json" }));
              const input = document.getElementById("loadFile"); input.files = dt.files; input.dispatchEvent(new Event("change"));
              return true;''' % json.dumps(text))
        wait_status('loaded')
        back = js('''return { v: document.querySelector('.verdict[data-id="%s"] button[aria-pressed="true"]')?.dataset.v || "",
                              note: document.getElementById("%s-note").value, general: document.getElementById("general").value,
                              status: document.getElementById("status").textContent };''' % (second, second))
        check('Load results fills the page from the file', back['v'] == 'problem' and back['note'] == 'the list <b>flickers</b>'
              and back['general'] == 'all fine' and 'loaded' in back['status'])
        other = dict(data, page='another-page')
        js('''const dt = new DataTransfer(); dt.items.add(new File([%s], "x.json"));
              const input = document.getElementById("loadFile"); input.files = dt.files; input.dispatchEvent(new Event("change"));
              return true;''' % json.dumps(json.dumps(other)))
        check('a file of another page is refused', wait_status('another page'))

    print('owner page: %d passed, %d failed' % (passed, failed))
    return 1 if failed else 0


sys.exit(main())
