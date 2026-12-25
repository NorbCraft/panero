# Panero plan

What is being worked on, in what order, and what is known to be wrong.
Status legend: `[ ]` todo · `[~]` in progress · `[x]` done · `[!]` blocked.
The plan of phases 0–21 up to 2026-12-01 (preview 1 to the 0.3.0
development build) is in `dev/archive/PLAN-history.md`.

## Where things stand (2026-12-24)

- **Published:** Linux **0.4.0, the first public beta** (2026-12-04),
  https://github.com/NorbCraft/panero/releases/tag/v0.4.0 (.deb, AppImage,
  sources, licences, SHA256SUMS; marked Latest). The only other GitHub
  release left is preview 13 (the last Windows build); the older release
  pages were removed on 2026-12-05 at the owner's request, their tags stay.
- **Approved, local:** 0.2.0 (tag `v0.2.0`, branch `release/0.2.0`), a tag
  only; its changes are in 0.3.0.
- **`main`:** 0.4.0 plus Print Photos (Phase 23, D-051–D-054, D-058),
  merged 2026-12-08 after the owner's test of 0.5.0~dev.5 (no release),
  and since 2026-12-22 **Phases 25–31** (`feature/p30-work` merged,
  `e76978d47`, D-068: the owner asked for the merge after the last
  check), the test build **0.12.0~dev.1** (local tag `v0.12.0-dev.1` on
  the merge commit, `dist/panero_0.12.0~dev.1-1_amd64.deb`); nothing
  pushed. Work continues from `main`.
- **Now, Windows** (D-077), on `feature/windows-0.5.1` from `main`: Priorities 2b.
- **0.5.0 is done** (2026-12-25, D-076): the fixes of the owner's tests, of the full
  review of 0.12.0~dev.2 (`dev/REVIEW-2026-12-0.12-dev2.md`, 182 findings; D-069 to D-075)
  and of a second review, merged into `main` and pushed, tag `v0.5.0`, **no release on
  GitHub**. The next public release is 0.5.1, for Linux and Windows together.
- **Before that, `feature/p30-work`** (2026-12-22), made from
  `feature/p29-work`. The owner tested `0.10.0~dev.1` (D-066): Phase 29
  is done; the fixes (tabs in Panero PDF, Fill & Sign beside Pages,
  Cancel beside Save, Panero's PDF icon, drop-down lists) are on
  `feature/p29-work`. Then Phase 30 was merged in from
  `feature/p30-files` (Import and Convert & Resize kept out, D-065).
  **Test build `0.11.0~dev.1`** (Phase 30 section), page
  https://claude.ai/artifact/TZYnbUmXgNPF1XV4n1bkbn (db doc
  `tests/p30-dev1`). Every advance branch is integrated now.
  **The owner tested 0.11.0~dev.1 (D-067, N1 b):** the fixes (Extract
  Here into a folder, Send by E-mail, the portal restart, the Name
  column, Q6, Q8) and the phone freeze are done, and **Phase 31, Panero
  Text, is built** (the owner: "the last from the list … just fixes
  after it. we leave qt6 for later"). **Test build `0.12.0~dev.1`**
  with the page https://claude.ai/artifact/W8KoxrVhqnVtbVYdv32wfu (db
  doc `tests/p31-dev1`, Phase 31 section). What stays open for later:
  `dev/IMPROVEMENTS.md`, "Still open after the tool family".
- **Phase 25A:** the owner tested 0.6.0~dev.2 (D-060); the fix round is
  done: test build `0.6.0~dev.3` (2026-12-11, local tag `v0.6.0-dev.3`,
  `dist/panero_0.6.0~dev.3-1_amd64.deb`) with the owner page
  `build/owner-pages/p25a-dev3.html` (from `dev/pages/p25a-dev3.json`; a
  copy in `~/Downloads` for the owner's Flatpak browser): 14 pictures to
  accept or reject, two things to try, N1 (25A done → 25B). **Tested by
  the owner on 2026-12-18:** all 14 pictures accepted, T1 and T2 work,
  N1 (a): 25A is done, start 25B. The answers are on the claude.ai page
  https://claude.ai/artifact/JL6eSRAKgjTeysTbGeuXKG (database document
  `tests/p25a-dev3`). The owner's new requests are in Phase 25A's
  section ("From the dev.3 test").
