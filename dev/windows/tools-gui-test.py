# SPDX-FileCopyrightText: 2026 Panero contributors
# SPDX-License-Identifier: GPL-2.0-or-later
"""The tools and the one running Panero on Windows (D-077).

- A second start with a folder opens it in the Panero that runs, and ends.
- "Panero Photos", "PDF", "Player" and "Text" open a file in a window of their own, with their
  own place on the taskbar: in the Panero that runs, which stays, and without one in a
  process of their own, which ends with the window.
- F4 opens Panero Text; a changed text is saved into the file.
- Enter opens a file in the program that Windows has for it.
- Send by E-mail says that no mail program is set up.
- Quick Settings › Dark, Restart: Panero ends and starts again, dark, with its folders.

Only files in --work are touched. Run through launch-test.ps1 on a disposable runner, or
through vm-gui-test.ps1 on the developer VM."""
import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import time
import wave
from pathlib import Path

import psutil
import win32api
import win32gui
from PIL import Image, ImageDraw, ImageGrab
from pywinauto import Desktop, keyboard
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fgguard  # noqa: E402
fgguard.install()

sys.stdout.reconfigure(encoding='utf-8', errors='replace')
ap = argparse.ArgumentParser()
ap.add_argument('--out', required=True)
ap.add_argument('--vm', action='store_true')
ap.add_argument('--work', default=r'C:\pt\tools')
args = ap.parse_args()
OUT = Path(args.out)
OUT.mkdir(parents=True, exist_ok=True)
EXE = Path(os.environ['PANERO_EXE'])
WORK = Path(args.work).resolve()
LEFT, RIGHT, OTHER = WORK / 'left', WORK / 'right', WORK / 'Größe & more'
results = []


def record(check, ok, note='', info=False):
    status = 'PASS' if ok else ('NOTE' if info else 'FAIL')
    results.append((status, check, note))
    print(f'{status}  {check}' + (f' ({note})' if note else ''), flush=True)


def shot(name):
    ImageGrab.grab().save(OUT / f'{name}.png')


def keys(seq, pause=0.5):
    keyboard.send_keys(seq, pause=0.04, with_spaces=True)
    time.sleep(pause)


def wait_for(cond, timeout=15.0):
    end = time.time() + timeout
    while time.time() < end:
        try:
            found = cond()
            if found:
                return found
        except Exception:  # noqa: BLE001  (a window vanished)
            pass
        time.sleep(0.3)
    return None


def pdf_bytes():
    """One page with a word on it."""
    stream = b'BT /F1 48 Tf 100 700 Td (Panero) Tj ET'
    objects = [b'<</Type/Catalog/Pages 2 0 R>>', b'<</Type/Pages/Kids[3 0 R]/Count 1>>',
               b'<</Type/Page/Parent 2 0 R/MediaBox[0 0 595 842]/Contents 4 0 R/Resources<</Font<</F1 5 0 R>>>>>>',
               b'<</Length %d>>stream\n%s\nendstream' % (len(stream), stream),
               b'<</Type/Font/Subtype/Type1/BaseFont/Helvetica>>']
    out, places = b'%PDF-1.4\n', []
    for i, body in enumerate(objects):
        places.append(len(out))
        out += b'%d 0 obj%s\nendobj\n' % (i + 1, body)
    table = len(out)
    out += b'xref\n0 6\n0000000000 65535 f \n' + b''.join(b'%010d 00000 n \n' % p for p in places)
    return out + b'trailer<</Size 6/Root 1 0 R>>\nstartxref\n%d\n%%%%EOF\n' % table


# ---- disposable files
shutil.rmtree(WORK, ignore_errors=True)
for folder in (LEFT, RIGHT, OTHER):
    folder.mkdir(parents=True)
