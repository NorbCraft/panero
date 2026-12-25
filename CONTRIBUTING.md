# Contributing to Panero

This file covers how to build, test and package Panero, the code
conventions and how changes reach a release. What Panero is: `README.md`.
How the code is organised: `dev/ARCHITECTURE.md`. What is being worked on:
`dev/PLAN.md`.

Every change is measured against the development principles in `AGENTS.md`
(intuitive, modern, responsive, consistent, reliable, maintainable,
cross-distribution).

## 1. Setting up

Ubuntu 24.04 or a derivative (Zorin OS 18 is the primary target).

```bash
git clone https://github.com/NorbCraft/panero.git && cd panero
git remote add upstream https://invent.kde.org/utilities/krusader.git
git fetch upstream --tags
sudo apt install $(grep -v '^#' dev/build-deps.txt)
```

`dev/build-deps.txt` is the one list of build and test packages. CI and
`dev/scripts/bootstrap-host.sh` read it. `bootstrap-host.sh` also installs
the tools for packaging and window tests (Docker, xdotool, ImageMagick,
lintian) and is what the main development machine uses; see
`dev/ENVIRONMENT.md`.

Set the commit identity per repository, never globally.

## 2. Build, run, test

```bash
# configure and build (Ninja, RelWithDebInfo)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBUILD_TESTING=ON
cmake --build build -j"$(nproc)"

# unit tests: offscreen, with a throw-away HOME
# ("Skipped" in the list: the test checked nothing here, for example without rclone)
(cd build && QT_QPA_PLATFORM=offscreen HOME=$(mktemp -d) ctest --output-on-failure)

# run Panero with its own profile in build/dev-home (never your real settings)
dev/scripts/run-dev.sh            # on the desktop
dev/scripts/run-dev.sh --xvfb     # headless

# window tests: Xvfb, temporary HOME, screenshots under build/
DESTDIR=$PWD/build/stage cmake --install build     # the tests run build/stage
dev/scripts/gui-panel-test.sh                      # one of dev/scripts/gui-*-test.sh
```

Window tests drive the stage install with `xdotool` under Xvfb and
`QT_QPA_PLATFORM=xcb`. The scripts most often needed:

| Area | Scripts |
|---|---|
| panels, marks, file operations | `gui-panel-test.sh`, `gui-fileops-test.sh`, `gui-jobs-test.sh` |
| browsing into archives (.deb, .war, .zip, .gz) | `gui-archive-test.sh` (needs `dpkg-deb` and `zip`) |
| sorting a large folder backwards | `gui-sort-test.sh` (30,000 files; pictures in `build/sort-shots`) |
| Quick View, Date Taken | `gui-quickview-test.sh`, `gui-date-taken-test.sh` |
| image viewer and editor | `gui-imageviewer-test.sh`, `gui-imageviewer-panel-test.sh`, `gui-imageviewer-open-with-test.sh`, `gui-imageviewer-editor-test.sh` |
| cloud drives (no real accounts) | `gui-cloud-test.sh`, `gui-cloud-freeze-test.sh`, `gui-cloud-restart-test.sh` |
| settings, dialogs, look | `gui-settings-test.sh`, `gui-dialog-test.sh`, `gui-look-test.sh`, `gui-help-test.sh` |
| Panero's pop-ups (questions and forms) | `gui-popups-test.sh [light\|dark]` (every pop-up of D-059 opens and answers; pictures in `build/popups-shots`) |
| Print and Photo Sheet | `gui-print-test.sh`, `gui-print-send-test.sh` (a stand-in for CUPS) |
| Panero Text, PDF and Photos: saving, other programs, a full disk | `gui-text-save-test.sh`, `gui-pdf-file-test.sh`, `gui-photo-save-test.sh` |
| names, links, pins, the terminal, the folder's list | `gui-main-window-test.sh` |
| Undo, Quit, log-out, one Panero | `gui-undo-test.sh`, `gui-end-test.sh`, `gui-one-panero-test.sh` |
| drives and servers that are slow, gone or protected | `gui-drives-test.sh` (a stand-in for UDisks2), `gui-dead-server-test.sh`, `gui-slow-folder-test.sh` |
| both looks, small screens, narrow windows | `gui-looks-test.sh`, `gui-small-screen-test.sh`, `gui-narrow-test.sh` |
| An owner page (marks, Save and Load results, pictures) | `xvfb-run -a dev/scripts/owner-page-test.py build/owner-pages/<id>.html` |
| tools, crash safety | `gui-tools-test.sh` (needs the test tool, below), `gui-crash-test.sh` |
| desktop integration | `gui-filemanager-test.sh`, `gui-raise-test.sh` (GNOME Shell as the window manager; skips without it), `gui-dnd-flatpak-test.sh [app-id]` (drops into a Flatpak app, default the Flatpak Firefox; skips without it) |