- **Work in advance (2026-12-11, owner: "continue to implement in
  advance … stop just if you have a blocker"):** while the owner has not
  yet tested 0.6.0~dev.3, the next phases are built ahead on stacked
  branches, each from the one before: `feature/p25b-toolkit` (Phase 25B,
  from `feature/p25a-base`), then `feature/p26-pdf`, and so on. Fixes from
  the dev.3 test go on `feature/p25a-base` and are merged forward. Each
  branch's state is in its own copy of this plan (its phase section) and
  in `dev/LOG.md`. Owner pages for advance work are made but not urgent:
  `build/owner-pages/p25b-design.html` (the K-1–K-7 look, D1, T1).
  State on 2026-12-12: Phase 25B done (`feature/p25b-toolkit`); Phase 26
  done (`feature/p26-pdf`: reading, printing, Pages with Insert/Extract/
  Split, Combine, Create PDF from photos, photos as pages, the default
  programs F2, Quick View on Panero PDF's engine); left for the owner:
  a real printer, Create PDF's margins and "the photo's own size", the
  open questions W1 and W2. Phase 28 was built next on
  `feature/p28-photos` (from `feature/p26-pdf`). After the owner
  installed libmpv-dev (2026-12-16), Phase 27 was built on
  `feature/p27-player` (from `feature/p26-pdf`): done in advance, see
  its section below and `dev/ADVANCE-WORK.md`. Phase 29's Trim was
  built after it on `feature/p29-trim` (from `feature/p27-player`); next
  in advance: Phase 30 on `feature/p30-files` (from
  `feature/p28-photos`). **Owner's rule (2026-12-16): advance branches
  are never merged by the advance work; an integrating agent takes them
  in phase by phase.**
- **Owner pages are local files from now on** (2026-12-11, owner): one
  self-contained HTML file per page, made from a JSON spec in
  `dev/pages/` (`dev/pages/README.md`), so they work whichever Claude
  account a session uses.
- **Also waiting:** the owner's beta feedback and the phone check below,
  then Stage E (other distributions) and 0.4.x fixes. Discussions and
  private vulnerability reporting are on.
- **Planning (Phase 24):** complete (D-055–D-057): the master plan
  (phases 25–31) is below, with the specification in
  `dev/TOOLS-SPEC.md`.
- **Releases stay local** until the owner publishes (D-038): test builds
  are tagged `vX.Y.Z-dev.N`, approved versions `vX.Y.Z`; pushing a tag
  publishes nothing.
- **Platform:** Linux only until the owner asks for a Windows round; the
  Windows build must keep compiling.

## Priorities

1. **Fix round `0.12.0~dev.2`** (D-069), branch
   `feature/fixes-0.12-dev2` from `main`: the owner's answers to
   `p31-dev1` (N1 b) and their two messages of 2026-12-22. The list:
   - [x] F1: the Name column can be widened, never past its longest name;
         the normal view stays the start.
   - [x] Photos opened from another program: double-click (Show in Panero)
         opens a new tab in the left panel; the open tabs stay.
   - [x] Panero Text is the only editor and viewer: every Edit and View
         (panels, Find, Locate, Synchronize, pop-ups, user actions), files
         on servers and phones, other files as bytes; Krusader's
         viewer/editor removed.
   - [x] Panero's Open/Save dialog like Panero itself: pinned, recent,
         cloud, devices and the folder tree on the left, the panel's path
         bar, the same columns, New Folder, hidden files, the other
         program's extra choices.
   - [x] The dialog in every kind of program, above the program's window on
         Wayland; programs that draw their own dialog keep it; Panero
         works with Files hidden (`gui-without-files-test.sh`).
   - [x] X4: a window that is open already comes to the front on Wayland.
   - [x] The whole window suite, the package, the page `p31-dev2`
         (https://claude.ai/artifact/AAGeutnebPbsSXggtwAHcf).
   VS Code's frozen Save was not Panero: see D-069.
2. **Now: the fixes of the full review and of the owner's dev.2 notes**
   (D-070), on `feature/fixes-0.12-dev2`. Findings with cause, evidence, fix
   and test: `dev/REVIEW-2026-12-0.12-dev2.md`; its column "Decision" says
   which group. Every fix gets the test the finding names, and that test
   fails before the fix. **One build with everything** (the owner,
   2026-12-24, D-071): 0.12.0~dev.3 has what was planned as dev.3, dev.4 and
   dev.5; nothing is given to the owner in between.

   **0.12.0~dev.3, in parts**
   - [x] **Part 1** (2026-12-23, `dev/LOG.md`): the tests themselves (A8: 9-12, 9-13, 9-1, 9-2, 9-5),
         crashes (A6: 7-1, 5-1, 8-2, 8-3, 8-7, 2-10), keys and menus (A7:
         8-1, 10-8, 8-5, 8-4, 8-13), the Open and Save dialog (B13: 4-3,
         4-5, 4-6, 4-10) with thumbnails, the list and Quick View (the
         owner's dev.2 note), 8-19 (a question behind its window). Also
         fixed: Panero Player froze when it was closed on a drive that
         does not answer.
         (`gui-imageviewer-window` fails by chance until 5-10 is fixed, dev.4.)
   - [x] **Part 2:** saving in Panero Text, archives, copy and undo,
         Synchronize, the message after moving to the Trash (Q3).
   - [x] **Part 3:** cloud drives, the desktop connection, sizes after copying.
   - [x] **Part 4:** photos, PDF, Player, Find, logging out, Quick View.
   - [x] **Part 5** ("dev.4" in the column "Decision"): C1–C13 and Q1, one
         Panero.
   - [x] **Part 6** ("dev.5"): D1–D5.
         What was decided on the way is in D-072, what was done with which
         test in `dev/LOG.md` (2026-12-24). Not done on purpose: 2-16, 2-17,
         3-21, 3-23, 9-3 (the AppImage) and 9-11 (D-070), and what
         `dev/IMPROVEMENTS.md` lists under "Left out of 0.12.0~dev.3 on
         purpose".
   - [x] **The build** (2026-12-24, local tag `v0.12.0-dev.3` on 8a50ca684,
         `dist/panero_0.12.0~dev.3-1_amd64.deb`): What's New, the USER-GUIDE
         and the release note, the whole suite, sanitizers, the package test
         (numbers in `dev/LOG.md`).
   - [ ] **The owner's test**, page `p31-dev3`:
         https://claude.ai/artifact/JWL5mMqGvjx333Px5pSTu3
         (db doc `tests/p31-dev3`). It also asks what comes next (N1), how
         and when to clean up the branches and push (G1, G2) and about the
         tags of the test builds (G3).
   - [x] **The owner's notes on 0.12.0~dev.3** (D-074): New Window beside the
         first, the Open dialog's views, the × on the short messages, Activity
         left of Cloud and nothing that moves.
   - [x] **Cleaning up the repository** (2026-12-25, on this computer only, G1 a,
         G2 c): 67 branches that were completely in `main`, 8 others (7 of them
         kept as tags `archive/…`) and ten old working folders are gone.
         `dev/HISTORY.md` says what each phase was and where it is. GitHub still
         has its 48 branches; deleting them there needs the owner's OK.
         The old stash is deleted too (D-075).
   - [x] **rclone 1.76.1** (2026-12-25): 13 advisories; the one that concerns a
         file manager is GHSA-3q5q-6wjr-539h (a server could write into
         `rclone.conf`). Issues 17 and 27 on GitHub can be closed after the push
         (ask the owner).
   - [x] **The second review** (Q9, 2026-12-25): four faults, all repaired
         (`dev/LOG.md`).
   - [x] **0.5.0~rc.1** (D-073): the version, What's New, the changelog, the release
         notes, the guide. Numbers of the checks in `dev/LOG.md`.
   - [x] **A first look at Windows:** Panero compiles and starts
         (`dev/windows/cross-check.sh`, `wine-check.sh`); what it needs is in
         `dev/IMPROVEMENTS.md`, the owner's decisions are on the page `win-decisions`:
         https://claude.ai/artifact/AGq1YiV2uuXCLFpHwXGPPr (db doc `tests/win-decisions`).
   - [x] **The owner's test of 0.5.0~rc.1** (D-075), page `v050-rc1`:
         https://claude.ai/artifact/Fn98b1hoktszQSPRXJhdCK (db doc `tests/v050-rc1`). R1 (c) another build
         first; R2 (a) delete the old branches on GitHub after the push and push the
         archive tags; R3 (a) close the issues 17 and 27 after the release; R4 (a)
         the stash, done.
   - [x] **0.5.0~rc.2** (D-075): New Window for a desktop that read the menu entry
         before the update, Panero in front after a double click on a photo, the
         message after Undo. Numbers of the checks in `dev/LOG.md`.
   - [x] **The owner's test of 0.5.0~rc.2** (D-076), page `v050-rc2`:
         https://claude.ai/artifact/G8ffCxaEwLNprLCFTYLUxV (db doc `tests/v050-rc2`).
         Everything accepted.
   - [x] **0.5.0:** version, package, merge into `main`, tag, push. Not released.
   - [ ] **The release, 0.5.1 for both systems**, only after the owner's OK to the Windows
         test build:
         1. `CMakeLists.txt`, the metainfo, `debian/changelog`, What's New, and
            `dev/release-notes/v0.5.0.md` becomes `v0.5.1.md` (new since 0.4.0). The
            README's note under "Installing" goes.
         2. Actions › Release by hand with the tag, with "windows", first without
            "publish", then with it. Look at the published files.
         3. Close the issues 17 and 27 (D-075, R3).
   - [ ] **Later:** the proposal for a cloud icon in the system tray
         (`dev/IMPROVEMENTS.md`, "Ideas"; a page with options, nothing built).

   Where the fix should differ from the review's suggestion: a kept cloud
   folder does not go to the Trash (2-3, 2-5: Free Up Space would then
   free nothing), only files the cloud is known to have are deleted. "New
   Window" is a second process (Q1). 3-13 and 7-13 are the same fault.
   The tools and scripts of the review are in `build/review-0.12/` on the
   owner's computer (`work-*/scripts`).
   Phases 25A–29 are accepted (D-064–D-066). Phase 31 was the last phase
   of the master plan.
   **2b. Now: Panero for Windows** (D-077), branch `feature/windows-0.5.1` from `main`.
   What is known: `dev/IMPROVEMENTS.md`, "What a Windows round needs", and
   `dev/windows/README.md`. Every fault gets a test that fails first; Linux keeps working
   (the window suite before the test build). In parts:
   - [x] **Part 1, the base:** the branch builds on GitHub's Windows with PDF, Player and
         Text; the package takes the tools, `qpdf` and their libraries (two more pinned KF5
         files, 34 now); only the installer. The faults seen in Wine are repaired: saving
         (error 32), Replace Original, paths, the Recycle Bin in What Takes Space and
         duplicates, the tests that asked for the rights of Linux.
         Open: a safe place for the old KF5 files. GitHub's cache holds them and
         `build/windows-check/packages/` on the owner's computer does; a file of a GitHub
         release would be public, so the owner is asked.
   - [x] **Part 2, in Windows:** one Panero over a named pipe, a second window as on Linux;
         a small program per tool for "Open with" and the taskbar; the settings page
         "Windows Integration"; "Open in Panero" in Explorer; unsaved work at a log-off; no
         Cloud button.
   - [x] **Part 3, the tools:** Trim's helper ends with Panero; Photos and PDF print with
         Panero's page and the printer's own settings; saving and Undo with the Recycle Bin.
   - [~] **Part 4, phones** (Windows Portable Devices, `app/windows/phone/`): written, the
         paths are tested. No phone was there yet: the owner's test.
   - [~] **Part 5, files of an administrator** (D-078, `app/windows/paneroadminfiles.*`):
         written, tested in ordinary folders. The question itself: the owner's test, or the
         virtual machine.
   - [x] **Every menu and settings page opened once** (2026-12-25): what did not work on
         Windows is repaired or taken out (`dev/LOG.md`): picture formats, thumbnails,
         checksums, Compare by Content, the command line and user actions, shared folders.
   - [x] **Test build `0.5.1~dev.1`** (2026-12-25, commit `d12dd5019`, local tag
         `v0.5.1-dev.1`): `dist/panero-0.5.1-dev.1-windows-x64-setup.exe` (GitHub's run
         51844813696) and `dist/panero_0.5.1~dev.1-1_amd64.deb`, page `v051-dev1`:
         https://claude.ai/artifact/Q2E41Ttx84JLfNcAKinwPV (db document `tests/v051-dev1`).
         **Waiting for the owner's answers.** K1 asks where the old KF5 packages live, R1 is
         the OK for the release.
   - [~] **Part 6:** everything on GitHub's Windows (`windows.yml`: unit tests, `gui-test.py`,
         `quickview-test.py`, `jobs-gui-test.py`, `tools-gui-test.py`, `installer-test.ps1`)
         and in the owner's virtual machine, when `dev/windows/vm-access.sh` was run;
         `0.5.1~dev.1` as an installer and a `.deb`, a page for the owner.

3. **Then fixes only** (the owner, 2026-12-22): the review's and the
   owner's, then the next release from `main`, and the short list in
   `dev/IMPROVEMENTS.md` ("Still open after the tool family"). The Qt 6
   phase waits (the owner: "we leave qt6 for later").
4. Alongside: the beta feedback, Stage E (other distributions), and
   0.4.x fixes when needed.
5. Later: `dev/IMPROVEMENTS.md`, the backlog below, then 1.0.0.

Done: 0.2.0, the redesigned image viewer, and 0.3.0, the editor
(Phase 21, V0–V6).

**The next session's prompt** (model Opus 5.6, effort extra-high):

> I submitted the page of 0.5.1~dev.1 (Panero for Windows). Read AGENTS.md, dev/PLAN.md
> (Priorities 2b), D-077 and D-078 in dev/DECISIONS.md, dev/windows/README.md and the last
> entries of dev/LOG.md, then my answers (https://claude.ai/artifact/Q2E41Ttx84JLfNcAKinwPV,
> db document tests/v051-dev1). Record them, repair what I noted on feature/windows-0.5.1,
> each fault with a test that fails first, and look at the pictures of GitHub's Windows run,
> not only at its result. Release 0.5.1 only if my answer to R1 says so, with the steps
> named there; otherwise give me 0.5.1~dev.2.

## Master plan: the tool family (phases 25–31, D-055–D-057)

Status: **approved 2026-12-07, not started.** This section is the
handoff to the implementation sessions.
- The specification is `dev/TOOLS-SPEC.md` (cited as §).
- The rules are `dev/STYLE.md`, "Rules for every tool".
- The architecture is `dev/ARCHITECTURE.md` section 7.
- The decisions are D-055, D-056 and D-057.
- The research and reasons are in `dev/DIRECTION-2026-12.md`.

### How to work (read first)

- **Reading order for a phase:**
  1. `AGENTS.md`;
  2. this section and the phase's checklist;
  3. the phase's sections in `dev/TOOLS-SPEC.md`;
  4. `dev/ARCHITECTURE.md` sections 4 and 7;
  5. `dev/STYLE.md`;
  6. `CONTRIBUTING.md`;
  7. the last entries of `dev/LOG.md`.
- **Sessions and branches:** one fresh session per phase or part, with a
  branch per phase (`feature/p25a-base`, `feature/p25b-toolkit`,
  `feature/p26-pdf`, …) from `main` after the previous phase merged.
  Phase 25A may branch from `feature/print-photos` while Phase 23 waits;
  it must not change the viewer. A phase merges into `main` after the
  owner's OK on its test page.
- **Work on your own inside a phase:** build, add unit tests for the data
  parts and window tests for new screens (Xvfb, a throwaway `HOME`),
  take screenshots in light and dark, measure the budgets, fix. Commit in
  small steps with their tests, tick the checklist here, and add a
  `dev/LOG.md` entry per step. Choices the plan leaves open are made
  conservatively and logged as "agent decision".
- **Stop and ask the owner** (a page with short options and one
  recommendation each) only when:
  1. a change would contradict an approved decision or the
     specification;
  2. there is a safety, privacy or licence question;
  3. a dependency is needed that is not approved here. Approved: libmpv,
     the qpdf program, KFileMetaData, FFmpeg's libraries through libmpv's
     packages, LocalSearch/Tracker over D-Bus. Baloo's library, for
     example, needs a question;
  4. something user-visible is not covered by the plan;
  5. a check needs the owner's printer, phone, card, cloud or files;
  6. a budget cannot be met without a trade-off;
  7. a package must be installed with sudo (the owner runs the command
     the agent gives).
- **Design checkpoints:**
  - The K-1–K-7 polish (25B), and any new screen without a round 2
    mockup, get a design build first: real-build screenshots on a page,
    and the owner's OK before the rest builds on them.
  - Screens with a reference mockup (PDF continuous, Pages, Player
    floating controls, Trim) follow it; any difference is named on the
    test page.
- **Test builds:**
  - One per phase; small phases may share one (D-055 O2).
  - The version is `0.N.0~dev.M`, tagged locally as `v0.N.0-dev.M`.
  - The owner test page has the checks and a copy-paste command for
    every variant to try.
  - Nothing is published on GitHub without the owner's explicit approval
    (D-038).
- **Recovery:** `dev/PLAN.md` and `dev/LOG.md` are updated before every
  long step, and a phase branch may end a session with a WIP commit, but
  never with uncommitted changes. A new session continues from the first
  unticked item and the last log entry. If the desktop or a test run
  crashes, repeat the last step. Tests never touch the owner's real
  files, configuration or cloud (AGENTS.md).
- **Every phase ends with:**
  - all tests green (`ctest` and the relevant `dev/scripts/gui-*.sh`);
  - screenshots of new screens in light and dark;
  - the budgets measured and logged;
  - the cloud-freeze test extended to the new tool;
  - `USER-GUIDE.md` and in-app texts updated;
  - `dev/ARCHITECTURE.md` and `dev/STYLE.md` updated when structure or
    rules changed;
  - the Qt 6 triggers and upstream's new fixes checked and logged
    (D-056);
  - this file and the log current;
  - the owner test page.
- **Budgets** (§9):
  - start to window ≈ 325 ms, at most +5 %;
  - idle memory at most +5 % over 0.5.0;
  - a PDF's first page ≤ 300 ms;
  - video playing ≤ 500 ms;
  - a Quick View switch ≤ 100 ms;
  - no GUI-thread I/O on slow paths (D-018).

### Phase 25A — Base and robustness

Objective: make the base reliable and ready for tools before anything
new is visible. The viewer is not refactored here.

- [x] Take over upstream Krusader's fixes since 2.9.0 that apply (D-056
      B3): list `git log v2.9.0..upstream/master`, cherry-pick or adapt,
      test each one, and log the ones skipped with the reason. Done
      2026-12-07: Phase 1b had covered all but four; three taken (rows
      21a–c), the rest skipped with reasons in `dev/BACKPORTS.md`. Five
      behaviour changes still wait for the owner there ("Owner
      decision"); they are on the 0.6.0~dev.2 test page.
- [x] Crash safety (§6, D-057 C1):
  - [x] the operations journal for copy, move, pack, unpack and delete
        (`app/JobMan/paneroopjournal.*`, `paneroopjournaltest`);
  - [x] the "interrupted" notice at start (Continue, Remove Partial
    Files, Keep), also in the Activity until decided
    (`app/JobMan/panerointerrupted.*`, `gui-crash-test.sh` 15/15);
  - [x] cancelling removes `.part` files (KIO already does, verified) and
    partial archives (the owner's bug, `paneropacktest`);
  - [x] a test that kills Panero during a copy and checks the next start
    (`dev/scripts/gui-crash-test.sh`).
- [x] The owner's bug: the Activity flyout stays open after a finished
      copy. Reproduce it, fix it, and add a window test. Done 2026-12-07
      (hover case in `gui-jobs-test.sh`).
- [x] Port-ready code (`dev/ARCHITECTURE.md` section 7, rules 1–2):
  - build Panero's own targets with
    `QT_DISABLE_DEPRECATED_BEFORE=0x050F00`;
  - replace the `QTextCodec` and event-API spots;
  - the Quick View player and Poppler-Qt5 change in phases 26 and 27.
  Done 2026-12-07: `panero_port_ready()` in the top `CMakeLists.txt` sets
  the Qt and KF flags on 68 of Panero's 70 files outside the viewer;
  `app/compat/paneroqtcompat.h` holds the event and codec spots. Still
  exempt: `paneroquickviewdata.cpp` (Poppler-Qt5, Phase 26),
  `panerodefaultfilemanager.cpp` (`KWindowSystem::setUserTime`, Qt 6
  phase) and the image viewer (25B).
- [ ] Panero's pop-ups for Krusader's remaining questions (§5.6 FM-11,
      D-057 FM11): first an inventory with screenshots, then the
      `PaneroPopup` family, which 25B also uses.
  - [x] `PaneroPopup` (the delete question's design, its own library
        `PaneroPopups`) and `PaneroMessage` (KMessageBox's calls, same
        answers and "Do not ask again" store); all 276 KMessageBox calls
        in `app/` (not the viewer) use it; the delete question is built
        on it (`paneropopuptest`, `gui-panel-test.sh` 73/73).
  - [x] the inventory of the other dialogs with screenshots: KIO's
        "file exists" dialog (seen in `gui-crash-test.sh`), New Folder,
        New File, Pack, Unpack, Properties, Change Attributes, Split,
        Combine, and Krusader's other QDialogs; then a design build page
        for the owner (no round 2 mockup exists for these, so the design
        checkpoint applies) before converting them. KIO's "file exists"
        question can be replaced through an `AskUserActionInterface` in
        front of KIO's (the way `panerointerrupted.cpp` answers it).
        Done 2026-12-07: 29 dialogs in light and dark
        (`dev/scripts/gui-dialog-inventory.sh`), prototypes on the local
        branch `mockup/fm11` (never merge), and the design page
        https://claude.ai/artifact/NwGb3cuybiM8uivNsXJhUr (questions
        P1–P8, answers in its database doc `decisions/fm11-popups`).
  - [x] convert the dialogs as decided in D-059 (owner's answers
        2026-12-08), each with screenshots in light and dark. Done
        2026-12-08; `dev/scripts/gui-popups-test.sh` (34 checks, light
        and dark, pictures in `build/popups-shots`) opens every one:
    - [x] P8: the wrong titles and texts of the big tool windows;
    - [x] the pop-up parts (fields, chips, segments, form rows, More
          options) in `PaneroPopups` (`paneropopupparts.*`);
    - [x] P1: New Folder, New Text File, New Symlink/Hardlink, Redirect
          Link, a new folder for pins, an archive's password (no longer
          saved in KWallet; "Remember until Panero closes");
    - [x] P3/P4 and P7: File exists (Enter = Keep Both, "a (1).txt") and
          KIO's read/write questions, through `PaneroAskUser`
          (`app/JobMan/paneroaskuser.*`); Split and Combine ask the same
          way (`askExists`); archive, viewer and mount jobs now use the
          default delegate so their questions are Panero's too;
    - [x] P2: one Copy/Move pop-up for both modes (`PaneroCopyPopup`:
          path with completion, chips, Later/F2); Extract and Combine use
          its folder question;
    - [x] P5: Compress, Extract, Split, Combine, Checksums, Folder
          Sizes, Mark by Pattern, Connect to Server;
    - [x] P6: Properties (one item; All Properties… and several items
          open KDE's dialog). Krusader had no separate Change Attributes
          dialog.
- [x] Tools as plugins and the tool service (`dev/ARCHITECTURE.md`
      section 7):
  - loading on first use, tested with a small dev-only test plugin;
  - `panero --tool …` and D-Bus `/Tools`;
  - a window identity per tool;
  - the `.desktop` files and icons from `dev/mockups/tool-icons/`, with
    `NoDisplay` until each tool exists.
  Done 2026-12-07: `app/Tools/` (`PaneroTools`, `PaneroToolPlugin`,
  `panero_test`), `panerotoolstest`, `gui-tools-test.sh` 19/19.
- [x] Markdown in Quick View (§8): formatted by default, with a Source
      toggle. Done 2026-12-07 (`gui-quickview-test.sh` 43/43).
- [x] Test tools:
  - the shared window-test helper for tools;
  - fixture generators: PDFs with Qt's PDF writer, videos and audio with
    `gst-launch-1.0` (`x264enc`, `vp8enc`, `webmmux` are installed);
  - the budget script (start time, idle memory).
  Done 2026-12-07: `dev/scripts/lib/tool-window-test.sh`,
  `dev/fixtures/` + `dev/scripts/make-fixtures.sh`,
  `dev/scripts/budget.sh` (start to window 281 ms against 274 ms for
  0.5.0~dev.4, +2.6 %; idle RSS 172 MB against 171 MB; no plugin loaded
  at start).
- [x] Phase 23 is merged (2026-12-08, merged into this branch the same
      day): the Print "Open" fix (Known problems). Done 2026-12-08: the
      notice offers "Show in Panero" (the folder in a panel, the saved
      files selected; `PaneroViewerController::reveal`), a PDF also
      "Open"; `gui-print-test.sh` 85/85.

Acceptance:
- the crash and cancel tests pass;
- the flyout fix has a test;
- the upstream fixes are listed;
- Panero's code builds with the deprecation flag;
- every inventoried pop-up opens in Panero's design (screenshots in light
  and dark);
- a plugin loads only when used, with the start time unchanged
  (measured);
- Markdown renders.

Test builds: `0.6.0~dev.1` (2026-12-07, not tested) and `0.6.0~dev.2`
(2026-12-08, tag `v0.6.0-dev.2`, local), tested by the owner 2026-12-11
(D-060).

Fix round `0.6.0~dev.3` (D-060), then 25A is done:
- [x] C1 a continued copy makes cut-off files whole (KIO writes local
      copies under the final name; size and time decide), crash test.
- [x] C3 packing shows bytes and the file being packed (Activity, copy
      window).
- [x] D4 "Later" is "Add to Queue" (F2 stays).
- [x] D8 Split has no shortcut; Split / Combine in the file's right-click
      menu.
- [x] D11 the port in Connect to Server is a plain number field.
- [x] B2 .deb/.rpm/.war archives: the location bar's rewrite of an archive
      address goes back to krarc: (gui-archive-test).
- [x] B3 a failed delete or move to the Trash shows Panero's pop-up with
      the reason; a Trash refusal (too large) asks before deleting.
- [x] B4, B5 checked: no crash in the viewer toolbar menu, the window
      place comes back under GNOME Shell; nothing to fix.
- [x] Own checks D1, C2, Q1, O1–O3. Found and fixed: Enter on a .gz went
      to KIO's gzip filter (no listing) — now krarc (O2); the cursor did
      not go to a new text file (D1). New tests: gui-archive-test,
      gui-sort-test; crash test with Remove Partial Files / Keep.
- [x] Test build `0.6.0~dev.3` (2026-12-11, local tag `v0.6.0-dev.3`) and
      the owner page with pictures to accept (`dev/pages/p25a-dev3.json`).
- [x] The owner's answers (2026-12-18): everything accepted; N1 (a):
      25A is done, start 25B.
- From the dev.3 test (owner's notes, 2026-12-18), for the 25B round
  or the phase they belong to (not 25A fixes):
  - [x] The packing window (Pack…) is not in the new look yet: bring it
        to the Panero pop-up look (D-059, FM-11). Done 2026-12-18 on
        `feature/p25b-toolkit`: the progress window of every file
        operation (`PaneroJobWindow`) has the pop-up look.
  - [~] The Activity button: show the copy's state a bit bigger. The
        owner asks for options with image mockups (their ideas: a bit
        bigger but still one square button, a percentage inside it
        while copying, or a wider button with more details). Options
        built 2026-12-18 as real looks (`PANERO_ACTIVITY_LOOK=b|c|d`,
        pictures by `dev/scripts/make-activity-mockups.sh`), on the page
        https://claude.ai/artifact/Fj6yhTXPr65dQM1bYRtsTM (spec
        `dev/pages/p25b-activity.json`, answers in db doc
        `tests/p25b-activity`, A1; recommended D, the card). On the
        owner's request four more proposals were added the same day
        (`PANERO_ACTIVITY_LOOK=e|f|g|h`: a line under the toolbar, the
        target panel's status row, a corner card, the window title and
        the taskbar; `app/JobMan/paneroactivitylooks.*`; question A2,
        recommended H; not in the dev.4 package). **Answered
        2026-12-18:** B, C and D accepted, A1 (c), A2 none; the owner:
        "make B, C and D selectable in the options … Make C as default".
        Done the same day: Settings › Appearance › Activity button
        (Ring with the percentage, Percentage and time left — the
        default —, Small card), applied at once; look A, the E–H
        prototypes and the variable removed;
        `gui-activity-button-test.sh` (12 checks).
  - [x] Shift changes the F-key bar to show the Shift+F commands while
        Shift is held, only if it stays fast and simple (otherwise
        not). Done 2026-12-18: a quarter second of Shift alone, the keys
        keep their places (no relayout), `gui-fnkeys-shift-test.sh`.
  - [x] Photo viewer: open at the size of the last time; if it was
        maximized when closed (X, double-click…), the next picture
        opens maximized too. Done 2026-12-18,
        `gui-imageviewer-window-test.sh` (under GNOME Shell).
  - [x] Open in VS Code for folders: on Linux VS Code has no setting
        for it. Done on the owner's machine only, as the Claude app
        does for "Open in Claude Code": a KDE service menu
        `~/.local/share/kio/servicemenus/panero-open-in-vscode.desktop`
        (folders, `/usr/share/code/code %f`). Not part of Panero;
        whether Panero should offer "Open in …" for installed editors
        itself is a later question.

### Phase 25B — Tool kit and the polished Photos (Phase 23 is merged; after 25A)

Branch `feature/p25b-toolkit` (from `feature/p25a-base`, work in advance).
**Integrated 2026-12-18** (25A accepted): `feature/p25a-base` merged in
(c090fa72d, records only, no conflict), then the dev.3 requests above
(packing window, Shift layer, Photos' window size; the Activity options
page), then the test build `0.6.0~dev.4` with its owner page.

- [x] Extract the kit (§1.2) and move Photos onto it without changing
      its behaviour (all viewer window tests green before and after).
      `app/ToolKit`: ToolKitData (file session, safe writer, type
      actions) and ToolKit (header, mode bar, strip, full screen, chrome,
      status line, zoom group, Panero Line icons); ARCHITECTURE.md lists
      the parts and "build a tool".
- [~] Design build of the polish K-1–K-7 (§1.3), built in advance
      (owner: continue; adjust after the answers). **Stop point:** the
      owner's OK on `build/owner-pages/p25b-design.html`
      (`dev/pages/p25b-design.json`: 10 before/after pictures, D1 the
      look, T1 the window title).
- [ ] Implement the approved polish (the design build is the
      implementation; only the owner's changes are left).
- [x] Rename to Panero Photos (app menu, titles, `.desktop` with a
      `Keywords=` line: lintian notes it is missing) and keep its teal icon.
- [x] Build the FM-1 framework (§5.1): actions for the file type in the
      context menu (a section named after the type), Quick View's footer
      and the tool header (Photos' header already has Rotate and Print),
      with the photo actions: Open in Photos, Rotate Left/Right (lossless,
      one Undo for all, refused photos listed), Print…, Photo Sheet….
      Window test `dev/scripts/gui-type-actions-test.sh`.

Agent decisions (25B, owner may change): window titles stay
"photo.jpg — Panero" (T1 on the design page); no wider scroll bars on
hover (thin 8 px bars, K-6); no Fill zoom step yet (Fit and 100% as
before); in Quick View's footer the first action is named and the others
are icons with tooltips (narrow panels).

Acceptance:
- the viewer tests and the harness benchmarks show no regression;
- the screens match the approved design build.

Test build `0.6.0~dev.4` (2026-12-18, local tag `v0.6.0-dev.4` on
0a2df3d15, `dist/panero_0.6.0~dev.4-1_amd64.deb`): owner page
https://claude.ai/artifact/3Bx9YHZp7tkgpa5UtNtonU (spec
`dev/pages/p25b-dev4.json`, answers in db doc `tests/p25b-dev4`): 16
pictures (the dev.3 requests, the design build K-1–K-7, FM-1), T1
Photos' window on Wayland, T2 the Shift layer's feel, questions D1, T1,
S1 (Shift+F8 = Delete Permanently?), N1 (25B done → Phase 26).
**Answered 2026-12-18: all 18 checks accepted, D1 (a), T1 (a), S1 (a),
N1 (a): 25B is done, start Phase 26.** The owner's notes, done the same
day on `feature/p25b-toolkit` (the 25B fix round, merged forward):

- [x] S1: Shift+F8 = Delete Permanently (beside Shift+Del and Ctrl+Del;
      "Delete F8" in the Shift layer, "Trash" when F8 deletes
      permanently).
- [x] K4: "when text is under, the + and − should have the whole
      height": the zoom control's − and + fill its height.
- [x] A2: "add Edit too": the Photos section of the menu and Quick
      View's footer have **Edit** for one photo (opens Photos in Edit,
      also when the photo is still loading).
- [x] "Add the logo of VS Code where we have Open in VS Code": VS Code
      puts its icon only in `/usr/share/pixmaps` (`Icon=vscode`); Panero
      now searches there after the icon theme (the freedesktop icon
      spec's last place), for every program like it.
- [x] "Saving in the photo viewer should have the Panero look like the
      rest": done in Phase 26 (W1 (a), below): Photos' Print, Create PDF,
      Photo Sheet and the editor's Save a Copy use the kit's Save popup
      and Panero's file chooser.
- [x] The Activity look (above).

### Phase 26 — Panero PDF, step 1 (§2.1, §2.3, §2.4)

**Integrated 2026-12-18** (25B merged in, W1/W2/C1 done; then merged into
`feature/p27-player`); with the owner in test build `0.8.0~dev.1`.

Branch `feature/p26-pdf` (from `feature/p25b-toolkit`, work in advance).
For development, qpdf 11.9 is unpacked without sudo into
`build/sdk-qpdf/usr/bin` (`dev/ENVIRONMENT.md`); the package depends on
`qpdf` (Pages mode, printing a protected PDF) and recommends
`cups-client` (lp). Poppler-Qt5 comes from the existing SDK
(`build/verify-0.1.2-release/sdk`).

- [x] The PDF plugin `panero_pdf` (`app/PdfTool/`, Poppler-Qt5, rendering
      workers, cache of the visible pages ±2):
  - continuous pages and the page column with page pictures (D-057 P1);
  - outline, zoom (Fit Width, Fit Page, 50–400 %, Ctrl+wheel), rotate
    the view, links (inside: jump; web and e-mail: ask first; others are
    not followed);
  - remembers the page per file (the last 50 files);
  - presentation in full screen (F5);
  - the password prompt (Panero's pop-up; never saved);
  - a start page with the recent files when started without a file.
- [x] Search in the document (a worker, from the page being read), and
      copying text (drag, double-click a word, Ctrl+C) (P4).
- [x] Print by sending the PDF itself (P2): Print mode (Ctrl+P; the
      file menu's and Quick View's "Print…" open the window in it) with
      Photos' mode bar and panel: printer, pages (All, This Page, a
      range such as `1-3, 5, 8-`), copies, both sides when the printer
      has them (flip on the short edge), paper chips and More…, Fit to
      Paper or Actual Size; the pages not printed are faded. `lp` gets
      the file (`PaneroPdfPrintJob`, unit test
      `autotests/paneropdfprintjobtest.cpp`); a protected PDF goes as a
      copy opened by qpdf (password on qpdf's stdin) in a private
      temporary folder, deleted when lp has it. Checked on a test
      backend (stub lp, test printers); [ ] a real printer is the
      owner's check. "The marked pages" come with the Pages mode.
- [~] The Pages mode (mockup pages) with the qpdf program:
  - [x] the grid; Rotate Left/Right, Delete, moving by dragging (and
        Alt+arrows, Alt+Home/End); PDFs dropped on the grid are inserted;
        the mode's own Undo/Redo; Cancel asks when something changed;
  - [x] Save: qpdf writes next to the original (a separate process,
        shown in Activity and stoppable there), Panero opens the result
        and checks the page count, copies the original to the Trash and
        puts the new file in place (`PaneroSafeWriter`); Panero's one
        Undo (Ctrl+Z, also in the panel) brings the original back. The
        plugin reaches Undo and Activity through `PaneroToolHost`;
  - [x] Panero's file chooser in the kit (`PaneroFileChooser`, §1.5):
        a mode in the tool's window (Cancel · title · Open), places,
        only the wanted files, Ctrl+L for a typed path, the folders
        used last; used by Open… (start page, header, Ctrl+O) and by
        Insert… (Ctrl+I, after the selected pages); the start page's
        Clear the List;
  - [x] the kit's Save popup (`PaneroSavePopup`, on `PaneroFieldPopup`:
        name, Save in, Other Folder… through the file chooser, numbers
        for several files, the replace question); Extract… (Ctrl+E) and
        Split… (at the selected pages, or every N pages) write new PDFs
        through `PaneroPdfNewFiles` (qpdf, checked, a replaced file to the
        Trash, Activity "Created", Panero's Undo moves them to the Trash);
        Shift selects runs of pages in reading order;
  - [x] Combine into One PDF… (FM-1, DOC-3): the file menu's PDF
        section for two or more marked PDFs; `PaneroPdfCombine` checks
        them on a worker (a PDF with a password or a damaged one is named
        in a Warning popup, nothing written), then the Save popup in
        Panero's window and `PaneroPdfNewFiles`;
  - [x] photos inserted as pages (Insert… and dropping take photos):
        `PaneroPdfPhotoPage` (PdfToolData, unit test) writes each as a
        one-page PDF in a private temporary folder, the size of the page
        before it, turned like the photo, the whole photo inside a 10 mm
        margin at no more than 300 ppi; the page is then inserted like a
        PDF's.
- [x] Create PDF from photos (DOC-4), reusing Print Photos' PDF writer:
      "Create PDF…" in the file menu's Photos section (FM-1), in Quick
      View's footer and in the menu of Photos' Print button; Print mode
      titled "Create PDF" with "Save as PDF" and a Quality choice
      (Original 300 ppi, Smaller 150 ppi); papers A4, Letter … and
      Fill the frame / Whole photo come from Print. [x] Margins (C1 (a)):
      None or Small (1 cm), only in Create PDF, remembered ("PDF
      Margins"). [ ] "The photo's own size" as the page: deferred: Print's
      layout engine has one paper for all pages, a page size per photo
      needs per-page papers there (and in the preview); later, with the
      Photos phase (28) or when the owner asks.
- [x] Quick View on the plugin's engine: Quick View asks the tool service
      for Panero PDF's `PaneroPageRenderer` (loaded with the first PDF it
      shows) and the program links no Poppler any more (start to window
      285 → 258 ms, idle RSS 172 → 167 MB); [x] "Open in PDF" at the same
      page (file menu section "PDF" and Quick View's footer); [x] F3
      opens PDF (F1); [x] the default-program switches (F2): Settings ›
      Desktop Integration › Default programs, "Open photos with Panero
      Photos" and "Open PDFs with Panero PDF", off at first
      (`PaneroDefaultPrograms`, unit test `panerodefaultprogramstest`,
      window test in `gui-settings-test.sh`).

**The owner's answers to the Phase 26 page (2026-12-18, "go ahead and do
all steps" on the recommended answers):** W1 (a) Photos saves through
Panero's chooser and the kit's Save popup (`PaneroSavePopup` gained
formats and a Pictures start; the editor's save question is a
`PaneroPopup`; `paneroprintsavedialog.*` removed); W2 (a) a file the user
agrees to replace goes to the Trash first, also in Photos
(`panerotrashfirst.*`, KIO::trash, then write); C1 (a) Create PDF's
Margins (above). Checks: `gui-print-test.sh` 108 (Margins: the saved
page has a white edge on all four sides), `gui-imageviewer-editor-test.sh`
(Save a Copy in the popup, Replace, the remembered answer).

Window test `dev/scripts/gui-pdf-test.sh` (111 checks; test PDFs from
`dev/scripts/make-test-pdfs.py`, no library; link openers and lp are
stubs, so no browser starts and nothing is printed; test printers come
from `PANERO_PRINT_TEST_PRINTERS`).

Agent decisions (26, owner may change): the page column is the tool's
own list of page pictures with numbers (the kit's strip is a row of
square cells; the Pages grid will share the page model); window titles
"file.pdf — Panero" as in Photos (T1); a very large zoom draws a page
picture of at most 16 MP enlarged (sharp tiles are later work); Open…
is also a header command (first, Ctrl+O; the user can hide it) and the
start page's accent button; the file chooser remembers only folders
from which something was chosen (not where it was cancelled), keeps the
last 5 per tool, and Clear the List also forgets them and the
remembered pages; Insert… puts the pages after the last selected page
(at the end when none is selected); the kit's Save popup uses Panero's
file chooser for Other Folder… (Photos' Print keeps the system's folder
chooser, D-054, until the owner says otherwise: open question); Extract
and Split start in the PDF's folder, name the files "report pages
3-5.pdf" and "report 1.pdf" …; Split asks first how (at the selected
pages, or every N pages) and then for the name; a replaced file goes to
the Trash (Photos' Save replaces without it); Undo of Extract/Split
moves the new files to the Trash (a file they replaced stays there);
in Pages, Ctrl+Z is the mode's own Undo, so Panero's Undo of new files
works after leaving Pages; Shift+click and Shift+arrows in the grid
select a run of pages in reading order (Qt's wrapping list selected a
rectangle); Combine takes the PDFs in the panel's order (the marked
ones), names the file after the first ("report combined.pdf") and
saves in its folder by default (Photos' Print, Create PDF, Photo
Sheet and the editor's copies now use the same popup: W1 (a)); it refuses PDFs that need a password
rather than asking for each (a later step could ask); F2 writes
`~/.config/mimeapps.list` itself, as D-048 does for folders, instead of
`xdg-mime default` (TOOLS-SPEC §1.4): the file is the standard either
way, and Panero needs the previous handler to give the types back
(remembered per type in "Panero Previous Programs <tool>"; a program
the user chose meanwhile is left alone); the switches sit on the
Desktop Integration page, under the file manager's, and a tool is
listed only when its launcher is installed; Create PDF is Photos' Print
mode started with "Save as PDF" (not a mode of its own): the target
stays "pdf" while it lasts, Print… afterwards starts with the printer
or target it had, the Quality choice is remembered, and the notice says
only "Saved X." (no "print at 100 %"); a photo inserted in Pages gets
the size of the page before it (A4 when there is none) so a document
stays one size for printing, turned to the photo, with a 10 mm margin
so a printer's edge cuts nothing; Rotate View is Ctrl+L/Ctrl+R as Photos' rotate keys. Print:
the panel notice and the section titles moved from Photos into the kit
(`PaneroPanelNotice`, `paneroSectionTitle`, `paneroStyleField`); Print
mode stays open after sending, with "Sent N pages to X." as in Photos;
copies always start at 1, the printer, paper, sides and size are
remembered ("PDF Print"); one-sided is sent explicitly so a printer's
two-sided default does not surprise; Fit sends both `print-scaling=fit`
and `fit-to-page` (IPP and older cups-filters queues). Pages: the pages
of a protected PDF cannot be changed (saving would drop its protection,
and a password must not go on qpdf's command line); the open file stays
qpdf's primary input, so its outline and information are kept; the
Pages button is an accent button as Edit in Photos (mockup); KIO does
not say where a copy into the Trash went, so the Trash's newest item
from the file's path is taken for Undo; the Activity history has two
new actions, Changed and Created.

Acceptance:
- the budgets are met with the generated PDFs;
- page operations are verified (count, order, rotation), the original is
  in the Trash, and Undo restores it;
- printing is checked on a PDF printer queue or a test backend;
- window tests and screenshots exist.

Test build `0.7.0~dev.N`.

### Phase 27 — Panero Player and videos in Photos (§3.1, §3.3, §3.4)

Before starting: the owner installs `libmpv-dev`.

Done in advance on `feature/p27-player` (2026-12-16; commits
`77b5775fe`, `22283a749`, `2fd370ac0`, `35ed50c39`; details in
`dev/LOG.md`, the owner's checks in `dev/ADVANCE-WORK.md`):

- [x] The Player plugin on libmpv's render API (`app/Player/`,
  `panero_player.so`):
  - floating controls (M1, mockup player-b) that hide while a video
    plays;
  - the folder as playlist;
  - resume, subtitles, audio tracks, speed (menu), frame steps;
  - the keys;
  - Save Frame (JPEG or PNG through the Save popup, Undo).
  - OpenGL when the GPU draws; drawing in memory on a software
    renderer (llvmpipe) and in the program's windows.
- [x] Audio (M3): cover, tags, the folder as a list, gapless.
- [x] Videos in Photos (PH-1): duration badges, an inline bar, "Open in
      Player"; Edit and Print are off for videos.
- [x] Quick View on libmpv, with "Open in Player" at the same time. Qt
      Multimedia leaves the main binary. F3 opens Player; the Player has
      a default-program switch ("Open videos and music with Panero
      Player": one switch per tool, TOOLS-SPEC §1.5).
- [x] Integrated 2026-12-18: `feature/p26-pdf` merged in (conflicts:
      Photos' CMake list, `closeEvent`; records). The owner's answers
      (D-062): S1 (a) Space plays and pauses a video in Photos, S2 (a) one
      Player window, L1 (a) Ubuntu's GPL-3 libmpv accepted (LICENSING.md,
      debian/copyright, PROVENANCE). Found and fixed while integrating:
      the Player read the file's folder on the GUI thread (a file on a
      stopped cloud drive held the window: `PaneroMediaPlaylist::named`,
      the folder on a worker); Photos' video page raised the window's
      minimum width and GNOME Shell then did not keep a window opened
      maximized (the page's size policy is Ignored).
- [x] The owner's checks in test build `0.8.0~dev.1` (2026-12-19,
      D-063): accepted except video on Wayland (transparent frames in
      memory, ghosted colours of turned phone videos in the OpenGL
      Player), no taskbar icons for the tools, the Activity list opening
      by itself; notes: PDF and Player default after installing, Select
      Text and Hand in PDF. All fixed (LOG 2026-12-19); the Wayland window
      test `gui-wayland-test.sh` (private headless GNOME Shell) covers
      the video and icon findings.
- [x] Test build `0.8.0~dev.2` with the owner (2026-12-19, local tag
      `v0.8.0-dev.2`, `dist/panero_0.8.0~dev.2-1_amd64.deb`): owner page
      `dev/pages/p27-dev2.json` (https://claude.ai/artifact/SwRActV8LZXNdRoFb3QLSo;
      answers in db doc `tests/p27-dev2`): ten pictures, T1 again with the
      owner's own videos (Photos, Quick View, Player), the defaults and
      icons, the Activity button, Select Text and Hand, T5/T6 = dev.1's
      T2 and T3 (printer, Create PDF margins); P1 (Photos the default
      too?) and N1 (26 and 27 done → Phase 28). Measured: PDF first page
      42 ms, video start 368 ms (OpenGL), start to window 281 ms, idle RSS
      165 MB; all window tests and ctest pass (LOG 2026-12-19; the Photos
      window test is on watch). **Tested by the owner (D-064):** all
      accepted, T2–T6 work; T1: video in full screen on Wayland was black
      (fixed in `0.9.0~dev.1`, Phase 28 section). **Phases 26 and 27 are
      done.**

Acceptance:
- video plays within 500 ms;
- the main binary no longer links Qt Multimedia or Poppler (both are in
  plugins; Poppler: done in Phase 26);
- the start time is unchanged;
- generated media fixtures play under Wayland and X11.

Measured in advance (X11 under Xvfb, llvmpipe): a video starts in
~350 ms (OpenGL) and Quick View shows the first frame; `readelf`/`ldd`:
the program links no libmpv, FFmpeg, Qt Multimedia or Poppler; start to
window 245 ms and idle RSS 165 MB (`budget.sh`, the installed
0.6.0-dev.2: 255 ms, 172 MB). Wayland is the owner's check (no weston
here).

Test build `0.8.0~dev.1` (2026-12-18, Phases 26 and 27 together, local
tag `v0.8.0-dev.1`, `dist/panero_0.8.0~dev.1-1_amd64.deb`): owner page
`dev/pages/p26p27-dev1.json` (https://claude.ai/artifact/Js2um4sLioYVB7fTzgfUT8; answers in
db doc `tests/p26p27-dev1`): the nine dev.4 notes, the PDF and Player
pictures of the advance pages, five things to try (sound and GPU, a real
printer, Create PDF's margins, VS Code's icon, the Activity button), N1
(26 and 27 done → Phase 28) and M1 (25A–27 into `main`, no release).
Measured: PDF first page 28 ms (300 pages: 34 ms; budget 300), a video
starts in 319 ms with OpenGL (budget 500; drawn in memory 1.7 s, no
budget), start to window 269 ms and idle RSS 165 MB (`budget.sh`, 5 runs;
the installed 0.6.0~dev.4: 282 ms, 172 MB); the cloud-freeze test also
opens Panero PDF, Quick View of a video and Panero Player on the stopped
drive.

### Phase 28 — Photo work (§4.1–4.3)

- [x] Import (PH-2), built ahead of the dev.3 tests (`app/PhotoImport/`):
  - the device notice on top of the panel (gvfs phones and cameras, KIO's
    mtp:/, cards under /media, /run/media, /mnt with a DCIM folder at the
    top or one level down) and the Import view in place of the panel
    (`PaneroImportPanel`, `PaneroImportView`): the newest first, the new
    ones ticked, those imported before dimmed "Imported", thumbnails for
    what is in view;
  - "new": not in Panero's record of imports (`imported-photos.txt` in
    Panero's data folder) and no file of the same name and size in the
    destination's month folder of the file date;
  - `Pictures/YYYY-MM` by the date taken (videos: the file date), Change…
    with the kit's file chooser (remembered);
  - verified copies (`PaneroImportRun`): one file at a time, staged in the
    destination, hashed while read and read back (≤ 2 GB; larger: the
    size), the device's file date kept, a free name, nothing replaced;
    KIO devices: file_copy, then the device read again for the hash;
    Activity with Stop; one Undo (the copies to the Trash, the month
    folders Panero made removed, the record entries taken out);
  - deleting from the device only when "Delete from the device after
    importing" is ticked, after Panero's Danger question (default Keep).
  Unit test `paneroimportrulestest`, `gui-import-test.sh` (11).
  Not yet: "Import…" in Photos' "⋯" menu (it needs a device list; the
  notice is the way in for now); the content hash for a renamed copy
  (TOOLS-SPEC §4.1 "or the same content hash"; the record covers
  Panero's own imports).

  **Owner check** with the phone (Zorin: gvfs; the KIO path for Plasma's
  mtp:/ is untested).
- [x] Convert & Resize (PH-3): a mode of Photos (header button, the
      photo's menu, FM-1 "Convert & Resize…") for the marked photos or the
      one shown; the panel: format (same / JPEG / PNG / WebP), size
      (Original, E-mail 1600, Web 2048, Custom px or %; never larger),
      quality, Remove location (on for E-mail and Web), names as
      Multi-Rename's pattern, this photo's result and estimated file size;
      Convert… asks with the kit's Save popup (its new folder variant:
      "Converted" next to the photos); the program writes the files with
      two workers through Photos' safe save (`PaneroPhotoConvert`),
      Activity with Stop, one Undo (the files to the Trash, the folder
      removed when Panero made it). Unit test `paneroconverttest`,
      `gui-convert-test.sh` (5), type actions (14).
- [x] The date taken in Multi-Rename (PH-4): `[d]` and `[d:YYYY-MM-DD
      HH.mm.ss]` (the user's letters, not Qt's), the built-in preset "Date
      taken", read on a worker with Photos' `captureForListing` only when
      a mask asks for it (local folders; cloud and remote keep the file
      date), Start waits for it. Unit test and `gui-rename-test.sh` (5).
- [x] The slideshow (PH-6): F5 or the header's Slideshow (and FM-1's
      "Slideshow"), full screen, the marked photos when two or more,
      3/5/10 s and random order (remembered), Space pauses, ←/→ in the
      show's order, Esc ends with full screen; the display kept awake by
      the portal's Inhibit, else org.freedesktop.ScreenSaver
      (`PaneroSlideshow`). Videos in the show come with Phase 27 (MED-1).
      `gui-slideshow-test.sh` (10), type actions (11).
- [x] Star ratings (PH-7, PH2): the strip filter and a Rating column.
  - [x] Reading and writing (`PaneroImageRating`, metadata): XMP Rating
        in JPEG, PNG, TIFF and WebP, `NAME.EXT.xmp` for the others; EXIF
        and Microsoft ratings kept in step; a staged copy checked and
        renamed (as rotation, D-041: file date + 1 s).
  - [x] Photos: the header's Rating menu, Ctrl+Alt + the physical keys
        0–5 (scan code; AZERTY tested), stars in the status line and the
        full screen title, a write queue that never overlaps a rotation,
        stars on the strip and the status line's filter (★ … ★★★★★ or
        more; arrows and slideshows follow it).
  - [x] The panel's Rating column (hidden by default; the header's
        column menu shows it), Sort By "Rating", the info pane's row. The
        panel reads the rating with the date taken (one worker, one
        cache).
- [x] Paste edits to the marked photos (PH-9): "Paste Edit to Marked
      Photos…" in Edit's paste button menu and the photo's menu; asked
      once (Save Copies `NAME-edited.*` / Replace Originals, the original
      to the Trash first, RAW: the sidecar); the crop fitted to each
      photo; one photo after another on a worker in the program
      (`PaneroPhotoEditPaste`), Activity with Stop, one Undo (copies to
      the Trash, originals back with `PaneroTrashCopy`, shared with PDF's
      Pages). `gui-paste-marked-test.sh` (5); PDF 111, editor 11, view 10,
      rating 9, slideshow 10, ctest 34/34 after the change.

- [x] **Integrated 2026-12-19** on `feature/p28-photo-work` (from
      `feature/p27-player`): `feature/p28-photos` up to `94f7f83b2` (13
      files with conflicts, resolved as in the rehearsal; the later
      Phase 29 commits stay for Phase 29). Videos in the slideshow
      (TOOLS-SPEC §3.3, the gap of the integration): a video plays to its
      end or its first 10 s (the bar's Videos menu, remembered).
- [x] The owner's dev.2 findings and requests (D-064): video in full
      screen on Wayland (the Player renders with OpenGL off-screen and
      reads back into a plain window; `gui-wayland-test.sh` 32 checks
      with full screen); the wheel over a video goes on; no "Opening
      image…" while browsing; the Player's strip without marks; Photos
      the default once ("Photos Made Default", unit test); the **Cloud
      button** beside Activity (`PaneroCloudAction`, the Activity button
      for file operations only, toolbar layout 41;
      `gui-cloud-button-test.sh` 17, cloud 18, jobs 26).
- [x] Test build `0.9.0~dev.1` (2026-12-19): page
      https://claude.ai/artifact/UnuMSYBQrwH8qXGbZna4sW (db doc
      `tests/p28-dev1`), `dist/panero_0.9.0~dev.1-1_amd64.deb`, local tag
      `v0.9.0-dev.1`. Window suite 43 scripts, about 955 checks, all pass;
      `test-deb.sh` 119/0; start 260–273 ms (dev.2: 260), RSS 164 MB
      (163). Measurements and details: `dev/LOG.md`.
- [x] **Tested by the owner 2026-12-21 (D-065): Phase 28 done.** Accepted:
      K1–K4, F1, F2, N1, W1, W2, T1, T2, E1–E3; X1–X3 and X5 work.
      Rejected and **taken out**: Import (I1–I3, X4, Q1 = a "completely
      remove the import") and Convert & Resize (C1, C2). The fixes, on
      `feature/p28-photo-work`:
  - [x] Phone browsing (slow or freezing in DCIM › Camera): measured
        read-only on the owner's phone (`dev/scripts/phone-browse-bench.sh`,
        no pictures): Camera (2,158 files) 3.3 s against GIO's 1.1 s.
        gvfs folders are now listed by `gio list` in one request on a
        worker (`PaneroGioListing`, unit test), nothing is listed ahead
        on a phone and a folder just read is not read again at once:
        1.3 s, no stall of the window (a stall trace with
        `PANERO_UI_TRACE`).
  - [x] Marks easier to see: the tools' marks in the file manager's mark
        colour (red, D-047), the strip's badge 24 px with a white ring and
        a shadow, the Mark button's circle in the same red (to confirm
        on the next page).
  - [x] The Rating button showed the zoom's magnifier (with labels under
        the icons every menu button drew it): each header button draws
        its own icon; zoom uses the line magnifier. `gui-rating-test.sh`
        compares the icons with labels.
  - [x] Old-style windows (Multi-Rename and the others):
        `PaneroWindowStyle` gives every dialog window the pop-ups' design
        when it is first shown; Multi-Rename's Start is Rename, its
        pattern parts chips; combo and spin boxes draw their own chevrons;
        greyed text readable in dark. `gui-dialog-inventory.sh` takes the
        bigger windows too (32–41).