img = Image.new('RGB', (1600, 1000), (30, 58, 138))
ImageDraw.Draw(img).rectangle((200, 300, 1400, 700), fill=(245, 158, 11))
img.save(LEFT / 'photo.jpg', quality=85)
(LEFT / 'paper.pdf').write_bytes(pdf_bytes())
with wave.open(str(LEFT / 'sound.wav'), 'wb') as w:
    w.setnchannels(1)
    w.setsampwidth(2)
    w.setframerate(22050)
    w.writeframes(b''.join(struct.pack('<h', (i * 37) % 16000 - 8000) for i in range(22050 * 20)))
FILES = Path(__file__).resolve().parent / 'test-files'  # four colours: red, green, blue, yellow
for name in ('photo.heic', 'photo.avif', 'film.mp4'):
    shutil.copy(FILES / name, OTHER / name)
(LEFT / 'words.txt').write_bytes(b'first line\r\nsecond line\r\n')

env = dict(os.environ)
if 'PANERO_CLEAN_PATH' in os.environ:
    env['PATH'] = os.environ['PANERO_CLEAN_PATH']
env['QT_FORCE_STDERR_LOGGING'] = '1'


def start(program, arguments, name):
    log = open(OUT / f'stderr-{name}.txt', 'w')
    return subprocess.Popen([str(program)] + arguments, env=env, stdout=log, stderr=log, cwd=str(WORK))


def panero_windows():
    """(pid, window) of every big Panero window."""
    found = []
    ours = {p.pid for p in psutil.process_iter(['name']) if p.info['name'] == 'panero.exe'}
    for w in Desktop(backend='uia').windows():
        try:
            if w.process_id() in ours and w.is_visible() and w.rectangle().width() > 400:
                found.append((w.process_id(), w))
        except Exception:  # noqa: BLE001
            pass
    return found


def window_named(text):
    for pid, w in panero_windows():
        if text in w.window_text():
            return pid, w
    return None


def taskbar_id(handle):
    """The window's AppUserModelID."""
    try:
        import pythoncom
        from win32com.propsys import propsys, pscon
        store = propsys.SHGetPropertyStoreForWindow(handle, propsys.IID_IPropertyStore)
        value = store.GetValue(pscon.PKEY_AppUserModel_ID).GetValue()
        del store
        pythoncom.CoFreeUnusedLibraries()
        return value or ''
    except Exception as e:  # noqa: BLE001
        return f'not read: {e}'


# ---- one Panero
main = start(EXE, [f'--left={LEFT}', f'--right={RIGHT}'], 'main')
win = wait_for(lambda: next((w for pid, w in panero_windows() if pid == main.pid), None), 60)
record('Panero starts', bool(win), win.window_text() if win else f'exit code {main.poll()}')
if not win:
    shot('no-window')
    sys.exit(1)
time.sleep(2)
shot('1-panero')
second = start(EXE, [str(OTHER)], 'second')
try:
    code = second.wait(20)
except subprocess.TimeoutExpired:
    code = None
record('A second start with a folder ends by itself', code == 0, f'exit code {code}')
shown = wait_for(lambda: 'Größe & more' in win.window_text(), 10)
record('… and the Panero that runs shows the folder', bool(shown), f'title "{win.window_text()}"')
shot('2-second-start')
count = len([p for p in psutil.process_iter(['name']) if p.info['name'] == 'panero.exe'])
record('One Panero runs', count == 1, f'{count} panero.exe')
if second.poll() is None:
    second.kill()

# ---- the tools, as "Open with" starts them
TOOLS = (('photos', 'photo.jpg', 'NorbCraft.Panero.Photos'), ('pdf', 'paper.pdf', 'NorbCraft.Panero.PDF'),
         ('player', 'sound.wav', 'NorbCraft.Panero.Player'), ('text', 'words.txt', 'NorbCraft.Panero.Text'))


