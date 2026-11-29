# Next steps: finish 0.1.1, then the image viewer (0.2.0)

Written 2026-11-29 for the next session (a different model may continue).
Read `AGENTS.md` first (rules), then this file. The decisions behind every
item are in `dev/DECISIONS.md` **D-024** (0.1.1) and **D-023** (viewer).
Linux only this round (owner, 2026-11-28): do not work on Windows until the
owner asks; Windows CI may run, but do not chase Windows-only failures.

## 1. Where things stand

| Branch | State | Content |
|---|---|---|
| `feature/0.1.1` | base, pushed (83d8f929e + this file) | Phase 19 fixes: cloud reconnect at start, Quick View for local cloud files, panel frame, full path, Thumbnails switch removed from Quick Settings, dialog border, portal drag asynchronous |
| `feature/0.1.1-look` | done, pushed, Linux CI green | Inter + Papirus bundled (pinned, SHA-256), look kept under qt5ct/platform themes, tabs on top always + "+", other panel's folder button/keys in the path bar, Quick View eye icon, drive button icon size/text setting, hidden files faded, `gui-look-test.sh`, `gui-qt5ct-test.sh`, test-deb checks |
| `feature/0.1.1-panel` | done, pushed, Linux + Windows CI green | Right-click menu cleanup (links only in the File menu, no "Delete permanently" in the menu, Shift+Del asks then deletes), F-key bar B (icons, no Quit), one-panel mode with its own bar, Sort button for thumbnail view, `gui-panel-test.sh` |
| `feature/0.1.1-help` | done, pushed, Linux + Windows CI green | F1 shortcut overview, What's New (`app/panero-whatsnew.md`), Report a Problem, settings export/import, `gui-help-test.sh`, unit tests `panerowhatsnewtest`, `panerosettingsarchivetest` |
| `feature/image-viewer` | spec only, no code | `dev/IMAGE-VIEWER-PLAN.md`, `dev/handoff/IMAGE-VIEWER-START.md`, `dev/handoff/image-viewer/` |

None of the three helper branches is merged into `feature/0.1.1` yet. The
helper reports are summarised in section 3 (expected conflicts).

## 2. Working style (to save usage)

- Work **sequentially in one session**; do not start parallel helper agents
  (three parallel helpers used the 5-hour limit twice).
- Pipe build and test output through `tail`/`grep`; run long tests (window
  tests, `build-deb.sh`, `test-deb.sh`) in the background and wait for the
  notification instead of polling.
- Keep `dev/PLAN.md` and `dev/LOG.md` current after every step, commit and
  push (`[skip ci]` for docs-only commits).
- Commit messages end with
  `Co-Authored-By: <model> <noreply@anthropic.com>`; PR bodies end with
  `🤖 Generated with [Claude Code](https://claude.com/claude-code)`.

## 3. Step 1: merge the helper branches into `feature/0.1.1`

```bash
git switch feature/0.1.1 && git pull --ff-only
git merge --no-ff origin/feature/0.1.1-look   -m "Merge 0.1.1 look (D-024)"
git merge --no-ff origin/feature/0.1.1-panel  -m "Merge 0.1.1 panel (D-024)"
git merge --no-ff origin/feature/0.1.1-help   -m "Merge 0.1.1 help (D-024)"
```