### Phase 29 — Finishing touches (§2.2, §3.2, §4.3)

Before starting: the owner installs `libavformat-dev` (the FFmpeg
libraries themselves come with libmpv). Done.

Integrated 2026-12-21 on `feature/p29-work` (from
`feature/p28-photo-work`, with the 0.9.0~dev.1 fixes): `feature/p28-photos`
(after `94f7f83b2`) and `feature/p29-trim` merged; conflicts resolved with
Import and Convert gone (Similar and Markup in Photos' mode list, Fill &
Sign's layer before the Hand in the PDF view, Trim with the Player's
folder read on a worker, the type-actions test's Edit before the video).

- [x] Markup in Edit (PH-5), built ahead: Edit's fourth tool, "Markup"
      (Select, Arrow, Rectangle, Ellipse, Text, Highlight, Blur,
      Pixelate; six colors; Small/Medium/Large; Remove All Markup). The
      items are in the recipe (`PaneroEditRecipe::markup`, units of the
      turned photo like the crop), so they crop, turn and flip with the
      photo, are painted last into previews, saves (also in bands) and
      prints, and are kept in the RAW sidecar (recipe version 6); Paste
      Edit leaves them out. The data and painting are the tool kit's
      `ToolKitMarkup` (`PaneroMarkupOps`, ready for DOC-7); the drawing is
      `PaneroMarkupLayer` over the canvas. Unit tests `paneromarkuptest`
      (10) and `paneroimageedittest::markupFollowsThePhoto`;
      `gui-markup-test.sh` (4). Open: DOC-7 uses the same items on PDF
      pages.
- [x] PDF Fill & Sign (DOC-5, DOC-6), highlights and notes (DOC-7, P3),
      built ahead: "Fill & Sign" in Panero PDF's header opens a mode of
      the reader (`PaneroPdfFillMode`): Cancel, Undo, Redo, the tools
      Fill · Sign · Notes, Save; a panel on the right. Fill: editors over
      the form's fields (line, text box, check box, radio, combo, list;
      Tab in page order). Sign: signatures drawn on a pad or from a photo
      (slider for the paper), kept in `~/.local/share/panero/signatures`
      (folder 700, files 600); placed, moved, resized with the
      proportions kept; the panel and the notice say it is a picture,
      not a digital signature. Notes: Highlight (the selected text),
      Note, Arrow, Rectangle, Ellipse, Text with Markup's tiles, colours
      and sizes (`PaneroToolTile`/`PaneroSwatch` moved to the kit). Save:
      Poppler writes the values and notes (standard annotations) into a
      copy, qpdf `--overlay` lays the signatures over the pages (a
      QPdfWriter page per signed page at its displayed size, right on
      turned pages), the copy is checked (pages, values), the original
      goes to the Trash, Panero's Undo brings it back; protected PDFs are
      refused. `paneropdfdocument.cpp` is built as gnu++17 (Poppler's
      form header; agent decision, LOG). Unit test `paneropdffilltest`
      (8, the form fixture `panerofixtureform.h`, also
      `panero-fixture-pdf --form`); `gui-pdf-fill-test.sh` (36).
      Owner checks: real forms, the saved files in other readers
      (Okular, a browser, Adobe Reader), signing with a real touchpad or
      pen, whether Fill & Sign should be an accent button like Pages.