def tool_opens(tool, file, app_id, panero):
    """Opens @p file with the tool's program; @p panero is the process that runs already, or None."""
    name = tool if panero else f'{tool} alone'
    launcher = start(EXE.parent / f'panero-{tool}.exe', [str(LEFT / file)], name.replace(' ', '-'))
    found = wait_for(lambda: window_named(file), 40)
    record(f'{name}: panero-{tool}.exe opens {file} in a window', bool(found),
           '' if found else f'windows: {[w.window_text() for _, w in panero_windows()]}')
    if not found:
        shot(f'3-{name}-missing')
        return
    pid, window = found
    if panero:
        left = wait_for(lambda: launcher.poll() is not None, 10)
        record(f'{name}: in the Panero that runs', bool(left) and pid == panero.pid,
               f'process {pid}, Panero {panero.pid}, launcher ended {launcher.poll()}')
    time.sleep(2.5)
    shot(f'3-{name}')
    seen = taskbar_id(window.handle)
    record(f'{name}: its own place on the taskbar', seen == app_id, seen, info=seen.startswith('not read'))
    left, top, right, bottom = win32gui.GetWindowRect(window.handle)
    area = win32api.GetMonitorInfo(win32api.MonitorFromWindow(window.handle))['Work']
    # (the frame's invisible border, 7 or 8 pixels, may lie outside)
    record(f'{name}: the whole window is on the screen', left >= area[0] - 9 and top >= area[1] and right <= area[2] + 9 and bottom <= area[3] + 9,
           f'window {(left, top, right, bottom)}, free screen {area}')
    if tool == 'text' and panero:
        window.set_focus()
        keys('^{HOME}', 0.3)
        keys('typed ', 0.5)
        keys('^s', 1.5)
        shot('4-text-saved')
        text = (LEFT / file).read_bytes()
        record('Text: Ctrl+S writes the file, its line ends stay', text == b'typed first line\r\nsecond line\r\n', repr(text))
    window.close()
    if panero:
        gone = wait_for(lambda: not window_named(file), 10)
        record(f'{name}: the window closes, Panero stays', bool(gone) and psutil.pid_exists(panero.pid))
        return
    ended = wait_for(lambda: not psutil.pid_exists(pid), 15)
    record(f'{name}: the process ends with its window', bool(ended))
    if not ended:
        shot(f'5-{name}-still-there')
        psutil.Process(pid).kill()


for tool, file, app_id in TOOLS:
    tool_opens(tool, file, app_id, main)

# ---- an iPhone's photo, an AVIF photo and a video: are they really drawn?
def drawn(area, share=0.03):
    """The four colours that cover at least this share of the area of the screen."""
    picture = ImageGrab.grab(bbox=area).convert('RGB').reduce(4)
    pixels = list(picture.getdata())
    wanted = {'red': (224, 32, 32), 'green': (32, 176, 32), 'blue': (32, 64, 224), 'yellow': (240, 224, 32)}
    return [n for n, c in wanted.items() if sum(1 for p in pixels if all(abs(a - b) < 40 for a, b in zip(p, c))) > len(pixels) * share]


for tool, file in (('photos', 'photo.heic'), ('photos', 'photo.avif'), ('player', 'film.mp4')):
    start(EXE.parent / f'panero-{tool}.exe', [str(OTHER / file)], file)
    found = wait_for(lambda: window_named(file), 40)
    seen = wait_for(lambda: len(drawn(win32gui.GetWindowRect(found[1].handle))) == 4, 15) if found else False
    shot(f'3-{file}')
    record(f'{file} shows its picture', bool(seen), '' if seen else f'window: {bool(found)}, colours: {drawn(win32gui.GetWindowRect(found[1].handle)) if found else []}')
    if found:
        found[1].close()
        wait_for(lambda: not window_named(file), 10)

# ---- Thumbnails: Panero draws them itself (KDE's thumbnail programs do not exist on Windows)
win.set_focus()
start(EXE, [str(OTHER)], 'thumbnails').wait(20)
wait_for(lambda: OTHER.name in win.window_text(), 10)
win.set_focus()
keys('+%t', 1.0)


