# Next steps: finish 0.1.1, then the image viewer (0.2.0)

Written 2026-11-29 for the next session (a different model may continue).
Read `AGENTS.md` first (rules), then this file. The decisions behind every
item are in `dev/DECISIONS.md` **D-024** (0.1.1) and **D-023** (viewer).
Linux only this round (owner, 2026-11-28): do not work on Windows until the
owner asks; Windows CI may run, but do not chase Windows-only failures.

Steps 1–5 are complete. [Panero 0.1.1](https://github.com/NorbCraft/panero/releases/tag/v0.1.1)
is published, and the verified release package is in Downloads. The Zen
diagnostic showed URL delivery with zero readable files. Continue with
the image viewer in step 6. See `dev/PLAN.md` and `dev/LOG.md` for the
latest status and test results.

## 1. Starting point before step 1

| Branch | State | Content |
|---|---|---|
| `feature/0.1.1` | base, pushed (83d8f929e + this file) | Phase 19 fixes: cloud reconnect at start, Quick View for local cloud files, panel frame, full path, Thumbnails switch removed from Quick Settings, dialog border, portal drag asynchronous |
| `feature/0.1.1-look` | done, pushed, Linux CI green | Inter + Papirus bundled (pinned, SHA-256), look kept under qt5ct/platform themes, tabs on top always + "+", other panel's folder button/keys in the path bar, Quick View eye icon, drive button icon size/text setting, hidden files faded, `gui-look-test.sh`, `gui-qt5ct-test.sh`, test-deb checks |
| `feature/0.1.1-panel` | done, pushed, Linux + Windows CI green | Right-click menu cleanup (links only in the File menu, no "Delete permanently" in the menu, Shift+Del asks then deletes), F-key bar B (icons, no Quit), one-panel mode with its own bar, Sort button for thumbnail view, `gui-panel-test.sh` |
| `feature/0.1.1-help` | done, pushed, Linux + Windows CI green | F1 shortcut overview, What's New (`app/panero-whatsnew.md`), Report a Problem, settings export/import, `gui-help-test.sh`, unit tests `panerowhatsnewtest`, `panerosettingsarchivetest` |
| `feature/image-viewer` | spec only, no code | `dev/IMAGE-VIEWER-PLAN.md`, `dev/handoff/IMAGE-VIEWER-START.md`, `dev/handoff/image-viewer/` |

At the start of the handoff, the three helpers were still separate. The
integration notes are in section 3.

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

## 4. Step 2: Delete + Enter moves the file to the Trash (owner, D-025)

Owner (2026-11-29): Delete, then Enter must move the picture (any selected
file) to the Trash: the confirmation opens with **"Move to Trash"** as the
default, focused button. Do **not** add `KMessageBox::Dangerous` (that would
make Cancel the default).

Krusader's code already does this: `ListPanelFunc::confirmDeletion` in
`app/Panel/panelfunc.cpp` uses `KMessageBox::warningContinueCancelList`
without the Dangerous flag, so Continue is the default. Steps:

1. After the merge, add a check to `gui-panel-test.sh` (or
   `gui-fileops-test.sh`), in the test's temporary folder and temporary
   Trash only: an image file selected in **Thumbnails** view → Delete →
   Enter → the file is gone from the panel and is in the test HOME's Trash
   (`$XDG_DATA_HOME/Trash/files/`). Repeat once in Detailed view.
2. If Enter does not trash the file in either view, find why (focus in the
   dialog's file list, the Quick View or the one-panel bar taking the key,
   a changed default button) and fix it so the "Move to Trash" button is
   the default and has focus.
3. Shift+Del (permanent delete, after asking) stays as the panel branch made
   it.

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
`gui-look-test.sh`, `gui-panel-test.sh`,
`gui-help-test.sh`, plus `dev/scripts/cloud-security-test.sh`.

Fix what fails; record the counts in `dev/LOG.md`. Push `feature/0.1.1`;
Linux CI must be green. Run the Docker-based qt5ct check on the package
from step 4.

## 6. Step 4: test package for the owner

```bash
dev/scripts/build-deb.sh --version '0.1.1~test.1-1'
deb='dist/panero_0.1.1~test.1-1_amd64.deb'
old_deb='/path/to/downloaded-preview-13.deb'
dev/scripts/test-deb.sh --deb "$deb" --old-deb "$old_deb"
dev/scripts/gui-qt5ct-test.sh --deb "$deb"
cp "$deb" ~/Downloads/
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
   tested. Linux only: **Windows stays at preview 13** (D-025); say so in
   the notes with a link to the v0.1.0-preview.13 release.
4. `.github/workflows/release.yml` must not build or attach Windows assets
   for v0.1.1: make the `windows` job optional (e.g. a `workflow_dispatch`
   input `windows`, default false, and skipped on tag pushes unless a
   switch says otherwise), change `build`'s `needs: windows` so it runs when
   Windows is skipped, skip the "Download the Windows ZIP/installer" and
   copy steps, and print the Windows lines of the generated release text only
   when Windows was built. Test with a manual run (`publish: false`) on
   the release branch before pushing the tag.
5. `dev/PLAN.md` Phase 19 ticked, `dev/LOG.md`, then PR `feature/0.1.1` →
   `main` on `NorbCraft/panero`, wait for CI, merge, tag `v0.1.1` on the
   merge commit, push the tag; `.github/workflows/release.yml` builds and
   publishes. Download the assets, verify `SHA256SUMS`, copy the .deb to
   `~/Downloads`.

## 8. Step 6: image viewer (0.2.0)

After 0.1.1 is released: `git switch feature/image-viewer && git merge
origin/main`, then follow `dev/handoff/IMAGE-VIEWER-START.md` and
`dev/IMAGE-VIEWER-PLAN.md` (phase 18 in `dev/PLAN.md`). These documents
are self-contained. D-023 holds the owner's answers. M0 and the first
M1 implementation are on `feature/image-viewer`. See Phase 18 in
`dev/PLAN.md` for remaining viewer work and Phase 20 for the Linux test build.

## 9. Owner's answers (2026-11-29, D-025)

1. **No apt repository.** Do not build one; updates stay a manual .deb
   download.
2. Keep the branch `plan/image-viewer` (part of the development history).
3. **Windows stays at preview 13** for 0.1.1 (no Windows assets in the
   0.1.1 release).
4. Delete + Enter moves the file to the Trash (step 2).

## 10. Cleanup (after the owner confirms drag & drop works)

- Delete `~/Downloads/panero-drop-test.html`.
- Remove finished agent worktrees under `.claude/worktrees/` with
  `git worktree remove <path>` (the branches stay on GitHub).
- Never commit the untracked `docs/windows preview build response` or
  `docs/prompts_history.md`.