- [x] Trim (MED-3, M2), built ahead on `feature/p29-trim` (from
      `feature/p27-player`): Trim is the Player's mode (`PaneroTrimMode`;
      the accent Trim in the header, "Trim…" in a video's file menu and
      Quick View's footer, `--position trim`): Play Selection; "Keep
      0:02.0 – 0:06.5 · 4.5 s · starts at the nearest key frame"; Cancel
      and Save Clip…; the timeline (`PaneroTrimTimeline`: key frames read
      on workers, two accent handles, the rest dimmed, the play head;
      I/O at the play head, Home/End). The start snaps to the nearer key
      frame when let go (the one before when the one after leaves under
      100 ms). Save Clip… asks with the Save popup ("NAME 0.02.0-0.06.5.ext"
      next to the video) and cuts in the helper program `panero-trim`
      (libavformat stream copy into the source's container: video, sound
      and subtitles, the tags and the turn; fsync), so a damaged video
      cannot take Panero down; the clip is read back (length, streams)
      before it is put in place; Activity with Stop; Panero's Undo puts it
      in the Trash; a file of the same name (the original too, if chosen)
      goes to the Trash first. The file menu got the Video and Audio
      sections (Open in Player, Trim…). Unit test `panerotrimcuttest`
      (10; fixtures `player/keyframes.mp4`, `-turned.mp4`, `.mkv`);
      `gui-player-trim-test.sh` (38), `gui-type-actions-test.sh` (11).
      Owner checks: phone videos (iPhone HEVC, Android), the clips in
      other players and on a phone, a long film, whether the snapping
      note is clear, Cancel beside Save (as Pages and the mockup).