def panel_area():
    r = win.rectangle()
    return (r.left + r.width() // 5, r.top + 120, r.right, r.bottom - 60)  # without the sidebar and the bars


seen = wait_for(lambda: all(n in drawn(panel_area(), 0.002) for n in ('red', 'green', 'yellow')), 20)
time.sleep(1)
shot('6-thumbnails')
record('The Thumbnails view shows the pictures', bool(seen), f'colours: {drawn(panel_area(), 0.002)}')
keys('+%d', 1.0)

# ---- F4 in Panero
win.set_focus()
second = start(EXE, [str(LEFT)], 'third')
second.wait(20)
wait_for(lambda: 'left' in win.window_text(), 10)
win.set_focus()
keys('{END}', 0.4)   # words.txt is the last one
keys('{F4}', 1.0)
found = wait_for(lambda: window_named('words.txt'), 30)
time.sleep(1.5)
shot('6-f4')
record('F4 opens the file in Panero Text', bool(found), '' if found else f'windows: {[w.window_text() for _, w in panero_windows()]}')
if found:
    found[1].close()
    time.sleep(1)

# ---- Enter: Windows' own program for the file (Notepad here), no window of Panero's
def editors():
    return [p for p in psutil.process_iter(['name', 'cmdline']) if (p.info['name'] or '').lower() == 'notepad.exe']


win.set_focus()
known = {p.pid for p in editors()}
count = len(panero_windows())
keys('{END}', 0.4)
keys('{ENTER}', 1.0)
opened = wait_for(lambda: [p for p in editors() if p.pid not in known], 20)
time.sleep(1)
shot('7-enter')
record("Enter opens the text in Windows' program", bool(opened) and len(panero_windows()) == count,
       f'{len(opened or [])} Notepad; windows of Panero: {[w.window_text() for _, w in panero_windows()]}')
for p in opened or []:
    p.kill()
time.sleep(1)


def click_named(name, kinds=('Button', 'MenuItem', 'SplitButton', 'CheckBox', 'RadioButton')):
    for w in Desktop(backend='uia').windows(process=main.pid):
        try:
            for c in w.descendants():
                if c.window_text().replace('&', '') == name and c.element_info.control_type in kinds and c.is_visible():
                    c.click_input()
                    time.sleep(1.2)
                    return True
        except Exception:  # noqa: BLE001
            pass
    return False


# ---- Send by E-mail: no mail program is set up here, and Panero says so
win.set_focus()
keys('{END}', 0.4)
keys('{VK_APPS}', 2.0)
asked = click_named('Panero Menu') and click_named('Send by E-mail…')
told = wait_for(lambda: any('No mail program here' in t.window_text() for w in Desktop(backend='uia').windows(process=main.pid)
                            for t in w.descendants(control_type='Text')), 10)
shot('8-send')
record('Send by E-mail without a mail program says so', bool(asked and told), f'asked: {asked}')
keys('{ESC}', 0.8)

# ---- a checksum, calculated by Panero itself (there is no md5sum on Windows)
def text_of(what, seconds=15):
    """The first text in Panero's windows that contains @p what."""
    def look():
        for w in Desktop(backend='uia').windows(process=main.pid):
            try:
                for t in w.descendants():
                    for text in (t.window_text(), t.legacy_properties().get('Value') or ''):
                        if what in text:
                            return text
            except Exception:  # noqa: BLE001
                pass
        return None
    return wait_for(look, seconds)


import hashlib  # noqa: E402
win.set_focus()
keys('{END}', 0.4)
asked = click_named('Menu') and click_named('Tools') and click_named('Create Checksum…')
digests = {n: hashlib.new(n, (LEFT / 'words.txt').read_bytes()).hexdigest() for n in ('md5', 'sha1', 'sha256')}
found = text_of('Checksums of “words.txt”') and next((n for n, d in digests.items() if text_of(d, 5)), None)
shot('8-checksum')
record('Create Checksum calculates it', bool(asked and found), f'asked: {asked}, method: {found}')
keys('{ESC}', 0.8)

# ---- a shared folder: this computer's own drive as "\\\\localhost\\C$" (an administrator may open it)
share = '\\\\localhost\\' + str(LEFT).replace(':', '$')
win.set_focus()
keys('^n', 1.5)
keys(share, 0.5)
shot('8-share-asked')
keys('{ENTER}', 1.0)
if os.path.isdir(share):
    name = f'{share.split(chr(92))[3]} (' + chr(92) * 2 + 'localhost)'  # as Explorer names it
    there = text_of(name, 20)
    time.sleep(3)
    shot('8-share')
    record('Open Network Path opens a shared folder, with its name', bool(there) and LEFT.name in win.window_text(),
           f'title: {win.window_text()}, looked for: {name}')
    spaces = [t.window_text() for t in win.descendants(control_type='Text') if re.search(r'[0-9] .*free$', t.window_text())]
    record('… and its free space', len(spaces) == 2, str(spaces))
    tree = [t.window_text() for t in win.descendants(control_type='TreeItem')]
    record('… and its folders in the tree', LEFT.name in tree, str(tree[:20]))
    win.set_focus()
    start(EXE, [str(LEFT)], 'back').wait(20)
else:
    told = text_of('cannot open', 30)
    shot('8-share')
    record('Open Network Path says when it cannot', bool(told), f'the share cannot be opened here: {share}')
    keys('{ESC}', 0.8)
    keys('{ESC}', 0.8)

# ---- a look that needs a restart
win.set_focus()
asked = click_named('Quick Settings') and click_named('Dark')
shot('9-dark-asked')
r = win.rectangle()
grey = list(ImageGrab.grab(bbox=(r.left, r.top, r.right, r.bottom)).convert('L').getdata())
white = sum(1 for v in grey if v > 235) / len(grey)
record('Dark reaches the whole window at once', bool(asked) and white < 0.05, f'white {white:.3f}')
asked = asked and click_named('Restart')
gone = wait_for(lambda: main.poll() is not None, 30)
again = wait_for(lambda: next(((pid, w) for pid, w in panero_windows() if pid != main.pid), None), 60) if gone else None
time.sleep(4)
shot('10-dark-restarted')
record('Restart: Panero ends and starts again', bool(asked and again), f'asked: {asked}, ended: {bool(gone)}, window: {bool(again)}')
if again:
    record('… with the folder it had', 'left' in again[1].window_text(), again[1].window_text())
    r = again[1].rectangle()
    bar = ImageGrab.grab(bbox=(r.left + 20, r.top + 45, r.left + int(r.width() * 0.7), r.top + 100)).convert('L')
    px = list(bar.getdata())
    light = sum(1 for v in px if v > 170) / len(px)
    record('… dark, with light icons on the toolbar', sorted(px)[len(px) // 2] < 80 and light > 0.004,  # (thin lines: 0.007)
           f'middle {sorted(px)[len(px) // 2]}, light {light:.3f}')
    title = sorted(ImageGrab.grab(bbox=(r.left + int(r.width() * 0.3), r.top + 4, r.left + int(r.width() * 0.6), r.top + 24)).convert('L').getdata())
    record('… and a dark title bar', title[len(title) // 2] < 80, f'middle {title[len(title) // 2]}')
    win = again[1]
    main = psutil.Process(again[0])

# ---- the end, and the tools without a Panero that runs
win.set_focus()
win.close()
try:
    main.wait(20)
    record('Panero ends', True)
except (subprocess.TimeoutExpired, psutil.TimeoutExpired):
    shot('11-still-running')
    record('Panero ends', False)
    main.kill()
    time.sleep(2)
for tool, file, app_id in TOOLS:
    tool_opens(tool, file, app_id, None)

md = '| Check | Result | Note |\n|---|---|---|\n' + ''.join(f'| {c} | {s} | {n} |\n' for s, c, n in results)
(OUT / 'tools-results.md').write_text(md, encoding='utf-8')
if os.environ.get('GITHUB_STEP_SUMMARY'):
    with open(os.environ['GITHUB_STEP_SUMMARY'], 'a', encoding='utf-8') as f:
        f.write('## Panero Windows: the tools, one Panero\n\n' + md)
failed = [c for s, c, _ in results if s == 'FAIL']
print(f'{len(results)} checks, {len(failed)} failed')
sys.exit(1 if failed else 0)