Expected conflicts and how to resolve them (keep **both** sides' features):

- `app/paneroui.rc`: every branch bumped the gui `version` 34 → 35. Result:
  **36**, with the menu/toolbar entries of all three branches (help: Help
  menu is Panero's own with `noMerge`, Settings menu gains Export/Import
  Settings; panel: F-key bar, Sort; look: Quick View eye icon after a
  separator, other-panel button). Bumping the version makes existing users
  get the new menus and toolbars.
- `app/kractions.cpp`: keep the panel branch's actions and the help branch's
  `PaneroHelp::setupActions(...)` call.
- `app/Panel/listpanel.cpp`: look (tabs on top, other-panel button) and
  panel (one-panel mode, Sort button) both touch it; keep both. Check that
  the tab bar is still on top in one-panel mode.
- `app/CMakeLists.txt`, `autotests/CMakeLists.txt`, `app/resources.qrc`,
  `app/main.cpp`: additive; keep all lines.
- `USER-GUIDE.md`: keep all new sections; put them in a sensible order.
- `dev/scripts/gui-*.sh`: window coordinates changed with the tabs on top
  (look fixed `gui-dialog-test.sh`); if a test from the panel/help branch
  clicks by position, re-check it after the merge.

After the merge:

- **What's New in window tests**: a profile without "Last Version Seen"
  now gets the What's New window at start, which can block window tests.
  `dev/scripts/dev-seed-config.sh` already writes the version; the new
  scripts from the look and panel branches (`gui-look-test.sh`,
  `gui-qt5ct-test.sh`, `gui-panel-test.sh`) must either use the seed or set
  `PANERO_NO_WHATS_NEW=1`. Check every `gui-*.sh` for this.
- **KIO socket path length**: from a deep checkout (e.g. a worktree), KIO's
  sockets fail. The help and panel scripts use a short `mktemp -d` runtime
  folder (`XDG_RUNTIME_DIR`); use the same pattern in any script that fails
  with socket errors.

## 4. Step 2: the owner's new fix: delete question defaults to Cancel

Owner (2026-11-29): "when I want to delete, the yes is selected. so if I
press delete and then enter, it is deleted." Wanted: the delete
confirmation opens with **Cancel** as the default button, so Del + Enter
does nothing.

Where: `app/Panel/panelfunc.cpp` (after the merge; the panel branch changed
the delete code). Krusader uses `KMessageBox::warningContinueCancelList`
with the Continue ("Delete" / "Move to Trash") button as default (comment
"i'm using continue and not yes/no because the yes/no has cancel as
default button"). Fix: pass `KMessageBox::Dangerous`, which makes Cancel
the default:

```cpp
KMessageBox::warningContinueCancelList(krMainWindow, s, files, i18n("Warning"), b,
                                       KStandardGuiItem::cancel(), QString(),
                                       KMessageBox::Notify | KMessageBox::Dangerous)
```

Apply it to every delete confirmation: the main one (Trash and permanent
delete, Shift+Del), the virtual-items one ("delete these virtual items"),
and the "folder is not empty" `warningYesNoCancel` (Dangerous → No/Cancel
default). Search `panelfunc.cpp` and `app/FileSystem/` for other
`KMessageBox::warning*` calls about deleting. Update the comment. Add a
check to `gui-fileops-test.sh` (or `gui-panel-test.sh`): select a file, press
Delete, press Enter → the file is still there and the dialog is closed;
then Delete, press Tab/Left to the Delete button (or Alt+D), Enter → gone
(in the temporary test folder only). Add a line to the 0.1.1 notes and to
`app/panero-whatsnew.md`.

## 5. Step 3: build and test (Linux)

The build needs the pinned icon themes and font (no network inside CMake):

```bash
dev/scripts/fetch-win11-icons.sh build/themes
dev/scripts/fetch-papirus-icons.sh build/themes      # -> build/themes/icons/{Papirus,Papirus-Dark}
dev/scripts/fetch-inter-font.sh build/fonts-dl         # -> build/fonts-dl/fonts
cmake -S . -B build -G Ninja -DBUILD_TESTING=ON \
  -DPANERO_ICON_THEMES_DIR=$PWD/build/themes/icons -DPANERO_FONTS_DIR=$PWD/build/fonts-dl/fonts
ninja -C build 2>&1 | grep -E "error|FAILED|^ninja:" | tail -30
(cd build && QT_QPA_PLATFORM=offscreen ctest --output-on-failure 2>&1 | tail -20)
```

(Check the scripts' usage lines for the exact output folders; if `build/`
already has a CMake cache pointing at the old scratchpad, reconfigure with
the paths above.)

Then all window tests under Xvfb (each script prints PASS/FAIL counts and
uses a temporary HOME/XDG; never the owner's real config):

`gui-settings-test.sh`, `gui-quickview-test.sh`, `gui-fileops-test.sh`,
`gui-jobs-test.sh`, `gui-dialog-test.sh`, `gui-rename-test.sh`,
`gui-cloud-test.sh`, `gui-cloud-freeze-test.sh`, `gui-cloud-restart-test.sh`,
`gui-look-test.sh`, `gui-qt5ct-test.sh` (Docker), `gui-panel-test.sh`,
`gui-help-test.sh`, plus `dev/scripts/cloud-security-test.sh`.

Fix what fails; record the counts in `dev/LOG.md`. Push `feature/0.1.1`;
Linux CI must be green.

## 6. Step 4: test package for the owner

```bash
DEB_VERSION_OVERRIDE=0.1.1~test.1-1 dev/scripts/build-deb.sh   # see its --help
dev/scripts/test-deb.sh <the .deb>                              # lintian, install, upgrade, removal
cp <the .deb> ~/Downloads/
```

Tell the owner what to check by hand: **drag & drop from Panero into the Zen
browser with a OneDrive file** (diagnostic page
`~/Downloads/panero-drop-test.html`; it needs `files: 1` and `read: OK`),
the look on Linux Mint, tabs, one-panel mode, F1, What's New, the delete
default. If the OneDrive drop still arrives only as `text/x-moz-url`, look
at Panero's terminal output (every portal failure is logged with
qWarning by `app/Panel/paneroportaldrag.cpp`).

## 7. Step 5: release 0.1.1

1. Version: `CMakeLists.txt` `set(VERSION "0.1.1")`, `debian/changelog` new
   entry `panero (0.1.1-1) noble` with the changes,
   `app/io.github.norbcraft.panero.metainfo.xml` `<release version="0.1.1"
   date="...">`. The release workflow maps tag `v0.1.1` → Debian `0.1.1-1`
   and makes it a normal (not pre-) release, because the version has no
   "preview".
2. `app/panero-whatsnew.md`: the 0.1.1 section must match what was merged
   (the help helper wrote it before the other branches were merged).
3. Release notes `dev/release-notes/v0.1.1.md` in the style of
   `v0.1.0-preview.13.md`: what is new, the owner's findings fixed, install,
   tested. Linux first. **Windows**: see open question 3 below.
4. `dev/PLAN.md` Phase 19 ticked, `dev/LOG.md`, then PR `feature/0.1.1` →
   `main` on `NorbCraft/panero`, wait for CI, merge, tag `v0.1.1` on the
   merge commit, push the tag; `.github/workflows/release.yml` builds and
   publishes. Download the assets, verify `SHA256SUMS`, copy the .deb to
   `~/Downloads`.

## 8. Step 6: image viewer (0.2.0)

After 0.1.1 is released: `git switch feature/image-viewer && git merge
origin/main`, then follow `dev/handoff/IMAGE-VIEWER-START.md` and
`dev/IMAGE-VIEWER-PLAN.md` (phase 18 in `dev/PLAN.md`). These documents
are self-contained; D-023 holds the owner's answers. Nothing is implemented
yet.

## 9. Open questions for the owner (ask, do not assume)

1. **apt repository** (D-024 Q14): needs GitHub Pages on `NorbCraft/panero`
   and a signing key stored as a repository secret, with an offline backup
   kept by the owner. Do not set it up before the owner says yes.
2. Delete the old branch `plan/image-viewer` (superseded by
   `feature/image-viewer`)? Unanswered.
3. 0.1.1 is a Linux round; `release.yml` still builds and attaches the
   Windows ZIP and installer. Ship them (built and auto-tested only, not
   checked by hand) or leave Windows at preview 13? If unanswered at release
   time: ask.

## 10. Cleanup (after the owner confirms drag & drop works)

- Delete `~/Downloads/panero-drop-test.html`.
- Remove finished agent worktrees under `.claude/worktrees/` with
  `git worktree remove <path>` (the branches stay on GitHub).
- Never commit the untracked `docs/windows preview build response` or
  `docs/prompts_history.md`.