- [x] Similar photos (PH-8), built ahead: "Find Similar Photos" in the
      photo's menu opens a mode of Photos (`PaneroSimilarMode`): the
      folder's local photos read on all cores at 640 px (a 64-bit
      difference hash, the Laplacian variance, the date taken; module
      `PaneroImageSimilar`, unit-tested); a group is photos within 10 s of
      the one before with a hash at most 12 bits apart; the sharpest is
      starred; Keep the Best (a group, every group) marks the others; the
      header's "Move N to Trash" moves the marked photos in one job (one
      question when "Confirm Trash" is on), one Undo brings them back.
      `gui-similar-test.sh` (5).
- [x] Integration fix: Similar Photos leaves the folder's videos out and
      pauses a playing one (`gui-photos-video-test.sh` 27).
- [x] Test build `0.10.0~dev.1` with the owner (2026-12-21): page
      https://claude.ai/artifact/LJMo11fTPoaymzJZzyLnjL (db doc
      `tests/p29-dev1`; spec `dev/pages/p29-dev1.json`),
      `dist/panero_0.10.0~dev.1-1_amd64.deb`, local tag `v0.10.0-dev.1`.
      Window suite 46 scripts, about 1,030 checks, all pass; ctest 41/41;
      `test-deb.sh` 119/0; start 258 ms (dev.1: 260), RSS 165 MB (165).
      Details: `dev/LOG.md`.
- [x] **Tested by the owner 2026-12-21 (D-066): Phase 29 done.** All
      pictures accepted (D3, D5 not marked: shown again), X1–X6 work;
      Q1–Q4 = a. The fixes, on `feature/p29-work` (2026-12-22):
  - [x] Q2: Fill & Sign an accent button with its name beside Pages (the
        PDF window 1160 px wide by default, so Print and Properties stay
        in the header; the search field 180 px).
  - [x] Q3: Cancel beside the main button in Fill & Sign, Print's crop
        step and the file chooser; TOOLS-SPEC §1.1.
  - [x] The PDF file icon: Papirus's Adobe Acrobat mark replaced by
        Panero's (the text page in red, `fetch-papirus-icons.sh`).
  - [x] Tabs in Panero PDF (`PaneroTabbedWindow` in the kit): a second PDF
        as a tab, tabs dragged out into windows and back, the close
        question; `gui-pdf-tabs-test.sh` (27, light and dark).
  - [x] Drop-down lists (the owner's note during the round): lists under
        their fields with whole rows again, in styled windows and pop-ups
        (settings 39, popups 52).

### Phase 30 — File manager (§5, §7)

Built in advance on `feature/p30-files` (from `feature/p28-photos`, not
merged; order of the items: the type's actions first, then FM-4, FM-3,
FM-5, FM-6, FM-2, the first-start assistant, FM-8 last; agent decision,
LOG 2026-12-16).

- [x] FM-1 complete for every type (on this branch: Extract Pages…, Send
      by E-mail…, the Archive row with Extract To…; Video's Trim… and
      Save Frame… come with the Player branches). Owner checks: the
      menus and Quick View's footers.
- [x] The search bar (FM-2), grown from `KrSearchBar`: Find (Ctrl+F, the
      toolbar's Search) on top of the panel, Subfolders and Inside
      Documents, the Type, Date and Size chips; the results are the
      panel's own virtual folder with a Folder column; Esc returns;
      LocalSearch/Tracker over D-Bus for the folders it indexes, the
      direct search elsewhere; Baloo not asked. Krusader's window is
      Tools › Advanced Search… (Ctrl+S). Owner checks: the owner's own
      Documents with "Inside Documents" (the index's speed and answers),
      the Home folder by name (time), the layout in a narrow panel (the
      Folder column's width), the "virt:" path bar, whether Undo after a
      Trash in the results should bring the row back (it brings the file
      back; the row comes back with the next search). Not built: the
      30-second estimate before a long scan (the status counts and Stop
      instead).
- [x] Duplicates (FM-3), over the other panel as Quick View. Owner
      checks: a real folder of photos with copies (the time a large
      folder takes, the keep rules, Undo); whether Esc should close the
      list (it does, as the search results will) or only go back to the
      files as in Quick View.
- [x] Recent and the pinned defaults (FM-4), which can be hidden. Owner
      checks: Recent with the owner's own recent files (GNOME's list),
      whether a click on a recent file should open it instead of showing
      it in its folder (it shows it: the sidebar navigates).
- [x] Metadata columns with KFileMetaData (FM-5), hidden by default.
      Owner checks: the owner's own music, videos and photos (values,
      the speed of a large folder); which columns fit a panel.
- [x] What takes space (FM-6), over the other panel as Duplicates, the
      radial map as the second view; Tools' Disk Usage opens it (no
      window). Owner checks: the owner's Home and `/` (how long it takes,
      the folders not counted), the map, Move to Trash and Undo.
- [x] Copy Share Link (FM-9). Owner checks: a real OneDrive, Google
      Drive and Dropbox link (a file in `test-panero`), the expiry popup.
- [x] Send by E-mail (FM-10). Owner checks: Thunderbird or Evolution
      with real attachments; a web mail (the "Show the Files" way).
- [x] The first-start assistant (§7, FS1): six steps (way of working,
      look, your folders, cloud drives, open with Panero, ready), each
      with Skip; Set Up Later starts at once with the defaults of the
      steps not done; Help › Welcome Assistant… shows it again (Cancel
      and Apply there). Cloud drives and Open with Panero are Linux
      only. Owner checks: the texts; whether Set Up Later on the first
      step should give the commander marking (it does: Krusader's
      default mouse selection, as before the assistant); Connect a cloud
      drive (Add Cloud opens after the window); the text size as "List
      rows" (Compact, Comfortable, Spacious).
- [x] Other programs' dialogs (FM-8), last: `panero-portal` (the desktop
      portal's FileChooser backend) starts Panero's chooser in its own
      window; on any fault (no program, no window within 5 s, a crash)
      the request goes to the dialog the desktop had, so a program never
      loses its dialog. The switch (Settings › Desktop Integration, off)
      writes the user's portals.conf and gives it back. Fault tests:
      `gui-portal-test.sh` 47. The minimum part was already true (Print's
      Open opens the PDF itself; every "Show in folder" goes to a panel).
      Owner checks: Firefox, Chromium and a Flatpak app on the owner's
      Zorin after the switch and a new sign-in (a real `.deb` is needed:
      the portal reads backends only from /usr/share); GNOME's dialog
      when Panero's is turned off again; Wayland (the dialog is not tied
      to the program's window there); the places (Home, Documents,
      Downloads, Desktop, Pictures, folders used last, drives — not the
      sidebar's pins); the extra choices some programs offer (not shown:
      their first value is answered).

- [x] **Integrated 2026-12-22** on `feature/p30-work` (from
      `feature/p29-work`, D-066): `feature/p30-files` merged (rerere had
      most resolutions; Import and Convert & Resize kept out: Panel no
      longer links `PhotoImport`, `panerophotoconvert.cpp` is not built,
      no Convert among the photo actions); the PDF tool keeps its tabs and
      gets Extract Pages…'s "pages" position (the file in a tab, in
      Pages); `paneroui.rc` 43, the toolbar layout 41.
  - [x] Integration fixes: the first-start assistant's "Open with
        Panero" shows the tools on at the first start (they become the
        default programs then, D-063, D-064) and a box left off stays off
        (it was turned on 2 s later); the cloud-button test finds its
        drive from the sidebar's trace (Recent moved the section); the
        type-actions test with the video, the archive and Edit.