Editor codec checks need licensed photo fixtures: set
`PANERO_EDITOR_CODEC_FIXTURES` to their directory. Failed-save checks use
`PANERO_EDITOR_FULL_TEST_DIR` and `PANERO_EDITOR_READONLY_TEST_DIR` (full
and read-only tmpfs mounts in a private mount namespace).

Tools and their tests (Phase 25A):

- `dev/scripts/lib/tool-window-test.sh` is the shared helper for window
  tests (throwaway HOME, Xvfb, its own D-Bus, checks, screenshots,
  D-Bus `/Tools`); `gui-tools-test.sh` shows how to use it.
- The development plugin `panero_test` is built with the tests; it is
  staged only when the build is configured with
  `-DPANERO_INSTALL_TEST_TOOL=ON` (never in packages).
- `dev/scripts/make-fixtures.sh` writes PDFs (`panero-fixture-pdf`),
  videos and sounds (GStreamer and ffmpeg) to `build/fixtures`; no media files are
  committed.
- `dev/scripts/budget.sh [--binary /usr/bin/panero]` measures start to
  window and idle memory (median of 5 runs) and checks that no tool
  plugin is loaded at start. It fails over 340 ms (`--limit`), without a
  window, and with a plugin loaded at start. On a computer that is in use
  run it with `--against /usr/bin/panero`: both are started in turn and the
  new one may take 5 % longer. Run it at each phase end.
- `dev/scripts/sanitizer-suite.sh` builds with the address and
  undefined-behaviour sanitizers (`build-asan/`) and runs the unit tests
  and six window tests; CI does it every week and after a merge into
  `main`. Run it before a merge.
- `dev/scripts/text-check.py` reads every text of the program and
  `dev/scripts/icon-check.py` every command's symbol: both follow
  `dev/STYLE.md` and run in CI on every push.
- A check of the form "this did not happen" is only worth something after a
  check that Panero got that far. In `tool-window-test.sh` a check whose name
  starts with `… ` belongs to the one before it and fails when that one
  failed. Every test script ends with an error when a check failed.
  Stand-ins for what a test must not touch (CUPS, UDisks2, a portal, a slow
  or dead drive, a full disk) are in `dev/scripts/lib/`; see
  `dev/ARCHITECTURE.md`, "Shared helpers".
- `dev/scripts/gui-dialog-inventory.sh [light|dark|both]` photographs
  every dialog of the file manager into `build/dialog-inventory`.

Keep test output short (`| tail`, `| grep`) and run long suites in the
background.

## 3. Packaging

```bash
dev/scripts/build-deb.sh --out /tmp/panero-deb                # clean ubuntu:24.04 container
dev/scripts/build-deb.sh --worktree --version 0.2.0~dev.2-1   # test build from the working tree
dev/scripts/test-deb.sh --deb /tmp/panero-deb/panero_*.deb --old-deb <previous.deb>
dev/scripts/build-appimage.sh /tmp/panero-deb/panero_*.deb --out /tmp/panero-deb   # AppImage from that .deb
dev/scripts/test-appimage.sh /tmp/panero-deb/Panero-*-x86_64.AppImage              # clean container, window tests
```