- [x] Test build `0.11.0~dev.1` with the owner (2026-12-22): page
      https://claude.ai/artifact/TZYnbUmXgNPF1XV4n1bkbn (db doc
      `tests/p30-dev1`; spec `dev/pages/p30-dev1.json`; p30-advance's
      Q1–Q8 with it, Q9 where the tabs sit, N1),
      `dist/panero_0.11.0~dev.1-1_amd64.deb`, local tag `v0.11.0-dev.1`.
      Window suite 56 scripts, 1,357 checks, all pass; ctest 47/47;
      start 266 ms (0.10.0~dev.1: 267), RSS 167 MB (165). Details:
      `dev/LOG.md`.

- [x] **The owner's test of 0.11.0~dev.1 (D-067, N1 b):** A1 Extract
      Here into a folder named like the archive; X6 Send by E-mail starts
      the mail program itself and offers another when it fails; X9 the
      portal switch offers Restart the Portal Now; Find's Name column can
      grow past the panel; Q6 a (Set Up Later gives Two panels), Q8 a
      (the chooser's places are the pins); Q1–Q5, Q7, Q9 as built.
      Window tests: send-mail 31, portal 54, type-actions 24, search 44,
      first-start; details in `dev/LOG.md`.
- [x] **Found by the owner 2026-12-22 (0.10.0~dev.1; the same code is
      in 0.11.0~dev.1): Panero freezes while copying photos from the
      phone.** Fixed in `0.12.0~dev.1` (D-067), the owner's check is on
      the page `p31-dev1` (X3). The phone's Camera folder was open in one tab; navigating
      in the second tab to the destination froze the whole window for
      minutes, and Photos could not be opened from Files meanwhile.
      Evidence and reasons: `dev/LOG.md` 2026-12-22, "The phone freeze".
      For the next fix round, first:
  - [x] No KIO worker threads: `qputenv("KIO_ENABLE_WORKER_THREADS",
        "0")` in `main()` before the first job (KIO 5.115 runs `file:/`
        jobs in threads by default, and killing such a job deletes the
        thread on the GUI thread, which waits for the thread's current
        command to end). Measure start, copies of many small files and
        the budget; window test with a slow FUSE folder (cancel a listing
        and a copy there; the window must keep answering).
  - [x] The sidebar's folder tree must not list a phone (gvfs) folder
        through KIO and FUSE: list it like the panel (`gio list`, D-065),
        or stop the tree at the phone's top folders.
  - [-] Copying from and to a phone through GIO (`gio copy`/`g_file_copy`
        on `mtp://`, in a worker or a helper process, with progress and
        Cancel), not through the FUSE path, where every file costs about
        0.4 s. **Not built** (D-067, measured: 10 photos FUSE 2.3 s, gio
        1.3 s, KIO in a process 3.0 s; the window no longer waits):
        `dev/IMPROVEMENTS.md`.
  - [x] Handing over to the running Panero (Photos, the tools, folders
        from other programs) waits at most about 3 s instead of D-Bus's
        25 s (the viewer even tries twice: 50 s), then opens in a
        process of its own.
  - [ ] Owner check (page `p31-dev1`, X3): copy a folder of photos from the phone to the
        computer while browsing in the other tab; Photos from Files while
        a copy runs.

### Phase 31 — Panero Text (§8)

- [x] The specification: `dev/TOOLS-SPEC.md` section 8.1, written in
      advance on 2026-12-17 with the page `p31-text-options` (X1–X7,
      pictures from the mockup on `mockup/txt`, never merged). The page
      was not answered; the owner asked for the phase to be built
      (2026-12-22), so the recommended answers apply (D-067).
- [x] The tool, based on KTextEditor (2026-12-22, on `feature/p30-work`):
      `app/TextTool/` (`panero_text` plugin, `PaneroTextTool`,
      `PaneroTextDocument`), F3/F4/Shift+F4 and Open in Text in the
      file manager and Quick View (`ListPanelFunc::openText`,
      `PaneroTypeActions::Type::Text`), the menu entry with 33 text
      types and "Text Made Default". KTextEditor's headers were unpacked
      into the build SDK without sudo (`dev/ENVIRONMENT.md`). Agent
      decisions against §8.1's text: D-067. Window test
      `gui-text-test.sh` (52, light and dark, with an editor program
      set in Settings keeping F4); the cloud freeze test opens a text
      file on the stopped drive.
- [ ] Test build `0.12.0~dev.1` with the owner: page
      https://claude.ai/artifact/W8KoxrVhqnVtbVYdv32wfu (db doc
      `tests/p31-dev1`; the dev.1 fixes, Panero Text, X1–X7 to try,
      Q1–Q3, N1). Merged into `main` before the answers (D-068).

### Qt 6 phase (when triggered, D-056)

- [ ] At every phase end, check the triggers and log the result.
- [ ] When a trigger fires:
  1. Format Panero's Krusader files like upstream.
  2. Merge upstream (the newest release or `master`) and resolve the
     conflicts.
  3. Build with Qt 6/KF6 and fix Panero's spots.
  4. Change the packaging for Ubuntu 26.04, and the Windows build for
     MSYS2 KF6.
  5. Run a full test round, then make an owner test build.

### Outside this plan

- **Options and future ideas** (`dev/IMPROVEMENTS.md`, DIRECTION
  section 6):
  - PH-10;
  - FM-12;
  - DOC-8 to DOC-10;
  - MED-5 and MED-6;
  - a background process for copies (C1 b);
  - the TXT details, decided in phase 31.
- **Rejected:**
  - FM-7 tags;
  - PH-11;
  - DOC-11;
  - MED-7;
  - a fresh start from a newer Krusader.

## Phase 21 — Review, cleanup and viewer redesign (D-035, D-036)

Plan, findings and exit criteria: `dev/REVIEW-2026-12.md` (sections 5
and 10).

- [x] R0 Record the development principles (`AGENTS.md`, D-035).
- [x] R0 Review the changes since Preview 13; measure the editor and decoder.
- [x] R0 Write the review and implementation plan with questions Q1–Q13.
- [x] Owner answers Q1–Q13 and approves the plan (D-036).
- [x] R1 Documentation restructure (Q12 = documentation only):
  - [x] `dev/archive/` with the plan history, original brief and handoff
        material (moved with `git mv`);
  - [x] `CONTRIBUTING.md`, `dev/ARCHITECTURE.md`, this shorter plan;
  - [x] one dependency list (`dev/build-deps.txt`) for README, CI and
        `bootstrap-host.sh`;
  - [x] decision status index in `dev/DECISIONS.md`; `AGENTS.md` reading
        order; `dev/ENVIRONMENT.md` reduced to the machine baseline.
- [x] V0 Large-image fixtures and benchmark baseline; fix C1 (size limits)
      and H5 (prefetch reuse); decode at displayed size × device pixel ratio.
      Numbers: `dev/TEST-REPORT.md`. The editor's own 32 MP save limit
      stays until the render engine (V4).
- [x] V1 Viewer controller/session/edit session/render engine (no visible change).
- [x] V2 Real-build UI prototypes; owner chose the header bar and
      confirmed the Q5 and Q8 notes (D-037).
  - [x] View mode: three layouts (labels, header, floating) with the
        settled parts (zoom toggle, title, theme background, strip),
        screenshots by `dev/scripts/make-viewer-prototypes.sh` (now
        `make-viewer-screenshots.sh`), decision
        page https://claude.ai/artifact/PPr2tS6f8mMbMVfne1M4NS
        (db doc `decisions/viewer-layout-v2`).
  - [x] Owner chooses the layout and confirms the two notes (D-037).
  - [x] TurboJPEG: linked statically, no runtime dependency (D-037);
        headers from `libturbojpeg0-dev` (or `dev/scripts/local-sdk.sh`).
  - [ ] Edit mode and crop tool prototypes (moved to the start of V4).
- [~] V3 View mode redesign and direct rotation → `0.2.0~dev.2` test package.
  - [x] Header bar as the only layout (D-037 order), prototype code
        removed, notices over the photo instead of the status bar,
        context menu on the photo, tooltips with shortcuts.
  - [x] Full screen: black, floating controls that hide after 2 s,
        double-click leaves full screen.
  - [x] Safe write sequence (fsync, read-back, unchanged check, Trash
        copy before an atomic rename) for Replace original (M5).
  - [x] Direct rotation: lossless JPEG (TurboJPEG), Orientation-tag
        fallback, pixel-exact PNG/TIFF/BMP/lossless WebP, Edit for the
        rest (Q2); Ctrl+Z through Panero's Undo.
  - [x] Strip: shared thumbnail cache, no reload after delete (M6).
  - [x] Launcher without a photo opens Panero in Pictures (N8, H3);
        window activation (H8).
  - [x] Window tests, screenshots, `0.2.0~dev.2` package (dist/, 2026-12-02).
  - [x] Owner tests the package (page https://claude.ai/artifact/8xHu562ZDtWqYZ16M266CS);
        results and answers in D-038.
- [~] V3.1 Fixes from the owner's test (D-038) → `0.2.0~dev.3` test package.
  - [x] Rotate on Ctrl+L / Ctrl+R (T2).
  - [x] Double-click and middle click switch full screen; middle click
        can be turned off in Settings › Mouse & keys (T9, owner check).
  - [x] Full screen in Edit; status line at the bottom instead of the
        header title; labels Previous, Next, Trash.
  - [x] One save window: Discard Edits, Cancel, Save a Copy…, Replace
        Original; 100% quality and metadata by default, Advanced; the last
        choice is the default (T11, N5).
  - [x] Release workflow runs only by hand; test builds get tags (D-038).
  - [x] Package `dist/panero_0.2.0~dev.3-1_amd64.deb` (built from
        2aefc9950; test-deb 118/0/1, lintian clean).
  - [x] Owner tests `0.2.0~dev.3` (page https://claude.ai/artifact/N2gSZNniBxUwF8qQrEovcy):
        results and answers in D-039; tagged `v0.2.0-dev.3` on 2aefc9950.
- [~] V3.2 Fixes from the owner's V3.1 test (D-039) → `0.2.0~dev.4`.
  - [x] Double-click goes back to Panero (D1 b); middle click full screen.
  - [x] Saved copy joins the strip after its original, no switch (R8).
  - [x] Header buttons one height with labels under icons; Edit and Zoom
        drawn in one piece; zoom chevron inside the button.
  - [x] Full screen: own strip setting (hidden by default, remembered),
        strip chevron, bar expanding to all header commands, round arrows.
  - [x] Usage: old log entries archived, shorter reading order (D-039).
  - [x] Package `0.2.0~dev.4` (from f13cf56e7; test-deb 118/0/1 after a
        rerun, the first run hit a DNS outage), tag `v0.2.0-dev.4`.
  - [x] Owner tests `0.3.0~dev.2` on
        https://claude.ai/artifact/2dUjm8c1eabvNtfoNB4Mo7: results and
        answers in D-040.
- [x] 0.2.0 from `v0.2.0-dev.4` (D-040 V1): tag `v0.2.0`, package
      `dist/panero_0.2.0-1_amd64.deb` (21/21 tests in the build, lintian
      clean, test-deb 118/0/1 with the upgrade from 0.1.2). Not published.
- [~] V4 Editor core (render engine, tone model, crop/straighten, unified
      Edit mode, Resize with px/%/cm/mm/in) → `0.3.0~dev.2`, `0.3.0~dev.3`.
      Starts with screenshot prototypes on a decision page (D-038 D2); the
      owner reviews them with `0.2.0~dev.4` (D-039).
  - [x] Tone model v2 in linear light (Exposure in stops, Contrast,
        Highlights, Shadows, Whites, Blacks, Temperature, Tint, Vibrance,
        Saturation); recipe v2 in the XMP sidecar, v1 migrated (H6).
  - [x] Render: geometry and tone stages, cached geometry for previews,
        parallel orient/Lanczos/tone. Bench (16 threads): tone step ~16 ms
        at 3840 px, preview geometry ~80 ms, 24 MP export ~0.4 s (was
        14 s); editor saves up to 64 MP (C2; C1 for the editor up to 64 MP).
  - [x] Panel on the right: Adjust / Crop / Resize; new sliders (value
        field, default mark, colour tracks, double-click reset, careful
        wheel); aspect chips + Landscape/Portrait; straighten ±45° in 0.1°;
        Resize in px, %, cm, mm, in keeping the crop's proportions.
  - [x] Edit stays open on the next photo (H7).
  - [x] Three edit header prototypes; owner chose B (D-040), A and C
        removed; Cancel next to Save.
  - [x] Crop tool rework (H2, 8.2): whole rotated photo visible, frame
        axis-aligned and kept inside the photo, eight handles with resize
        cursors, move by dragging inside, fine grid while straightening,
        Apply Crop/Enter/double-click applies, Esc reverts the tool's steps
        (D-040). Recipe sidecar v3.
  - [x] Owner's 0.3.0~dev.2 findings (D-040): Compare, folding histogram,
        Percent with one Scale field, copies in other folders, full screen
        strip below the photo, Advanced: remove GPS, keep file date; flat
        icons.
  - [x] Above 64 MP: saved in bands (D-042).
  - [x] Package `dist/panero_0.3.0~dev.2-1_amd64.deb` (editor preview,
        all three layouts; built from e12489ad1, test-deb 118/0/1, lintian
        clean), tag `v0.3.0-dev.2`.
  - [x] Package `dist/panero_0.3.0~dev.3-1_amd64.deb` (from ffbe1af7f;
        tests in the build pass, lintian clean, test-deb 118/0/1), tag
        `v0.3.0-dev.3`.
  - [x] Owner tests `0.3.0~dev.3` on
        https://claude.ai/artifact/P2fjLRukH9tVoStufVvwfo: results and
        answers in D-041.
- [~] V5 (D-041) → `0.3.0~dev.4`.
  - [x] Smooth straightening (the canvas turns the level photo), no
        checkerboard; Compare only while held.
  - [x] Histogram handles (Blacks, Exposure, Whites); Auto Light and Auto
        Colour; Sharpen (recipe sidecar v4). Vibrance existed since V4.
  - [x] Custom crop ratio; labelled rotate and flip buttons.
  - [x] Rotation keeps the file date (one second later); full screen
        strip chevron on the strip's bar; icons without clip paths, viewer
        icon PNG sizes and no split.
  - [x] Package `dist/panero_0.3.0~dev.4-1_amd64.deb` (from e46aa22ee;
        tests in the build pass, lintian clean, test-deb 118/0/1), tag
        `v0.3.0-dev.4`.
  - [x] Owner tests `0.3.0~dev.4` on
        https://claude.ai/artifact/XisHNcxvjJTwF4LECQG3TG: results and
        answers in D-042 (N1 = a: finish 0.3.0).
- [~] V5.1 (D-042) → `0.3.0~dev.5`.
  - [x] RGB histogram; Panero-style fields; viewer icon two colours.
  - [x] Zoom in Edit (buttons, at the pointer, full-detail preview);
        wheel only for a clicked slider or field.
  - [x] Noise Reduction and Colour Noise (recipe sidecar v5).
  - [x] Saves above 64 MP in bands, up to 256 MP (C1 for the editor).
  - [x] Package `dist/panero_0.3.0~dev.5-1_amd64.deb` (from 2bc307ff7;
        tests in the build pass, lintian clean, test-deb 118/0/1), tag
        `v0.3.0-dev.5`.
  - [x] Owner tests `0.3.0~dev.5` on
        https://claude.ai/artifact/Ri1aNjNo5StoujNtCjftL9: results and
        answers in D-043 (V2 = a after one more test from `main`; D3 = d).
- [~] V5.2 (D-043) → `0.3.0~dev.6` from `main`.
  - [x] Histogram: one brightness curve again; a better one is on the
        improvements list (`dev/IMPROVEMENTS.md`).
  - [x] `feature/viewer-redesign` merged into `main` (local).
  - [x] Package `dist/panero_0.3.0~dev.6-1_amd64.deb` (from the merge
        commit dab7ae79f on `main`; tests in the build pass, lintian clean,
        test-deb 118/0/1), tag `v0.3.0-dev.6`.
  - [x] Owner tests `0.3.0~dev.6` on
        https://claude.ai/artifact/S7QnWSuwCaZBqLEPU9uiDu: all checks
        work; R1 = a (D-044).
- [x] V6 Release preparation (D-044).
  - [x] Release notes `dev/release-notes/v0.3.0.md`.
  - [x] 0.3.0 from `v0.3.0-dev.6` on `release/0.3.0`: version, one What's
        New section, metainfo, changelog, README; tag `v0.3.0`; package
        `dist/panero_0.3.0-1_amd64.deb` (21/21 tests in the build, lintian
        clean, test-deb 118/0/1); merged into `main`. Not published.

## Phase 24 — Product direction and master plan (planning, done)

Planning only: no application code, no migration, no release (owner's
brief, 2026-12-06). Research, proposals and questions:
`dev/DIRECTION-2026-12.md`.

- [x] Round 1 research: the project's history and the owner's decisions,
      rules extracted from what works, five workflows, 45 candidate
      functions evaluated, boundaries per tool, the tool family, an
      architecture assessment, Qt 6/KF6 timing, icon drafts
      (`dev/mockups/tool-icons/`).
- [x] Round 1 decision page https://claude.ai/artifact/Cmfon5x947Eav5HGCcVorP
      (db doc `decisions/direction-round1`; source
      `build/owner-page-direction-r1/`, not committed), 18 questions.
- [x] Owner answered round 1 → D-055 (all as recommended, with
      additions: PH-5/7/8/9, FM-4/5/6/8/9/10; FM-7 rejected; crash
      fallback for running operations; the viewer gets polished too, not
      copied as it is). A4 (Qt 6) was reopened.
- [x] Round 1b research: Qt 6 and a newer Krusader, measured with trial
      merges of upstream 2.9.0 and `master` and the packages available on
      Zorin 18 (DIRECTION section 9.4).
- [x] Round 1b page https://claude.ai/artifact/D6xgjj5js5knN6Fvjrz3te
      (db doc `decisions/base-round1b`; source
      `build/owner-page-base-r1b/`, not committed), questions B1–B3.
- [x] Owner answered round 1b → D-056 (merge upstream; Qt 6 when Zorin
      has KF6 or a trigger fires; upstream fixes now).
- [x] Approved rules in `dev/STYLE.md` ("Rules for every tool"), approved
      architecture in `dev/ARCHITECTURE.md` section 7, ideas not planned
      and rejected ones in `dev/IMPROVEMENTS.md`.
- [x] Round 2: the functional specification `dev/TOOLS-SPEC.md` (the
      tool kit and the viewer's polish K-1–K-7, PDF, Player, photo work,
      file management, crash safety, first start, Markdown, budgets);
      mockups shot from the real build (local branch `mockup/round2`,
      `PANERO_R2_MOCKUP`, never merged); decision page
      https://claude.ai/artifact/Hi4gvWN4sUf86hk3N8ynzB (db doc
      `decisions/round2`; source `build/owner-page-round2/`, not
      committed), 16 questions and the proposed phases 25–31.
- [x] Owner answered round 2 → D-057 (all as recommended except PH1:
      imports go to `Pictures/YYYY-MM`); `dev/TOOLS-SPEC.md` approved.
- [x] Master plan (the section "Master plan: the tool family" above), the
      handoff ("How to work") and the starting prompt (in `dev/LOG.md`,
      2026-12-07). Phase 24 is done.

## Phase 23 — Print Photos (D-051) — done, merged into `main` 2026-12-08

Plan, rules and steps: `dev/PRINT-PLAN.md`. Branch `feature/print-photos`.

- [x] Data: sizes, papers, layout, packing, conflicts, resolution
      (`app/Print/paneroprintlayout.*`), unit test `paneroprinttest` (11).
- [x] Output: photo loading with saved RAW edits, PDF, images, printer,
      test sheet (`paneroprintrender.*`).
- [x] Window (`paneroprintwindow.*`, `paneroprintsheetview.*`): printers
      and their papers in workers, move, crop, problems with a way out.
- [x] Hooks: viewer Ctrl+P and photo menu, panel file menu "Print…".
- [x] User guide "Printing photos", What's New 0.5.0.
- [x] Window test `gui-print-test.sh` (31 checks; PDF photo measured at
      300 dpi: 1772 × 1182 px for 15 × 10 cm).
- [x] Test build `0.5.0~dev.1` (tag `v0.5.0-dev.1`, local):
      `dist/panero_0.5.0~dev.1-1_amd64.deb`, 22/22 in the build, lintian
      without E/W, test-deb 118/0/1 with the upgrade from 0.4.0.
- [x] Owner page for 0.5.0~dev.1 (https://claude.ai/artifact/HgzJnGzbn1BeNSBPfBex2r):
      not submitted; the owner asked for a redesign instead (2026-12-05):
      inside the image viewer, no system file dialog, a large crop with
      zoom, no own margin, real lab sizes (9 × 13 = 8.9 × 12.7 cm, 10 × 15
      = 10.2 × 15.2 cm, …), fewer presets, custom size.
- [x] Redesign proposal with mockups and research (`dev/PRINT-PLAN.md`
      §8): https://claude.ai/artifact/NdZyzckNddyAeZVxGvkzh5 (db doc
      `decisions/print-redesign`, questions R1–R7).
- [x] Owner answers R1–R7 → D-052 (supersedes the window parts of D-051),
      all as recommended; gap adjustable. Also: the system title bar back
      by default, Settings › Appearance › Wayland window (D-052).
- [x] Print mode in the viewer (`dev/PRINT-PLAN.md` §8): unit test 12,
      window test `gui-print-test.sh` 39.
- [x] Test build `0.5.0~dev.2` (tag `v0.5.0-dev.2`, local):
      `dist/panero_0.5.0~dev.2-1_amd64.deb`, 22/22 in the build, lintian
      without E/W, test-deb 118/0/1 with the upgrade from 0.4.0.
- [x] Owner test: https://claude.ai/artifact/XV5NxFchua9uZcDKyodQcR (db doc
      `tests/print-dev2`): P3, P4, P8, P9, T2 work; P1, P2, P5, P6, P7, T1
      problems; W1 = a (overruled by the T1 note: keep Wayland and drops),
      N1 = b (another test build). Summary in `dev/LOG.md` (2026-12-05).
- [x] Owner answers to the proposal
      https://claude.ai/artifact/WhSZ3vPQwFAQmk6gminwVg (db doc
      `decisions/print-sheet`, S1–S5, T1, N1) → D-053, all as recommended
      except S5 = b (JPEG sheets without an edge).
- [x] Print… and Photo Sheet… (`dev/PRINT-PLAN.md` §9), the crop step
      with `PaneroCropTools` shared with Edit (zoom also in Edit's crop),
      the strip's three badges, the GNOME window fix (`PaneroResizeBand`,
      GNOME's pointer; the Wayland setting removed). Unit test 13, window
      test `gui-print-test.sh` 57.
- [x] Test build `dist/panero_0.5.0~dev.3-1_amd64.deb` (from 17f3fb3b3,
      tag `v0.5.0-dev.3`, local): build tests 22/22, lintian without E/W,
      test-deb 118/0/1 (upgrade from 0.4.0). Window tests: print 57,
      imageviewer-editor 11, -view 10, -panel 19, panel 73, settings 24,
      help 34.
- [x] Owner tests `0.5.0~dev.3` on
      https://claude.ai/artifact/4yaBKDew6v5A4xZ47ZXwV7 (db doc
      `tests/print-dev3`): P1, P2, P4, P5, S3, S4, E1 work; P3 measured
      at the end; S5 not tried; N1 = a (fix, then merge, no release).
      Problems: S1 the Print button's arrow too small (click opens the
      menu); S2 saving must ask for a name and folder; T1/T2 wants the
      X11 title bar with drops (not possible on GNOME, D-049/D-050);
      notes: size chips in the crop panel, Custom always shown (grayed),
      Enter applies the size, "3.5 × 4.5" instead of Passport; later
      message: closing an unsaved sheet must ask.
- [x] Owner answers the proposal
      https://claude.ai/artifact/KFQeHVWGxYnnkrzr1sHSyn (db doc
      `decisions/print-dev3`): all as recommended → D-054.
- [x] Fixes (D-054, `dev/PRINT-PLAN.md` §10): Panero's Save popup
      (`PaneroPrintSaveDialog`), closing the viewer with unsaved print
      work asks (the mode is shown again), the Print button opens its
      menu, the size chips in the crop step, Custom always shown, Enter
      applies a size, "3.5 × 4.5".
- [x] Test build `dist/panero_0.5.0~dev.4-1_amd64.deb` (from 50dc08af3,
      tag `v0.5.0-dev.4`, local): build tests 22/22, lintian without
      E/W, test-deb 118/0/1. Window tests: print 77, imageviewer-editor
      11, -view 10, -panel 19, panel 73, settings 24, help 34; ctest 23.
- [x] Owner tests `0.5.0~dev.4` on
      https://claude.ai/artifact/8wcsLJYU3qL5rysTpWGU1y (db doc
      `tests/print-dev4`): all 11 checks work, P3 and S5 not tried; N1
      (a) merge into `main`, no release, but calibrate first.
- [x] Calibration prepared (`dev/PRINT-PLAN.md` §11): charts from
      `dev/scripts/make-print-charts.py` (in `dist/calibration`), the
      unit test `calibrationChain` (5 × 6 on a 10 × 15 JPEG, then on A4:
      50 × 60 mm), lab size checked (10 × 15 = 4 × 6 in = 101.6 × 152.4).
- [x] Owner measured the prints (2026-12-08, in the chat): portrait
      sizes exact; the 10 × 15 JPEG has the lab size. Problems: landscape
      sheets print wrong on the HP; the HP's right edge cuts ~2.5 mm more
      than it reports; Print's Save JPEG… shows no paper and does not say
      what it saves on.
- [x] Owner answers https://claude.ai/artifact/GGAcud8N9bjrTiTGZKDMrr
      (db doc `decisions/print-calibration`): all (a), E1 only right and
      bottom → D-058. Built (`dev/PRINT-PLAN.md` §12): upright pages for
      printers with landscape sheets turned by Panero, 6 mm free at the
      right and bottom on printers, Sheets as JPEG Files in Print and a
      "No paper" note for lab files.
- [x] Test build `dist/panero_0.5.0~dev.5-1_amd64.deb` (tag
      `v0.5.0-dev.5`, local): build tests 22/22, lintian without E/W,
      test-deb 118/0/1. Window tests: print 83, imageviewer-editor 8,
      -view 10, -panel 19, panel 73, settings 24, help 34; ctest 23.
- [x] Owner tests `0.5.0~dev.5` on
      https://claude.ai/artifact/XR1ZfdecVveaTzSANVYEEE (db doc
      `tests/print-dev5`): L1, L2, E1, J1 all work (2026-12-08).
- [x] Merged `feature/print-photos` into `main` (N2, no release).
- [x] Merged `main` into `feature/p25a-base` (2026-12-08): only the
      version and record files conflicted; the code merged cleanly.

## Phase 22 — Public beta preparation

Review, findings (IDs FS, WD, IC, UX, IV, RL, PF, PK, PR), priorities and
decisions: `dev/BETA-REVIEW-2026-12.md`; wording rows W-01…W-90:
`dev/BETA-REVIEW-2026-12-wording.md`; screenshots:
`dev/screenshots/beta-review-2026-12/`.

- [x] Review of 0.3.0 with a clean profile (first start, menus, dialogs,
      settings, search, Quick View, viewer and editor, German locale),
      the earlier UX review, open decisions and packaging (2026-12-03).
- [x] Decision page https://claude.ai/artifact/5Ez5CVEfSAxRZG7FF9YnBw
      (db doc `decisions/beta-readiness`): B01–B27, checks X1–X6.
- [x] Owner answers recorded as D-045 (2026-12-03).
- Branch `feature/public-beta` from `main`; test builds `0.4.0~dev.N`.

Stage A — blockers and bugs (B07, B15, B16, B17):
- [x] A1 First start on Linux applies the default window size (FS-1);
      the Name column keeps a minimum width (UX-1).
- [x] A2 Delete safety: no Trash → always ask "Delete permanently?"
      with the explicit text, key bar "Delete" there (RL-1, B16); no
      question for the Trash by default; explicit permanent question
      (RL-2, B15).
- [x] A3 Window titles (WD-5), doubled tooltip shortcut (UX-8), "No jobs"
      (WD-8), sidebar scroll bars and cut text (IC-5), temp folder
      (RL-5), Help › User Guide on GitHub (UX-9, B17; X4: the handbook
      does nothing on Zorin).
- FS-2 and UX-6 did not reproduce on the owner's desktop: no change.

Stage B — first start, defaults, wording, look (B06, B08–B14, B18–B21):
- [x] B1 One-page first start with three ways of working, Appearance,
      More options, Krusader import checkbox; the choice in Quick
      Settings (FS-3, FS-4).
- [x] B2 New-profile defaults: pins Documents/Downloads/Pictures, hidden
      files off, check badge on, rwx hidden, Panero Line, toolbar
      without Compare/Pack/Unpack in the order Back, Forward, Up.
- [x] B3 Wording catalogue W-01…W-90, "Mark", US English, "…", status
      bar "11 items (4 files, 7 folders) · 19.6 KiB · 2 marked, 57 B";
      `dev/STYLE.md`.
- [x] B4 English interface for the beta; translations optional (B06).
- [x] B5 Look refresh: prototypes on an owner page (`0.4.0~dev.3`), the
      owner's choices built in `0.4.0~dev.4` (D-048).

Stage C — cloud and devices (D-045 owner notes):
- [x] C1 Better cloud badge, also on thumbnails.
- [x] C2 Viewer on cloud drives: opening and browsing download the
      photo, one ahead; no "Load image" per photo.
- [x] C3 Phones (MTP, AFC): drive list, drive buttons, sidebar
      "Devices"; gvfs on GNOME-based desktops, KIO mtp on Plasma.