`build-deb.sh` runs `dpkg-buildpackage` (including the unit tests) and
lintian; an error of lintian is a failed build. Before a release run
`test-deb.sh` with the `.deb` of the last release as `--old-deb`.
`test-deb.sh` installs into fresh containers and checks install,
coexistence with the distro `krusader` package, upgrade and remove/purge.
`build-appimage.sh` makes the AppImage from the .deb with linuxdeploy in a
clean `ubuntu:24.04` (tools pinned in `dev/appimage/tools.sha256`) and
lists the Ubuntu packages inside with their versions and copyright files.
`test-appimage.sh` checks it on a clean `ubuntu:24.04` without KDE: the
libraries it leaves to the system, `--version`, KIO's password helper,
and the window tests that accept another build (`PANERO_TEST_STAGE`).
A container test is not a desktop test: test packages also get a short
manual check on Zorin by the owner.

Versions (D-073): the next public release is 0.5.0. After it the last number
grows with each release, also with new functions (0.5.1, 0.5.2, …); the middle
number grows only when the owner says so, and 1.0.0 is the first official
release. Test packages have the number of the next release, `<next>~dev.N-1`
(for 0.5.0: `0.5.0~rc.N-1`), and are tagged `v<next>-dev.N` (D-038); however
many there are, only N grows. A number that was published is never used again
or gone below. In the metainfo, development builds
are spelled `X.Y.Z~dev.N` so AppStream sorts `X.Y.Z` after them.

## 4. Code conventions

- **Language:** C++11 only (`gnu++11`, set by ECM's
  `KDE_COMPILERSETTINGS_LEVEL 5.68`). No `std::optional`, structured
  bindings, `if (init; cond)` or generic lambdas. Use Qt containers and
  idioms like the surrounding code. One file is compiled as `gnu++17`:
  `app/PdfTool/paneropdfdocument.cpp`, the only file that includes
  Poppler, because Poppler's form header (23.06 on) needs it; its own
  code stays C++11 style.
- **Krusader code stays close to upstream.** Keep changes to it minimal and
  mark each with a `// Panero: …` comment that says why
  (`grep -rn "// Panero:" app | head` shows examples). Do not reformat
  unrelated code.
- **Panero's own code** lives in `panero*.cpp/.h` files with `Panero…`
  classes, camelCase methods, `m_` members and include guards like the
  neighbouring files. Self-contained features get their own directory
  with a data library, a widget library, unit tests and a window test
  (`app/QuickView/` is the model).
- **New files** start with an SPDX header:

  ```
  /*
      SPDX-FileCopyrightText: 2026 Panero contributors

      SPDX-License-Identifier: GPL-2.0-or-later
  */
  ```

- **User-visible text** goes through KI18n (`i18n()`, `i18nc()`,
  `i18np()`). Short, plain wording that names things the way users know
  them. Platform wording (Trash vs Recycle Bin) uses
  `PANERO_TEXT(linux, windows)` from `app/panerowording.h`.
- **Threading (D-018):** the GUI thread never waits for a disk on cloud or
  network paths. Check `PaneroSlowPaths::isSlowPath(path)` before any
  file access in the GUI thread. Decoding, metadata, thumbnails, saving
  and other heavy work run in worker threads (`QtConcurrent` and
  `QFutureWatcher`, with a generation counter so late results are
  dropped). Cloud files are never read automatically; the user asks.
- **File safety:** never report success before an operation has
  succeeded. Writes go to a temporary file in the target folder, are
  flushed and verified, then renamed over the target. An original that
  is replaced goes to the Trash first.
- **Windows must keep compiling.** Prefer Qt APIs to POSIX; put platform
  code under `#ifdef Q_OS_WIN`. Windows-specific work waits for a
  "Windows round".