- [x] Test build `0.4.0~dev.1` (A, B1–B4, C1–C3; also IC-4, UX-11, UX-13,
      UX-16, RL-6): `dist/panero_0.4.0~dev.1-1_amd64.deb`, tag
      `v0.4.0-dev.1`, test-deb 118/0/1.
- [ ] Owner tests it on https://claude.ai/artifact/JME3X1niWs33q9mW7y6LWU
      (phones, cloud photos, the desktop look; N1/N2 for the prototypes).
- [x] Owner tested `0.4.0~dev.1`: D-046.
- [x] Fix round → `0.4.0~dev.2` (D-046; package and tag `v0.4.0-dev.2`,
      test-deb 118/0/1; owner page
      https://claude.ai/artifact/Awj2cGJ91zv9N4RMtL4CBN): classic selection in blue
      without badge; drive buttons on; Compress/Extract on the toolbar
      (one panel: Extract asks where); radio bullets for size menus;
      phones through gvfs (`gio`) or KIO by real name; viewer Undo brings
      a trashed photo back; strip thumbnails of loaded cloud photos;
      archive delete failure reported. (Movable delete questions moved to
      B5 with their new design.)
- [x] Owner tested `0.4.0~dev.2`: D-047 (gray inactive selection, "One
      panel, commander", no check badge by default, phone names, cloud strip
      thumbnails; question about Panero as the system's file dialogs).
- [x] B5 prototypes built (2026-12-03, `0.4.0~dev.3`): `PANERO_TOP=a|b|c`
      (top of the window), `PaneroDeleteQuestion` (real, movable, in use),
      `PANERO_ACTIVITY=a|b` (Activity flyout or window, sample data in
      `PaneroActivityData::sample()`); owner page with screenshots and
      commands: https://claude.ai/artifact/2cFL49SiqnDqvbQmmPgkag (db doc
      `decisions/beta-b5-prototypes`); package `dist/panero_0.4.0~dev.3-1_amd64.deb`,
      tag `v0.4.0-dev.3`, test-deb 118/0/1. Waiting for the owner's choice
      (T1, D3, A1, F1, N1) and checks S1, W1, B1, P1, V2, D2.
- [x] Owner's answers (D-048): keep the current top (icons only, text an
      option, never mixed); the delete question stays and non-empty folders
      get one question in the same design; Activity = flyout plus window
      with real data; Panero as the default file manager (step 1) in the
      beta; then the AppImage. Fixes: phones through gvfs first (KIO as the
      fallback), cloud deletion always asks, drag & drop into Flatpak apps.
- [x] Built (2026-12-04, `0.4.0~dev.4`): prototypes removed;
      `PaneroActivity` (JobMan: file jobs, renames, history file) and
      `PaneroActivityView` (flyout and window), cloud part in
      `PaneroCloudTransfers` (rclone rc, through a `Sink`, so Cloud does not
      link JobMan); the jobs menu is gone; Activity button shows cloud
      transfers and problems; `PaneroDefaultFileManager` and Settings ›
      Desktop Integration; `PaneroDeleteQuestion::askNonEmptyFolders`;
      `PaneroPortalMimeData`. New window test `gui-filemanager-test.sh`.
- [x] Stage D AppImage built and tested (2026-12-04, commits da89746b5 and
      the launcher fix after it): `dev/scripts/build-appimage.sh`,
      `test-appimage.sh`, `fetch-appimage-tools.sh`, `dev/appimage/tools.sha256`,
      release.yml job, README/LICENSING/CONTRIBUTING sections,
      `PaneroAppImage` (bundled kiod5 when the desktop has none). See LOG.
- [x] Final dev.4 packages (2026-12-04, commit 45a42fc3f, tag
      `v0.4.0-dev.4`): `dist/panero_0.4.0~dev.4-1_amd64.deb` and
      `dist/Panero-0.4.0-dev.4-x86_64.AppImage` (126 MB). AppImage test in a
      clean ubuntu:24.04 without KDE: no library missing beyond desktop
      basics, --version, bundled kiod5, window tests panel 66/66, jobs 20/20,
      quickview 40/40, imageviewer view and editor, filemanager 20/20.
      Found on the way: drive buttons for container bind mounts (/etc/hosts …,
      also in toolbox/distrobox) — hidden now.
- [x] Owner tests `0.4.0~dev.4` together with the AppImage: page
      https://claude.ai/artifact/Ckxy3u9hQpEfjrGZJwQp5T (db doc
      `tests/beta-dev4-appimage`; 12 checks A1–A4, D2, D3, T1, P1, F1, DD,
      AI1, AI2; question N1 = next step, recommended: fixes, then Stage E).
      Submitted 2026-12-04: 8 work; problems D3 (clipped title), DD, F1, P1
      (F1/P1 re-checked by the owner after a restart); Activity window text
      drawn twice; N1 = b (fixes, then H1; other distributions later). Answers
      and the owner's screenshots: `build/owner-feedback-dev4/` (not
      committed: they show the owner's file names). Recorded as D-049.
- [x] Fix round after dev.4 (D-049, 2026-12-04): phone through gvfs (the
      folder name keeps the host's case); a running Panero comes to the
      front for "Show in folder" and folders from other apps (X11 user time
      + task-bar activation; `gui-raise-test.sh` with GNOME Shell); log-out
      note under the default file manager switch; delete question title not
      cut off; Activity window rows in two lines (no text over the name,
      from where to where, items, speed), no frame around the clicked
      history cell, "All activity" shows a paused copy; the flyout closes by
      itself after a short copy. Drag & drop: Panero's portal transfer
      checked end to end with the Flatpak Firefox (`gui-dnd-flatpak-test.sh`,
      X11); on the owner's Wayland desktop the XWayland bridge is the
      suspect: native Wayland to be tried by the owner (dev.5 page).
- [x] H1 (D-046, D-049 N1 = b): USER-GUIDE.md rewritten (2,630 words, was
      5,585), with the Activity and Desktop Integration (log-out note); the
      owner reads it on the dev.5 page (Help opens the published copy).
- [x] Test build `0.4.0~dev.5` from 1ba9c0d5b, tag `v0.4.0-dev.5` (local):
      `dist/panero_0.4.0~dev.5-1_amd64.deb` (21/21 tests in the build,
      lintian without E/W, test-deb 118/0/1 with the upgrade from dev.4),
      `dist/Panero-0.4.0-dev.5-x86_64.AppImage` (126 MB; clean-container
      test: no library missing, kiod5 bundled, panel 67, jobs 23, quickview
      40, imageviewer view and editor, filemanager 20). Host: ctest 22/22,
      panel 68, jobs 23, filemanager 21, raise 6, dnd-flatpak 3, settings 24,
      fileops 17, quickview 40, help 34, cloud 12, dialog 4,
      imageviewer-panel 19.
- [x] Owner tests dev.5 on https://claude.ai/artifact/XyG3pYrvSEUncL2BtF8KeM
      (db doc `tests/beta-dev5`; source `build/owner-page-dev5/`, the new
      guide as `guide.html` there): P1 (phone connected), F1, D3, AW
      (Activity window), AF (flyout closes), H1 (the guide), DD1–DD3 (Panero
      as a Wayland window: `QT_QPA_PLATFORM=wayland panero`, drops, taskbar,
      title bar, "Show in folder"); W1 = which window (recommended: Wayland
      if the drops work there), N2 = next step (recommended: fixes, then
      Stage F and the release candidate 0.4.0~rc.1; other distributions are
      the owner's, later). Submitted 2026-12-04: all work except AW (wording too literal) and DD3
      (X11 Panero cannot drop: confirms the bridge); W1 = a, N2 = a; note:
      the left panel's columns stay fixed. Recorded as D-050.
- [x] Fixes after dev.5 (D-050): Wayland window on GNOME desktops
      (`QT_QPA_PLATFORM=wayland;xcb` when the plugins are there; .deb
      recommends qtwayland5); Activity titles "Copying 3 items from
      Downloads to Documents"; columns follow the window in both panels
      (dragged edges move width between neighbours, key `Fit Columns`; panel
      test section "columns"); About shows "0.4.0 Beta".
- [x] Stage F for the beta: README (beta note, what it does, new
      screenshots from `make-screenshots-host.sh` with demo photos), issue
      templates, SECURITY.md, release notes with known limitations
      (`dev/release-notes/v0.4.0.md`, title "Panero 0.4.0 — Public Beta"
      via release.yml), one What's New section for 0.4.0.
- [x] Release 0.4.0 prepared: full test run green; `dist/panero_0.4.0-1_amd64.deb`
      (21/21 in the build, lintian without E/W, test-deb 118/0/1 with the
      upgrade from 0.3.0), `dist/Panero-0.4.0-x86_64.AppImage` (126 MB;
      clean container: nothing missing, panel 72, jobs 24, quickview 40,
      imageviewer view and editor, filemanager 20); tag `v0.4.0` on
      e0aa0fbf2; `feature/public-beta` merged into `main`.
- [x] Published 2026-12-04: `main`, `feature/public-beta` and the tags
      pushed; Discussions and private vulnerability reporting on;
      release.yml run 47418398281 (publish) made
      https://github.com/NorbCraft/panero/releases/tag/v0.4.0 — title
      "Panero 0.4.0 — Public Beta", not a pre-release, Latest, seven
      assets checked.

Stage D — AppImage (B03–B05): spike, KDE parts, integration, CI job,
licence and source notes.

Stage E — tests (B23): VMs (Ubuntu 24.04 GNOME, Mint 22 Cinnamon,
Kubuntu 24.04, Fedora KDE and GNOME), failure round, .deb and AppImage
side by side.

Stage F — presentation (B24, B26): README, screenshots, issue templates,
Discussions, SECURITY.md, release notes and known limitations,
`dev/IMPROVEMENTS.md`.

Stage G — release candidate `0.4.0~rc.1`, acceptance criteria (B27),
owner check, publish when the owner says so.

## Checks waiting for sample files

The owner checks these when the files are at hand (D-038):

- P2 (phone, after P1 passed in dev.5): with the system's MTP access not
  working, the phone is still reachable through `mtp:/` in Panero.

- T4: rotating the owner's own RAW photo (and HEIC, lossy WebP) opens
  Edit; Save Edit writes the XMP sidecar, Export a Copy a JPEG. (Covered
  with a CR2 fixture in `gui-imageviewer-editor-test.sh`.)
- T12: large camera photos (24–100 MP) open quickly, zoom to 100% stays
  sharp, rotation saves within about a second (bench: 324 ms at 24 MP,
  1.3 s at 100 MP).

## Known problems

- **Phone (MTP) freeze** (owner, 2026-12-22, 0.10.0~dev.1 and
  0.11.0~dev.1): fixed in 0.12.0~dev.1 (D-067), waiting for the owner's
  check with the phone (page `p31-dev1`, X3).
- Owner pages as local files (2026-12-11): `xdg-open
  build/owner-pages/<id>.html` did not open the page for the owner
  (Firefox as a Flatpak; not investigated yet, owner: "do not fix it
  now"). Until then the owner gets the page in a way that works for them
  and pastes Copy summary.
- `dev/scripts/gui-followup-test.sh` (2026-11-30) stops after its second
  check: its fixed click position on the folder name no longer matches
  the toolbar since the beta. Same on 0.5.0~dev.4, so not a regression;
  rewrite it on `lib/tool-window-test.sh` when the panel is next touched.

Image viewer and editor (details and evidence: `dev/REVIEW-2026-12.md`
section 5; fixed in the phase named):

| ID | Problem | Phase |
|---|---|---|
| C1 | ~~photos above 33.5 megapixels do not open; the editor cannot save above 32 MP~~ fixed in V0 and V5.1 (256 MP in bands) | — |
| C2 | ~~editor too slow at full-screen sizes~~ fixed in V4 (tone step 16 ms, 24 MP export 0.4 s) | — |
| H1 | ~~rotating enters Edit mode and needs a save dialog~~ direct lossless rotation since V3 | — |
| H2 | ~~straightening crops and re-zooms at every step; range only ±15°~~ fixed in V4/V5 | — |
| H3 | ~~the viewer launcher without a file exits at once~~ opens Panero in Pictures (V3) | — |
| H4 | ~~edit preview at 2048/1600 px~~ screen size, full detail when zoomed (V4, V5.1) | — |
| H5 | ~~a prefetched photo is decoded again when browsing quickly~~ fixed in V0 | — |
| H6 | ~~tone adjustments work on gamma-encoded values~~ linear light since V4 | — |
| H7 | ~~Edit mode ends when switching photos~~ fixed in V4 | — |
| H8 | ~~the viewer window is not raised or activated when reused~~ raised and activated, launch token forwarded (V3) | — |
| H9 | ~~marks and delete logic duplicated~~ one controller since V1; the window class is still large | V3/V4 |
| M3–M7 | ~~zoom, full screen controls, Replace Original sequence, strip, title~~ fixed in V2/V3 | — |
| M1–M15, L1–L8 | other medium and low findings | per the review |

Elsewhere:

- Reported by the owner (D-055), not yet analysed:
  - ~~The Activity flyout sometimes stays open after a copy has
    finished.~~ Fixed in 25A (973408189).
  - ~~Cancelling the creation of a ZIP archive leaves the partial archive
    behind.~~ Fixed in 25A (a37d4e59c).
  - ~~"Open" in the notice after saving in Prepare for Print opens the
    system's file manager.~~ Fixed in 25A: "Show in Panero".
- Upstream Krusader fixed about 40 bugs after 2.9.0 that Panero still
  has: crashes in bookmarks, archives that do not open, ISO images, sort
  order, tabs (list: `git log v2.9.0..upstream/master`; DIRECTION section
  9.4). Taking them over is question B3 (D-056).
- The DocBook handbook in `doc/` still describes Krusader; Panero's user
  documentation is `USER-GUIDE.md`.

## Backlog (carried over, not scheduled)

- Image viewer improvements and ideas (histogram, print sizes, the tests
  waiting for large and RAW photos): `dev/IMPROVEMENTS.md`.

- [File manager usability review](UX-REVIEW-2026-12.md) completed for five
  Linux user profiles (kept unchanged as a historical assessment). Every
  recommendation is mapped in `dev/BETA-REVIEW-2026-12.md` section 13.

- Image viewer **Photo view** per panel (`dev/IMAGE-VIEWER-PLAN.md`
  section 8, milestone M10).
- Five upstream fixes that need an owner decision because they change
  behaviour (`dev/BACKPORTS.md`, "Owner decision").
- Cloud drives: tests with disposable accounts signed in by the owner.
- A full pass over the original Krusader menus, F-key bar, Synchronizer,
  search, archives and remote protocols.
- Owner desktop checks still open from 0.1.2: title bar on Zorin, scaling,
  clipboard and browser drag and drop; the purge/reinstall checkpoint.
- Noise reduction in the editor (declined for 0.3.0, D-036 Q9).
- Windows round: bring Windows up to date with the Linux releases.