- **Dependencies:** ask the owner before adding one. A new build
  dependency goes into `debian/control`, `dev/build-deps.txt` and, for
  licences, `debian/copyright` and `LICENSING.md`.

## 5. Tests that come with a change

- Logic gets unit tests in `autotests/` (`ecm_add_test`, offscreen).
- Visible behaviour gets a window test, extending the closest
  `dev/scripts/gui-*-test.sh`.
- Performance-sensitive code gets a measurement before and after the
  change, recorded in `dev/TEST-REPORT.md`.
- Tests use temporary `HOME`/`XDG_*` directories and generated or
  licensed fixtures. Never the owner's real files, settings
  (`~/.config/panerorc`, `~/.config/krusaderrc`, `~/.local/share/krusader`)
  or Trash. Cloud tests use only a `test-panero` folder at the top of a
  drive and delete exactly the files they created.
- Stop only processes the test started (by PID); never a broad
  `pkill`/`killall`.
- After any change in shared code, run the panel suites too
  (`gui-panel-test.sh`, `gui-quickview-test.sh`, `gui-fileops-test.sh`).
- All window tests: `dev/scripts/window-suite.sh [jobs] [words]`, several
  at a time (5 by default; words pick the tests with that word in their
  name). It uses the staged build, writes to `build/suite/`, and runs a
  test that failed once more on its own. Exit code 0: all passed; 1: a test
  failed; 2: nothing was run (a wrong word); 3: a test passed only at the
  second try, which is a fault to look for, not a pass. Do not build or edit
  the scripts while it runs. `dev/scripts/suite-self-test.sh` tests the
  suite and the helpers themselves.
- A window test sources `lib/test-env.sh` first (or
  `lib/tool-window-test.sh`, which does): it cuts the test off from this
  computer (system bus, session, display, installed Panero) and stops and
  unmounts what the test started when it ends. The suite refuses a test
  without it.
- `PANERO_TEST_STAGE=<dir>` runs a window test on another staged build;
  with `PANERO_TEST_TAG=<word>` the tests of `tool-window-test.sh` use a
  home of their own, so the same test can run on two builds at once ("it
  must fail before the fix").

## 6. Branches, commits, releases

- Work on a `feature/…` branch. Pushing it runs `ci.yml` (Linux build and
  tests). Pull requests to `main` also run `windows.yml`.
- Small commits; the message says what changed and why. Documentation-only
  commits carry `[skip ci]`.
- Never rewrite published history: no force-push, no rebase of pushed
  branches, tags stay.
- Releases stay local until the owner publishes (D-038): every test build
  gets an annotated tag `vX.Y.Z-dev.N`, an approved version the tag
  `vX.Y.Z`; their packages are built locally (`dist/`). Publishing a GitHub
  release, and merging into `main`, happen only when the owner asks:
  Actions › Release › Run workflow with the tag and *publish*. Pushing a
  tag does not publish. Release notes go in `dev/release-notes/`.
- Only the `NorbCraft/panero` repository is in scope. No pull requests or
  issues against KDE/Krusader.

## 7. Keeping the records

At the end of each work session, and before any long-running step:

- tick or add items in `dev/PLAN.md`;
- append to `dev/LOG.md`: date, what changed, how it was verified, what is
  open;
- record product decisions in `dev/DECISIONS.md` (supersede, never edit
  an old entry) and questions for the owner in `dev/OPEN-QUESTIONS.md`.

Test builds and decisions go to the owner on one page: a JSON spec
`dev/pages/<id>.json` made into one self-contained HTML file with
`dev/scripts/owner-page.py` and checked with `owner-page-test.py`; the
owner opens it from the disk (no account involved) and saves the answers
as `<id>-results.json` for the next session (`dev/pages/README.md`).

Never commit credentials, tokens, private keys, personal paths or data,
downloaded camera samples or build outputs.
