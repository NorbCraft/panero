# Decisions

Format: `D-NNN — title (date, status)`. Supersede rather than edit.

## Index

Status as of 2026-12-23. "Partly superseded" means the later decision
replaces only the parts named; the rest still applies. Update this table
when a new decision supersedes an older one.

| Decision | Subject | Status |
|---|---|---|
| D-001 | Base on Krusader 2.8.1 (Qt5/KF5) | active (confirmed by D-007) |
| D-002 | Standalone GitHub repository | active |
| D-003 | Version mapping | partly superseded: asset names by D-010; version numbers since 0.1.1 by D-023/D-024 |
| D-004 | Repository layout | active (archive folder added 2026-12-01) |
| D-005 | Tests | active |
| D-006 | Test isolation | active |
| D-007 | Base 2.8.1 plus backported upstream fixes | active |
| D-008 | Rebranding scope | active |
| D-009 | Commander input model | active; the default for new profiles superseded by D-045 (no preselection) |
| D-010 | Packaging and release mechanics | active |
| D-011 | kde-cli-tools only suggested | active |
| D-012 | Toolbar and sidebar refinements | partly superseded by D-013 (toolbar) |
| D-013 | Preview 3 look and toolbar | active |
| D-014 | Preview 4 (cloud, Quick Settings) | partly superseded by D-016 (rclone) and D-045 (default icons) |
| D-015 | Windows toolchain | active |
| D-016 | Safe cloud sign-in | partly superseded by D-017 (Google Drive client ID) |
| D-017 | Smooth cloud browsing | partly superseded by D-018 (watcher, revalidation) |
| D-018 | No drive access from the GUI thread on cloud drives | active |
| D-019 | Preview 11 scope | active |
| D-020 | Preview 12 | active |
| D-021 | Explorer menu timing | superseded the same day (shipped in preview 12) |
| D-022 | Preview 13 | active |
| D-023 | Panero Image Viewer | partly superseded: versions by D-024; viewer UI by D-034 and the redesign (D-035, D-036) |
| D-024 | Panero 0.1.1 | partly superseded by D-025 (no apt repository) |
| D-025 | 0.1.1 follow-up answers | active |
| D-026 | Yellow Papirus folders | superseded by D-027 |
| D-027 | Blue Papirus folders | active |
| D-028 | Quick View on the right | active |
| D-029 | Linux follow-up after test.2 | active (Zorin frame: D-031) |
| D-030 | Linux follow-up after test.3 | active |
| D-031 | System frame on Zorin | superseded by D-050 (Panero is a Wayland window on GNOME desktops) |
| D-032 | Test.4 follow-up on previews and transfers | active |
| D-033 | Combined activity; Linux 0.1.2 release | active (the one button and flyout for files and cloud: superseded by D-064; the window stays combined) |
| D-034 | Image viewer review and editor | partly superseded by D-036 (redesign: toolbar options, strip toggle) |
| D-035 | Development principles; December 2026 review | active |
| D-036 | Owner answers to the December 2026 review | active |
| D-037 | View mode layout (header bar), the V2 notes, static TurboJPEG | active |
| D-038 | V3 test results; save window; releases stay local until the owner publishes | active; T9 double-click superseded by D-039 |
| D-039 | V3.1 test results: double-click back to Panero, saved copies in the strip, full screen strip and bar, test-build tags | active; R8 copies in other folders superseded by D-040 |
| D-040 | 0.3.0~dev.2 test: editor layout B, 0.2.0 made, crop tool, Advanced GPS and file date, version order | active; Compare click-to-keep superseded by D-041 |
| D-041 | 0.3.0~dev.3 test: histogram handles, Auto Light/Colour, Sharpen, fast straightening, rotation keeps the date, viewer icon | active; viewer icon colours superseded by D-042 |
| D-042 | 0.3.0~dev.4 test: RGB histogram, zoom in Edit, wheel rules, noise reduction, saves above 64 MP, finish 0.3.0 | active; RGB histogram superseded by D-043 |
| D-043 | 0.3.0~dev.5 test: brightness histogram, no more detail tools, merge into main, 0.3.0 after one more owner test | active |
| D-044 | 0.3.0~dev.6 test: 0.3.0 made locally; next a review with small fixes as 0.3.1, to be released | partly superseded by D-045 (the next release is the 0.4.0 public beta, not 0.3.1) |
| D-045 | Public beta: 0.4.0 "Public Beta", .deb + AppImage, first start, wording, Panero Line, delete safety, cloud photos, phones, look prototypes | active; supersedes D-009's default mouse mode for new profiles and D-014 I1's default icons; toolbar contents (B19) partly superseded by D-046; check badge default (B20) superseded by D-047 |
| D-046 | 0.4.0~dev.1 test: classic selection in blue, drive buttons on, Compress/Extract on the toolbar, phones through gvfs or KIO by real name, Activity redesign for the beta, look prototypes next | active |
| D-047 | 0.4.0~dev.2 test: gray selection in the inactive panel, a fourth way of working (one panel, commander), phone name from the phone, cloud strip thumbnails from what is already downloaded, no check badge by default, B5 prototypes next | active; the phone order (KIO first when KDE's service holds the phone) superseded by D-048 |
| D-048 | B5 answers and 0.4.0~dev.3 test: current top kept (icons only, text as an option, never mixed), the Panero delete question kept and used for non-empty folders too, deleting on cloud drives always asks, phones through the system first with mtp:/ as fallback, Activity flyout with "Open in a window", Panero as the default file manager in the beta, drag & drop into Flatpak apps fixed | active |
| D-049 | 0.4.0~dev.4 and AppImage test: fixes (phone through gvfs, window to the front, delete question title, Activity rows), the flyout closes after short operations, from where to where in the Activity window, native Wayland to be tried for drag & drop, then the shorter guide; other distributions later | active (the flyout opening by itself: superseded by D-063) |
| D-050 | 0.4.0~dev.5 test: Panero is a Wayland window on GNOME desktops (drops into Flatpak apps), the usual wording for the Activity titles, columns follow the window in both panels, then release 0.4.0 as the public beta | active |
| D-051 | Print Photos (Phase 23): one window with photos, sheet and output; exact sizes, never resized silently; printer, PDF and images for photo services; test build 0.5.0~dev.1 with the choices C1–C5 open | window parts superseded by D-052 |
| D-052 | Print Photos redesign: a Print mode in the image viewer (Crop and Sheet tabs, photos chosen in the strip), real lab sizes, no own margin, automatic Borderless, no gap by default; the system title bar back by default with a setting for the Wayland window | crop, tabs and title bar superseded by D-053 |
| D-053 | Print… (one photo per paper) and Photo Sheet… (several photos and sizes; sheets as JPEG for labs); the crop is Edit's Crop with zoom; strip badges hollow/filled green; no edge on lab sheets; Panero stays a Wayland window on GNOME with GNOME's pointer and an 8 px grab band | active |
| D-054 | 0.5.0~dev.3 test: Panero's own Save popup (name and folder) for PDF and JPEG, closing unsaved print work asks, the Print button opens its menu, size chips in the crop panel, Custom always shown, "3.5 × 4.5"; the Wayland window stays as it is | active |
| D-055 | Product direction round 1: a file manager with a family of tools (Photos, PDF, Player, later Text), everyday finish then hand over, shared tool kit first, plugins loaded on first use, Poppler + qpdf program + libmpv, chosen PH/FM functions, crash fallback for running operations; Qt 6 (A4) reopened | active (A4 superseded by D-056) |
| D-056 | The base: merge upstream Krusader (no fresh start); switch to Qt 6/KF6 when Zorin has KF6 (expected Zorin 19, 2027) or a trigger fires, port-ready rules until then; take upstream's bug fixes now | active |
| D-057 | The tools in detail (round 2): viewer polish K-1–K-7 with a design build first, PDF continuous with a page column, PDF printed as PDF, notes with forms, text selection, floating player controls, key-frame trim, audio in Player, imports to Pictures/YYYY-MM, star ratings, F3 opens the tools, content search via the desktop index with fallback, portal dialog with fallback, pop-ups in the foundation, operations journal, first-start assistant; phases 25–31 | active |
| D-058 | Calibration fixes: printers always get an upright page (Panero turns landscape sheets), at least 6 mm free at the right and bottom on printers, Print offers Sheets as JPEG and says lab files have no paper; test build 0.5.0~dev.5, then merge | active |
| D-059 | FM-11 pop-ups: one-field questions, F5/F6 (both modes), File exists (Enter = Keep Both), KIO's read/write questions, the forms and Properties become Panero pop-ups; big tool windows wait for their phases, only their titles and texts are fixed | active |
| D-060 | 0.6.0~dev.2 tested: backports B1 in Phase 30, B2 archive-only fix, B3 delete errors as pop-ups, B4/B5 only if Claude's own check shows the problem; fix round 0.6.0~dev.3 (queue name, Split off Ctrl+P, port arrows, continued copy incomplete, packing progress), then 25A is done; Claude tests itself and owner pages show screenshots to accept | active |
| D-061 | 0.6.0~dev.4 tested, 25B done: the Activity button's look is a setting (ring, percentage and time left = default, small card), Shift+F8 deletes permanently, Edit in Quick View and the menu; Phase 26: Photos saves through the kit's Save popup and Panero's chooser (W1 a), a replaced file goes to the Trash first everywhere (W2 a), Create PDF gets Margins (C1 a; the photo's own paper size deferred) | active (the Save popup's "system folder chooser" in D-054 superseded) |
| D-062 | Phase 27 integrated: Space plays and pauses a video in Photos (S1 a), one Player window (S2 a), Ubuntu's GPL-3 libmpv accepted: the package as a whole follows GPL-3, Panero's own code stays GPL-2.0-or-later (L1 a); one test build 0.8.0~dev.1 for Phases 26 and 27 | active |
| D-063 | 0.8.0~dev.1 tested: video fixed on Wayland (opaque frames, bilinear chroma, main graphics chip first, turned videos shown upright), tool icons in the taskbar, Panero PDF and Player made the defaults once at the first start, a new copy stays in the Activity button, Select Text and Hand in Panero PDF, quit signals handled on the main thread; another round 0.8.0~dev.2 (N1 b), main unchanged (M1 b) | active (M1 b superseded by D-068) |
| D-064 | 0.8.0~dev.2 tested, Phases 26 and 27 done: a Cloud button beside Activity (the Activity button for file operations only), video in full screen on Wayland read back into a raster window, the wheel past a video, no "Opening image…", no marks in the Player's strip, Photos the default once (P1 a), Phase 28 integrated with videos in the slideshow; test build 0.9.0~dev.1 | active |
| D-065 | 0.9.0~dev.1 tested, Phase 28 done (N1 a): Import (PH-2) and Convert & Resize (PH-3) taken out; marks in the mark colour (red, as the file manager's), larger; header buttons show their own icon (Rating had the zoom's); phone folders listed by GIO, nothing listed ahead in gvfs; old-style windows in Panero's style; Phase 29 next, one test build 0.10.0~dev.1 | active (PH-2 and PH-3 of D-057 and TOOLS-SPEC §4.1, §4.2: dropped) |
| D-066 | 0.10.0~dev.1 tested, Phase 29 done (N1 a): marks red (Q1 a), Fill & Sign an accent button beside Pages (Q2 a), Cancel beside Save in every mode (Q3 a), the key-frame note as it is (Q4 a); PDFs get Panero's own file icon (Papirus drew Adobe Acrobat's mark); Panero PDF opens several PDFs as tabs that can be dragged out into windows and back; drop-down lists drawn under their fields again; Phase 30 integrated, test build 0.11.0~dev.1 | active (TOOLS-SPEC §1.1 "Cancel on the left": superseded) |
| D-067 | 0.11.0~dev.1 tested (N1 b, another round): Extract Here into a folder named like the archive (A1), Send by E-mail starts the mail program itself and offers another when it fails (X6), the portal switch offers to restart the portal (X9), the Name column can be widened past the panel in Find's results, Set Up Later gives "Two panels" (Q6 a), the chooser's places are the sidebar's pinned folders (Q8 a); the phone freeze fixed (KIO worker processes, the folder tree stops at a phone, 3 s hand-overs; GIO copies not needed, measured); Phase 31 Panero Text built with the recommended answers X1–X7 (owner: the last phase for now, then fixes; Qt 6 later); test build 0.12.0~dev.1 | active (TOOLS-SPEC §8.1: settings in the tool's View › More, KTextEditor's own saving, binary files get a message, a user's editor program keeps F4) |
| D-068 | Phases 25–31 merged into `main` after the last check of 0.12.0~dev.1 (owner, 2026-12-22); a full review of `main` by another agent follows; supersedes M1 b of D-063 (`main` only with a release) | active |
| D-069 | 0.12.0~dev.1 tested (N1 b, another round): Panero Text is the only viewer and editor (Krusader's viewer, editor, Lister and per-panel sidebar removed), photos opened from other programs show in a new tab of the left panel, open windows come to the front on Wayland, the Name column widens only to its longest name, Panero's Open and Save dialog looks like Panero itself (Pinned, Recent, Cloud, Devices, Folders, the path bar) and stays above the program's window; programs that draw their own dialog keep it; Panero works with Files hidden; the frozen VS Code was the sound system, not Panero; test build 0.12.0~dev.2 | active (supersedes the viewer and hex view parts of TOOLS-SPEC §8, the Name column part of D-067) |
| D-070 | The full review answered (page `review-012`) and 0.12.0~dev.2 tested, every check accepted: everything marked "now" in 0.12.0~dev.3, "next" in dev.4, "later" in an extra dev.5; one Panero by default (Q1 a), Extract asks as Copy does (Q2 a), a message with Undo after moving to the Trash (Q3 a), a question before a public Google link (Q4 a), no AppImage in the next release (Q6 b), a short second review before the merge (Q9 a); the dialog gets thumbnails, the list and a preview; then a proposal for a Panero cloud icon in the system tray, not built yet | active; supersedes "several Paneros" of D-069 and the AppImage of D-045 |
| D-071 | One test build with all the fixes of the review (0.12.0~dev.3 has what dev.3, dev.4 and dev.5 would have had); no builds in between | active; changes the builds of D-070 |
| D-072 | Choices made while fixing the review's findings | active; corrects D-067 (how Panero Text saves) |
| D-073 | The next public release is 0.5.0; after it the last number grows | active; supersedes "versions only increase" (D-038, D-040) for versions that were never public, and "a new tool is a new minor version" (D-067) |
| D-074 | 0.12.0~dev.3 tested (page `p31-dev3`): fixes for New Window, the Open dialog's views, the message after F8 and the Activity button; old branches deleted here, history kept, nothing on GitHub changed before the owner's OK; then 0.5.0, then Windows | active; changes the tags of D-073 (they stay here) |
| D-075 | 0.5.0~rc.1 tested (page `v050-rc1`): another build first; Panero started again without a folder opens a second window, a double click on a photo always brings Panero to the front, Undo says what it brought back; old branches, two issues and the stash as recommended | active; supersedes "the icon brings the open window to the front" of D-070 Q1 for a start that reaches Panero, and what D-074 says about X1 |
| D-076 | 0.5.0~rc.2 accepted (page `v050-rc2`): 0.5.0 is merged and pushed, but not released; Linux and Windows come out together as 0.5.1 | active; changes "0.5.0 is the next public release" of D-073 |
| D-077 | Panero for Windows (page `win-decisions`): everything in the first version, clouds through the providers' own folders, phones, Windows' own question for administrator rights, only an installer | active; adds to D-015, D-019, D-020 and D-022 |
| D-078 | Choices made while building for Windows: administrator files through Windows' own file operation, no program of Panero's with those rights; phones as `mtp:/`; launchers per tool; one Panero over a pipe | active; the way W12 of D-077 is done |

## D-001 — Base on Krusader v2.8.1 (Qt5/KF5) (2026-11-17, accepted)

- Target: Zorin OS 18.1 = Ubuntu 24.04 "noble" base (verified on the
  implementation host itself via `/etc/os-release`).
- Upstream `v2.9.0` (2024-12-16) and `master` require Qt6 + KF6
  (`KF6_MIN_VERSION 5.240.0`). Noble's archive ships Qt 6.4 but **no KF6
  development packages** (`libkf6kio-dev` has no candidate), so building them
  would mean bundling a large unofficial KF6 stack.
- `v2.8.1` (commit `dbc4540bc`, 2024-03-03) requires Qt5 ≥ 5.12 and KF5, which
  noble provides (Qt 5.15.13, KF5 5.115). Ubuntu itself ships Krusader
  2.8.1 for noble, which shows it builds and runs there.
- Consequence: all runtime libraries come from distro packages; no bundled
  third-party binaries. Future move to KF6 is possible once the target distro
  ships KF6 (likely Ubuntu 26.04 based Zorin); cherry-picking selected
  post-2.8.1 upstream fixes is an option.

## D-002 — Standalone GitHub repository, not a GitHub "fork" (2026-11-17, accepted)

- Create `NorbCraft/panero` as a normal public repository and push the full
  upstream history to it, with `upstream` remote pointing at invent.kde.org.
- Reason: GitHub fork networks default PR targets to the parent
  (`KDE/krusader`), risking accidental upstream PRs (explicitly forbidden),
  and forks have Actions/issues disabled by default. History, authorship
  and attribution are fully preserved either way.

## D-003 — Version mapping (2026-11-17, accepted)

- Git tag `v0.1.0-preview.1` ↔ Debian version `0.1.0~preview.1-1`
  (`~` sorts before `0.1.0`, so the final `0.1.0` upgrades cleanly).
  Asset file name: `panero_0.1.0~preview.1-1_amd64.deb`.

## D-004 — Repository layout (2026-11-17, accepted by owner)

- Git root: `~/Projects/panero` (owner's existing folder).
- Branch `main` starts at upstream tag `v2.8.1` (`dbc4540bc`) with full
  upstream history; remote `upstream` = invent.kde.org. Local `master` was
  removed to avoid confusion; `upstream/master` remains as remote-tracking.
- Panero development docs live in `dev/` (plan, log, decisions, environment,
  questions, scripts, handoff copy). Agent entry point: `AGENTS.md`
  (`CLAUDE.md` imports it).
- Feature work happens on `feature/*` branches merged via PRs in
  `NorbCraft/panero`.

## D-005 — Tests (2026-11-17, accepted)

- Upstream v2.8.1 contains no autotests (`autotests/` exists only on newer
  upstream branches). Panero adds its own QtTest-based tests under
  `autotests/` (ECM `ecm_add_test`), run headless under Xvfb/offscreen in CI.

## D-006 — Test isolation (2026-11-17, accepted by owner)

- Docker `ubuntu:24.04` containers for fast package build/install/upgrade/
  removal iterations; libvirt VM (Ubuntu 24.04 cloud image) for a clean GUI
  install test; the owner's Zorin 18.1 host (Wayland) for real-desktop GUI
  tests, with temporary `HOME`/`XDG_CONFIG_HOME` so real config is untouched.
  X11 covered via XWayland + Xvfb only.

## D-007 — Base confirmed: v2.8.1 + backported upstream fixes (2026-11-17, owner decision)

- Owner asked to start from the latest upstream (2.9.0 stable / 2.10.0-dev
  master per krusader.org). Re-checked: v2.9.0 requires Qt ≥ 6.4 + KF6
  ≥ 5.240; master requires Qt 6.7 + KF6 6.5 ("Increase these minimum required
  versions: Qt to 6.7 and KF to 6.5"). Ubuntu 24.04/Zorin 18.1 has Qt 6.4.2
  and **no KF6 packages at all** (`apt-cache search ^libkf6` → 0).
- 2.9.0's changelog is the KF6 port plus ~10 fixes; master adds mostly
  cleanups plus Synchronizer sorting, kio_iso fixes, crash/division fixes.
- Options presented: (1) 2.8.1 + backports, native distro Qt5/KF5;
  (2) 2.9.0 with a bundled KF6 (+Qt) stack; (3) master with bundled Qt 6.7 + KF6.
  **Owner chose (1).**
- Follow-up: backport functional fixes from `v2.8.1..v2.9.0` and
  `v2.9.0..upstream/master` that apply to KF5 (tracked in PLAN Phase 1b and
  `dev/BACKPORTS.md`), each as a separate commit referencing the upstream
  commit hash.

## D-008 — Rebranding scope for strings and catalogs (2026-11-17, accepted)

- User-visible translatable strings say "Panero"; the same substitution is
  applied to msgid/msgstr in `po/*/panero.po` (renamed from krusader.po) so
  translations keep working. Kept: credits, "Krusader Krew", upstream behaviour
  names ("Krusader Mode", "Krusader" sort method), the fork statement.
- Internal identifiers stay (class names, action names like `root krusader`,
  config keys, `krarc:` protocol) for compatibility with imported settings and
  to keep upstream merges feasible.
- Handbook content stays upstream (describes Krusader 2.8); it is installed as
  `help:/panero`. Translated man pages are not shipped.
- Known limitation: transliterated or inflected brand names in some
  translations may still read "Krusader".

## D-009 — Commander input model (2026-11-17, accepted)

- New selection mode 5 "Panero Commander Mode", default for new profiles;
  the upstream modes stay selectable (Configure > Panel > Mouse).
- Cursor (current row) and marks are independent: left click / arrows /
  focus / panel switches never clear marks. Short right click, Space, Insert
  toggle; Ctrl+click toggles, Shift+click marks a range (upstream behaviour).
  Space does not calculate folder size in this mode (avoids blocking on large
  or remote folders); the custom mode can enable it.
- Right button state machine (`CommanderGesture`, unit tested): toggle on
  release of a short click; hold ≥ "Context Menu Hold Delay" (default 600 ms,
  200–3000) opens the native Krusader context menu without toggling; moving
  beyond the drag distance becomes a sweep that marks/unmarks the range (as in
  Total Commander) and never opens the menu; focus loss / window deactivation /
  hide / drag cancel the gesture.
- Menu targets: marked set if any marks exist (also when the held row itself is
  unmarked — the spec's "applicable marked set"; the menu then starts with a
  disabled "Marked: N items" line so the target is explicit), otherwise the
  item under the pointer. Empty space or ".." → folder background menu even
  when marks exist.
- Keyboard: Menu key and Shift+F10 open the context menu. Upstream bound
  Shift+F10 to the "All Files" view filter; that filter stays in the View
  menu without a default shortcut.
- "Unselect All" (Alt+Minus) is labelled "Clear All Marks".

## D-010 — Packaging and release mechanics (2026-11-17, accepted)

- Debian source format `3.0 (quilt)` with `debian/` in this repository (no
  patches): D-003 versions carry a Debian revision, which `3.0 (native)`
  does not allow. One binary package `panero` (amd64); no `-data` split.
- Release builds run `dev/scripts/build-deb.sh` (clean `ubuntu:24.04`
  container, `dpkg-buildpackage -us -uc -b`, ctest, lintian) and
  `dev/scripts/test-deb.sh`, locally and in `.github/workflows/release.yml`.
- GitHub release asset name: GitHub replaces `~` in asset file names with
  `.`, so the workflow uploads `panero_0.1.0~preview.1-1_amd64.deb` as
  `panero_0.1.0.preview.1-1_amd64.deb` and uses that name in `SHA256SUMS`
  and the install command. The package itself (control `Version:`) stays
  `0.1.0~preview.1-1`. Supersedes the asset-name sentence of D-003.
- Releases are prereleases while the version contains "preview" (also
  alpha/beta/rc). Assets: the `.deb`, `panero-<version>-source.tar.gz`
  (`git archive` of the tagged commit + `SOURCE-INFO.txt` with the commit
  hash and the dated change list since Krusader 2.8.1),
  `panero-<version>-licenses.tar.gz`, `SHA256SUMS`; notes from
  `dev/release-notes/<tag>.md` plus generated build details.

## D-011 — kde-cli-tools only suggested (2026-11-17, accepted)

- kde-cli-tools (kdesu, used only by "Start Root Mode Panero" and root user
  actions) recommends systemsettings; apt installs recommends recursively, so
  recommending it would add a "KDE System Settings" launcher to a Zorin/GNOME
  menu just for a rarely used, discouraged feature. It is now in Suggests; the
  root mode action already tells the user to install kde-cli-tools if kdesu is
  missing.

## D-012 — Toolbar and sidebar refinements (2026-11-18, owner request)

- Folder tree start: only "Start at Home" (upstream "start from place": Home, or
  the drive / "/" when outside Home) and "Start at the Whole File System (/)";
  upstream "start from current folder" is not offered (old setting migrates to Home).
- Toolbar Trash is a menu: Open Trash / Empty Trash (upstream confirmation kept).
- Sidebar toggle is the first toolbar item, icon-only (`sidebar-show-symbolic`,
  present in Zorin and Breeze themes), checked while the sidebar is shown.
- Details/Thumbnails: one segmented control (both halves visible, active one
  highlighted); any click switches the active panel to the other view.
- Pinned and Folders share a vertical splitter (state saved); folders can be
  dropped on the pinned list.

## D-013 — Preview 3 look and toolbar (2026-11-19, owner decision from mockups)

Supersedes the toolbar parts of D-012. Mockups: real-app screenshots (dev/mockups,
dev/scripts/make-mockups.sh).

- One toolbar, icons only, 22 px; appearance button at the right edge; the
  Details/Thumbnails control is icon-only and follows the toolbar icon size.
- Sidebar button: option S1, the plain icon button with the preview 1 icon
  (`view-list-tree`), twice the width of a normal toolbar button. The "header"
  variant (S2) is not shipped.
- General look: option B "Modern" is the Panero look ("Use Panero's look"):
  panels as rounded cards (active one outlined), layout `panero:modern` (drive
  chip + path in one row, totals + free space in the bottom row), compact tabs,
  muted headers, flat function-key bar; the menu bar is hidden by default and a
  ☰ menu button (KHamburgerMenu) at the end of the toolbar offers all menus
  (Settings > Show Menubar brings it back). Without "Use Panero's look" Panero
  looks like Krusader (system style, no style sheet).
- The sidebar's "Opens in: … panel" label is removed (the active panel is visible).
- A stale local `paneroui.rc` from an older layout is backed up and its toolbars
  dropped on upgrade (shortcuts kept).

## D-014 — Preview 4 decisions (2026-11-20, owner, from the proposal page)

- H1: right-press feedback is a pie below-right of the pointer (Look&Feel /
  Hold Indicator; pie default, ring/bar/none remain options).
- N1: the cogwheel button and its dialog are called "Quick Settings"; the ☰
  button is "Menu"; Quick Settings offers menu bar or Menu button.
- I1: Quick Settings > Icons: System (default) or "Panero Line" (bundled
  Lucide icons, ISC). Plus a folder colour option (recoloured folder icons).
- C2 + C3: "Connect to Server…" (WebDAV/SMB/SFTP/FTP via KIO) and "Add Cloud…"
  with rclone (installed on demand via PackageKit like KDiff3; mounted with
  `rclone mount`). Both appear in a sidebar "Cloud" section that can be
  switched on/off in Quick Settings. C1 (GNOME Online Accounts) not chosen.
- R6: copy/move progress in the panel's bottom row (cancel; details on click).
- R9: context menu "Open Terminal Here" (Copy Path from the owner's list too).
- R11: tab bar only with two or more tabs; a new-tab button next to the path.
- R12: window title "<folder> — Panero".
- Theme change asks to restart (live switch is unreliable, see LOG 2026-11-20).

## D-015 — Windows experiment toolchain (2026-11-20, agent, owner request)

- Owner asked for a native Windows x64 preview on branch `experiment/windows`
  (separate worktree), keeping the Panero layout and look, with Windows icons.
- Toolchain: MSYS2 UCRT64 (GCC, Qt 5.15) plus the final KF5 5.116 MSYS2 builds,
  pinned by SHA-256 (`dev/windows/kf5-packages.sha256`). MSYS2 no longer lists
  KF5, but the files are still on repo.msys2.org. Rejected alternatives: KDE
  Craft (its Qt 5 cache has been frozen since 2024, so we would need to
  maintain the qt5-lts branch ourselves), vcpkg (all of KF5 built from source
  on every cache miss) and porting to Qt 6/KF6 (much larger than an
  experiment; it stays the long-term path if Windows becomes a target).
- Distribution: portable ZIP only (no installer, no signing) for the experiment.
- Windows look: Panero layout, style sheet and toolbar unchanged. Drives,
  folders and files use the Windows shell icons when Icons = System; Panero
  Line or a folder colour keep the themed icons. Drive menu uses Explorer names.
- Not on Windows: D-Bus features (single instance, remote control), Cloud
  (rclone mount needs WinFsp), ISO worker, handbook.

## D-016 — Safe cloud sign-in (2026-11-21, owner: "implement R1 to R10")

Supersedes the rclone parts of D-014 (C3). Details and reasons:
`dev/CLOUD-SECURITY-AUDIT.md`.

- R1: Panero ships its own rclone (upstream release binary, version and
  SHA-256 pinned in `dev/rclone/`, signature checked when pinning) as
  `libexec/panero/rclone`; the distribution's rclone is never used; versions
  below 1.75.2 are refused (CVE-2026-116194). Weekly `rclone-watch` workflow.
  Owner did not pick between "bundle" and "download on demand"; the
  recommended bundle was taken.
- R2: Panero's own rclone configuration `~/.config/panero/cloud/rclone.conf`
  (0700/0600), always encrypted with rclone's config encryption. The key is 32
  random bytes in the desktop keyring (Secret Service, own minimal D-Bus client,
  no new library) and reaches rclone only via `--password-command
  panero-cloud-key`. No keyring -> no cloud sign-in (never a plain fallback).
- R3: no secret in argv or environment (WebDAV password via stdin); inherited
  RCLONE_* variables are removed.
- R4: callback port checks (127.0.0.1 and ::1), [::1]:53682 held and forwarded
  during sign-in, only rclone's loopback auth URL is opened, pCloud host
  allowlist, access explained before sign-in, read-only option (Drive,
  OneDrive), OneDrive limited to own files by default.
- R5: Remove = revoke (Google, Dropbox, Box, pCloud) or the provider page
  (Microsoft, Nextcloud), then delete remote and cache; Sign Out of All Clouds.
- R6: per-remote cache below `~/.cache/panero/cloud/`; secrets redacted from
  every rclone message shown.
- R7: MEGA removed from the guided list (still possible via Other services).
  Google Drive: no own-client-ID field yet (rclone's shared client still
  answers); if Google retires it, the user can set up a client in Other
  services or import.
- R8: only Panero's own remotes; import from the user's plain rclone config
  (assembled and encrypted in $XDG_RUNTIME_DIR); Other services = rclone's
  interactive setup on the encrypted configuration.
- R10: offline files (VFS cache with 30-day age and size limit; Keep on This
  Device = bisync to `~/Cloud Offline/<remote>/`; Free Up Space). Offline
  copies are deleted on sign-out by default (setting per cloud).

## D-017 — Smooth cloud browsing (2026-11-22, preview 9, owner: "never freeze", "smooth like OneDrive on Windows")

- Whole folder tree read after mounting through rclone's remote control
  (`vfs/refresh recursive=true`, one call per top folder so one unlistable
  folder such as OneDrive's Personal Vault cannot stop it), listings kept
  (`--dir-cache-time` 168h with polling backends, 24h others); the shown
  folder is revalidated in the background (`vfs/refresh dir=`) on open and
  every 30 s; Ctrl+R re-reads one folder (SIGHUP only as fallback).
- rc security: unix socket only, in `$XDG_RUNTIME_DIR/panero-cloud/.control`
  (0700), random 128-bit user and password per mount, rclone gets only an
  htpasswd `{SHA}` hash in a 0600 file. Not `--rc-no-auth` (would expose
  config/operations methods to any same-user process without a secret), not
  RCLONE_RC_USER/PASS (D-016 R3: no secret in an environment).
- Cloud/network folders are listed in a worker thread with a nested event
  loop, as Krusader already does for KIO listings; a new navigation kills the
  listing job (`PaneroListJob`, a KIO::Job so the panel's existing progress and
  cancel handling apply).
- Browsing root: the top folder of Panero's own mounts is `isRoot()` (no "..",
  Up stops). The path bar starts with the drive name through a place
  (KFilePlacesModel, `OnlyInApp=panero`) added while the drive is mounted and
  removed on unmount and at the next start (stale ones). This writes
  `~/.local/share/user-places.xbel`, the desktop-wide places file; the entries
  are hidden from other applications. Alternative (own breadcrumb widget) was
  far more work.
- Google Drive own client ID: supersedes D-016 R7's "no own-client-ID field".
  Measured: rclone's shared client gets 403 rateLimitExceeded and needs
  17–35 s per listing. Client ID on the command line (public); client secret
  only through a short-lived `rclone rcd` on a private socket (`config/update`
  with `config_refresh_token=false`), then `config update <r> client_id=...`
  signs in with the stored client.
- Rename = Panero's display label (existing "Remote Labels"), not the rclone
  remote name (mount folder, cache, offline copies and bisync state would move).

## D-018 — No drive access from the GUI thread on cloud drives (2026-11-22, preview 10, owner report: "panero just froze and I had to force quit it")

- Rule: on a cloud/network mount (`PaneroSlowPaths::isSlowPath`) the GUI
  thread does not touch the file system. While rclone is busy (a file being
  opened for another program, a folder being re-read from the provider under
  rclone's directory lock) any stat/chdir/inotify there waits, and the window
  freezes. Found with a stopped rclone (gdb: `chdir` in
  `ListPanelFunc::doRefresh`; `KFileItem::iconName` in the tree) and strace
  stacks of a normal session (163 GUI-thread accesses).
- Working directory: `PaneroSlowPaths::setCurrentDir` uses the home folder on
  slow paths (doRefresh, KCMDLine). Commands get their folder explicitly
  (runCommand, command line `startpath()`), so nothing relied on it; it also
  stops Panero's own working directory from keeping the mount busy.
- No KDirWatch on cloud folders (supersedes D-017's implicit watcher):
  `addDir(WatchFiles)` resolves the path and stats every file in the GUI
  thread. `hasAutoUpdate()` is then false, so Panero's own file operations
  refresh through `fileSystemChanged`; external changes come from the
  background check (worker thread).
- No `.directory` custom folder icons on slow paths (FileItem::getMime).
- Folder tree: KrDirModel answers icon, tooltip, child count, type and
  hasChildren from memory on slow paths; the tree's KDirLister runs without
  auto-update there. Left: KCoreDirLister resolves the folder (realpath) and
  checks `.hidden` once per listed folder, inside KIO, after its listing
  arrived (so normally answered from rclone's fresh cache). An own model for
  cloud trees would remove it; not worth it now.
- Revalidation (supersedes part of D-017): no forced `vfs/refresh` for
  providers rclone polls (drive, onedrive, dropbox, box). A non-recursive
  refresh holds rclone's directory lock for the whole network listing, so
  everything in that folder waited every 30 s (Google: 17–35 s). Changes there
  arrive by polling and the worker-thread signature check. Ctrl+R still
  forces a re-read; other providers keep the throttled background refresh.
- Regression check: `dev/scripts/gui-cloud-freeze-test.sh` (stopped rclone,
  /proc wchan of the main thread after each step, gdb stack on a freeze).

## D-019 — Preview 11 scope (2026-11-22, owner, from the proposal page)

- Per-panel (Krusader) sidebar removed; a cloud entry is selected only while
  the active panel is inside it.
- Drive buttons: one bar above each panel, off by default (Quick Settings),
  icon and name. Linux shows System, Home, removable and other data
  partitions, network shares, Panero servers and clouds; never squashfs/loop
  images, /boot, swap, memory file systems, containers, AppImage mounts, the
  portal, partitions the system marks hidden. The drive list uses the same
  filter. Windows: letters, network drives, cloud folders.
- Multi-Rename built into Panero with Total Commander's pattern rules
  ([N] [E] [C] ranges, date/time, folder, counter start/step/digits, search &
  replace with | and regex, case, live preview, conflicts, undo, presets),
  plus "Open in KRename" when KRename is installed.
- Shortcuts: Ctrl+M = Multi-Rename; Alt+F1 / Alt+F2 = drive list of the left
  / right panel (the upstream Ctrl+M media menu moves there).
- Service-menu entries that duplicate Panero's own Copy Path are hidden.
- Windows: one code base (Windows in main, built and tested on every change,
  portable ZIP in each release). Preview 11: Windows fixes (window buttons,
  pin icons, right panel frame, Windows wording). Preview 12: Explorer
  right-click menu with Panero's few extras at the top; cloud through the
  OneDrive / Google Drive app folders with the same badges and actions.
- Sort arrow (owner addition): ^ ascending, v descending on every platform;
  Panero draws it itself (QHeaderView passes SortDown for ascending and the
  styles disagree on how to draw it).

## D-020 — Preview 12 (2026-11-23, owner)

- Windows cloud = the providers' own sync folders (OneDrive, Google Drive for
  desktop, Dropbox, ...), not rclone (confirms D-019). Panero finds the
  connected ones itself and lists them in a Cloud section like on Linux; they
  can be pinned. Browsing never downloads: placeholder files (Cloud Files
  attributes RECALL_ON_DATA_ACCESS / RECALL_ON_OPEN / OFFLINE) are never read
  for type, icon or preview. Offline actions as in Explorer: "Always keep on
  this device" / "Free up space" set the PINNED / UNPINNED attributes; badges
  from the same attributes.
- Windows installer: Inno Setup, per user (no administrator rights), Start
  menu entry and uninstaller; a newer installer upgrades in place and keeps
  the settings. The portable ZIP stays. No background update service.
- Drive buttons: label option "icon and name" / "letter only" (Windows) /
  "icon only" (Linux); a Network button as in Total Commander.
- Linux: Windows 11 icon theme as an icon option: yeyushengfan258/Win11-icon-theme
  (GPL-3.0; closest to Windows 11, ~11 MB) rather than vinceliuice/Fluent
  (larger, not Windows-yellow folders). Bundled at a pinned commit, checked
  by SHA-256 at build time.

## D-021 — Explorer right-click menu: preview 13, then back in 12 (2026-11-23)

- D-019 planned the Explorer menu for preview 12; it was not in the D-020
  work and needs its own round of Windows runner tests. Preview 12 ships the
  owner's D-020 list as soon as it is tested; the Explorer menu (shell
  IContextMenu with Panero's extras at the top, D-019 unchanged) follows in
  preview 13.
- Superseded the same day: the Explorer menu (feature/explorer-menu) was
  finished and green on the Windows runner before preview 12 was tagged, so
  it ships in preview 12 after all. Panero's old menu stays reachable as
  "Panero Menu" and with PANERO_NO_EXPLORER_MENU=1.

## D-022 — Preview 13 (2026-11-23, owner)

Owner's choices on the preview 13 proposal page (all recommendations, with
these additions):
- Choosing an icon theme resets the folder colour to the theme's own; a
  colour can still be picked afterwards.
- Drive right-click on Linux: Open in Other Panel, Properties (usage),
  Mount/Unmount, Eject/Safely Remove, Format/Edit in GNOME Disks, Hide This
  Button. Windows: Explorer's drive menu with Panero's items on top.
- Selection cleared after copy, move, pack, open, and copying from or to the
  other panel (Total Commander).
- Quick View in the other panel: toolbar button (on the toolbar by default)
  + Ctrl+Q, follows the cursor. Types: images, text and code, folders (size,
  counts), archives (contents), PDF on Linux, audio/video. Cloud and
  online-only files load only on Space or a click (size shown).
- Copy/move progress: Krusader's progress window + a jobs button with
  progress on the toolbar; no in-panel progress.
- Windows workflow: both systems in the code, automatic Windows build on
  every change, Windows rounds only when the owner asks or before a release.
  For preview 13 every item is also done for Windows.
- Windows VM over SSH (owner enables OpenSSH Server, adds Panero's key; SSH
  allowed from the host only) + ~/VM-Share for test builds. Set up before
  implementation starts.
- Settings: one Settings window (Panero pages first, Krusader's under
  Advanced, overridden options hidden or linked) + short Quick Settings popup.
- Ideas: Undo for file operations (Ctrl+Z); folder size on Space;
  first-start assistant; bookmarks vs Pinned (main session decides, see
  below); hide Mount Manager and empty User Actions, one Tools menu;
  background thumbnails, faster start, cloud listing cache.
- Windows: packing/unpacking of zip and other common archive types.
- Everything in preview 13.
- Bookmarks vs Pinned (delegated): Pinned is the single list of favourite
  places for everybody; Krusader's bookmarks are imported into Pinned once and
  the Bookmarks menu/keys (Ctrl+D, Alt+B) act on the Pinned list, so power
  users keep keyboard access without a second list to maintain.

## D-023 — Panero Image Viewer (2026-11-25, owner, from the decision page)

Full specification: `dev/IMAGE-VIEWER-PLAN.md`; start guide:
`dev/handoff/IMAGE-VIEWER-START.md`. All recommendations of the review were
taken, except where noted (owner).

- Imaging: Qt + KDE image plugins for decoding/encoding, Panero's own small
  edit pipeline (one recipe for preview and export), Exiv2 for metadata, Qt
  `QColorSpace` for colour profiles; no ImageMagick. Quality safeguards (owner
  asked whether the results will be good enough): processing in 16 bit per
  channel, Panero's own Lanczos resampler for resizing and bicubic for
  rotation/straighten (Qt's built-in smooth scaling is only bilinear), and a
  development-only comparison test against ImageMagick on the same edits.
  MagickWand stays the fallback if that comparison shows a visible gap.
- One process; the viewer window has its own taskbar identity.
- Double-click, **Enter** and F3 on an image all open the viewer (owner).
  Panero is also an image viewer for other programs: a visible desktop entry
  "Panero Image Viewer" (`io.github.norbcraft.panero.imageviewer.desktop`,
  image MIME types) so other file managers offer "Open with Panero Image
  Viewer" and it can be the default image app. Opened from outside
  (`panero --image-viewer FILE...`): an already running Panero opens a viewer
  window (single instance over D-Bus), otherwise only the viewer starts, no
  file-manager window. It browses the other images of that folder in name
  order, starting at the file (only the given files when several are
  passed). Marks stay in the viewer session; "Show in Panero" opens the
  folder in Panero with that photo as the cursor and the marks applied.
  Closing the last viewer window ends Panero if no file-manager window was
  open. Windows follow-up: the installer registers the same "Open with".
- Returning, no-Trash delete, Paste Previous Edit, Replace Original,
  multi-frame/gestures, Date Taken sort, Photo view, harness: as recommended.
- Fixed Size crop (second editor milestone): when the requested size is
  bigger than the photo allows, the largest rectangle of that shape is
  cropped and **scaled up** to the requested pixels (owner), with the
  upscale factor and the effective DPI shown.
- Before: hold backslash (\), as in Lightroom (owner).
- RAW is never replaced (owner): saving an edit of a RAW writes the edit
  recipe next to it as an XMP sidecar (`DSC_1850.CR2.xmp`, Panero's own XMP
  namespace, written with Exiv2); opening the RAW again in Panero applies
  it, like Lightroom or darktable. "Export JPEG" writes the edited JPEG copy
  (quality 92, all metadata). Other programs and the panel thumbnails show
  the unedited RAW. HEIC: edits are saved as a JPEG copy with all metadata;
  a HEIC copy is an option with a "metadata not kept" note.
- Versions (owner): preview 13 stays `0.1.0-preview.13` (built and tested);
  from then on semantic versions: the viewer + Date Taken release is
  **0.2.0**, fixes 0.2.1, …, the editor **0.3.0**, the official release
  **1.0.0**. Test builds from a feature branch are `0.2.0~dev.N`, so the
  final 0.2.0 replaces them.
- Development on a new branch `feature/image-viewer` (owner), started from
  preview 13 (`feature/preview13`); Date Taken on `feature/date-taken`. The
  implementation may be done by another agent: the plan and the start guide
  are written to be self-contained.

## D-024 — Panero 0.1.1 (2026-11-28, owner, from the decision page)

Linux only from now on until the owner asks for a Windows round (keep the
Windows build compiling). Versions (supersedes the numbers in D-023): this
round = **0.1.1**, image viewer = **0.2.0**, editor = **0.3.0**, official =
1.0.0.

Fixes (no decision needed): reconnect a cloud drive before reopening its
folder at start (stale mounts cleaned up); Quick View shows cloud files that
are already local at once, online-only files download when clicked; the
active-panel frame follows the active panel, not keyboard focus (dimmed when
the window is inactive); the path bar always shows the full path; Quick
Settings "Thumbnails" removed (panels stay as now); a thin 1 px border
around dialogs and pop-ups; drag & drop: the portal hand-over no longer
waits in the GUI thread (AddFiles asynchronous, no "service running" check,
failures logged) — the owner's drop of a OneDrive file reached Zen only as a
link.

Decisions:
- Look: Panero's look on every distribution: fixed panel frame, bundled
  **Inter** font, bundled default file icons **Papirus** (owner asked for it
  inside the .deb: Papirus + Papirus-Dark, places/mimetypes/devices,
  16-64 px + @2x, pinned upstream release with SHA-256 like the Win11 theme,
  GPL-3.0; ≈ 1.6 MB in the package, ≈ 28 MB installed), re-applied if a Qt
  platform theme (qt5ct on Mint) changes it; the title bar stays the
  desktop's. "Desktop icons", "Windows 11" and "desktop font" stay
  selectable.
- Other panel: a button in each path bar (click = take the other panel's
  folder, right-click = send this folder over); Ctrl+= take, Ctrl+Shift+=
  send; Ctrl+Left/Right open the folder under the cursor in the other panel.
- Tabs at the top of each panel, always visible, "+" after the last tab in
  both panels, middle-click closes, double-click on empty space opens one.
- Right-click menu as proposed (Preview removed, Activities hidden outside
  Plasma, Send by Email/Run only when meaningful; added Copy/Move to Other
  Panel, Rename, Compress/Extract, Properties; empty space: New Folder, New
  File, Paste, Show Hidden Files, Sort by). **Links** (New Symlink /
  Hardlink / Redirect) removed from the right-click menu, kept in the File
  menu. **No "Delete permanently" in the menu at all**; Shift+Del stays.
- One-panel mode: a "One panel" switch (toolbar, View menu, first-start
  assistant). Its bar: Rename · Edit · Copy · Cut · Paste (clipboard) · New
  Folder · Trash · Terminal + the Quick View toggle; with Quick View on, the
  window shows the files and the preview side by side (bar unchanged); a
  Sort button in every view (also thumbnails).
- Two-panel F-key bar: icon + word + small key hint (option B), **Quit
  removed** (window ×); F3 View stays (read-only, fast, images → viewer).
- Quick View icon: an eye inside a panel outline, after a separator, away
  from the view buttons.
- Drive buttons: Settings › Drives: icon size small 16 / medium 22 / large 32
  and text icon only / short name / name beside / name under; default
  medium, name beside.
- Hidden files and folders shown faded (name and icon ≈ 60 %).
- No photo clouds for now (no Amazon Photos API).
- Image viewer (D-023) open points confirmed as listed in its plan; added:
  slideshow, copy image / open in external editor / set as wallpaper,
  shortcut overview (?), background choice, pinch-zoom, smooth with 10,000
  photos, GPS map link.
- App-wide: a Panero apt repository for automatic updates; F1 shortcut
  overview and "What's new" after updates; "Report a problem"; settings
  export/import.
- Order: fixes → look, tabs, path, menu, smaller items → one-panel mode and
  F-key bar → release 0.1.1; then the image viewer (0.2.0).

## D-025 — 0.1.1 follow-up answers (2026-11-29, owner)

- **No apt repository** (supersedes that part of D-024 "App-wide"); the
  .deb is downloaded from the GitHub release as before.
- The branch `plan/image-viewer` stays (part of the development history).
- **Windows stays at preview 13** for 0.1.1: the 0.1.1 release has no
  Windows assets; Windows is updated in a later "Windows round" when the
  owner asks.
- **Delete, then Enter moves the selected file to the Trash**: the
  confirmation keeps "Move to Trash" as its default button (as in
  Krusader); checked by a window test.
- The work continues with another model, sequentially (no parallel
  helpers); steps in `dev/handoff/NEXT-STEPS-0.1.1.md`.

## D-026 — Default yellow Papirus folders (2026-11-29, owner)

- Releases after 0.1.1 use Papirus with yellow folder artwork by default on
  Linux, in both light and dark variants. Users can still select another theme
  or a custom folder colour.

## D-027 — Blue Papirus folders at every size (2026-11-29, owner)

- Supersedes D-026. The owner later chose blue for Papirus folders and asked
  to keep the icon designs. Use upstream blue folder artwork in both themes
  and tint the 16 px special folder shapes to the same blue.

## D-028 — Quick View on the right (2026-11-29, owner)

- Quick View stays on the right when opened from either panel. The source
  list goes on the left during preview. Closing restores the original split.

## D-029 — Linux follow-up after test.2 (2026-11-30, owner)

- One Cloud Transfers button for all cloud drives. Show upload and offline
  download progress on demand and distinguish an uploaded file from a cached
  one. Keep Jobs accessible with a collapsed, session-only list of 10 results.
- The browsing panel's compact folder artwork is the reference for the
  tree and pins, including Home. Keep the dedicated toolbar Home action.
- Use the distro GNOME-style Qt Wayland decoration for Panero on compatible
  desktops with the plugin. Add a thin frame inside Panero's windows, restore
  toolbar icon sizing, and make the separate hover row opt-in.

## D-030 — Linux follow-up after test.3 (2026-11-30, owner feedback and proposals)

- The reference is the owner's Zorin window controls and Panero logo in the
  title bar. The owner confirmed double-click maximize. Proposed: compare
  the system-drawn frame under XWayland with the current Qt Wayland decoration
  on Zorin. Check whether the desktop displays the window icon, then verify
  double-click, scaling, clipboard and browser drag-and-drop before changing
  the launcher default. If the system frame lacks the logo or introduces a
  regression, review the Wayland decoration option with the owner.
- Drive-button Home uses the toolbar Home artwork at the requested size.
  Pins and the tree use the file icon theme's Home folder. Check the initial
  Yellow setup and the Standard setting at every drive-button size. Main
  toolbar sizes are Small (16 px), Medium (22 px), and Large (32 px).
- Proposed: replace the separate Cloud Transfers button and progress window
  from D-029 with a cloud section in the existing Jobs popover. Keep per-drive
  queues, percentages when known and confirmed outcomes. Cloud uploads and
  offline downloads run in the background, including Make Available Offline.
  Local copy and move run in the background and reveal Jobs once when a
  user-started operation is submitted. Existing prompts for file conflicts
  still collect user decisions. Rename Job Queue Mode to Run File Jobs One
  at a Time. This setting applies to the file-job queue and starts off.
- The owner revised D-024's single-tab behavior. Show the strip for multiple
  tabs and make tabs slightly taller. Keep a New Tab button in the path row
  for a single tab. Make the selected-files totals bar slightly thinner.
- Clicking the current folder name or the empty part of the path field opens
  the path editor for copy and paste. Clicking a parent crumb still navigates.
  Keep the sidebar pins and the right Pinned Folders menu. Remove the left
  Places menu and the path row's Up, Root and Folder History buttons.
- The tree background matches the file list's normal, lighter row and uses
  the same Show Hidden Files setting. Apply the toggle immediately to the
  open tree, including cloud folders, and remove its independent setting.
- Folder contents appear as overlays on the active theme's folder icon.
  Proposed cloud thumbnail exception to D-022: Thumbnail View may load
  visible image previews through bounded background work. Prefer cached
  data, limit queued reads and cancel work on navigation. Normal browsing
  continues to use file type icons for online-only files.

## D-031 — System frame on Zorin (2026-11-30, candidate)

- The live Zorin session's XWayland frame matches the supplied minimize,
  maximize and close controls. Use it by default on Zorin when XWayland is
  available and the launcher has no explicit Qt platform override. Other
  GNOME Wayland sessions retain D-029's native Wayland decoration logic.
- The system frame on this desktop omits the application logo even though
  Panero supplies it in the X11 window metadata. Review the missing logo,
  fractional scaling and the Zen/Firefox drop workflow with the owner
  before publication. An explicit `QT_QPA_PLATFORM=wayland` selects the
  native alternative for comparison.

## D-032 — Test.4 follow-up on previews and transfers (2026-11-30)

- Folder previews are for photos in Thumbnail View. Show one larger image
  on the themed folder at ordinary sizes and two at larger sizes. Skip
  document/archive placeholders and draw the crops directly on the folder.
- Starting a user-requested file copy or move reveals the normal Jobs
  popover once, including transfers to and from a cloud drive. Background
  cloud write-back and Make Available Offline keep their independent,
  quiet behavior. Show the copy/move rate in Jobs when KIO reports it.
- Cloud layout proposals for owner review: the recommended Files and Cloud
  tabs under Jobs, one combined Activity feed, or a separate Cloud toolbar
  button. For the tabbed design, use one drive filter starting at All clouds.
  Show direction, rate, percentage and confirmed results. Use rclone's live
  upload measurements and byte deltas from the offline download worker.
- Zorin's system frame receives the app icon metadata but offers no app
  icon slot. Keep the system controls the owner approved.

## D-033 — Combined activity and Linux 0.1.2 release (2026-11-30, owner)

- Use one Activity list under Jobs, with All activity, File jobs and a
  filter for each configured cloud drive. A manual copy or move reveals
  its file job even if a cloud filter was selected. Cloud work stays quiet.
  Show upload and download rates, percentages, and confirmed results in
  the same view. Keep the offline file queue accessible from its job row.
- Publish Linux 0.1.2 after the release checks. Then remove the installed
  app and clear its active profile so the owner can test the first-run
  setup. Preserve user files and archive the profile privately so cached
  cloud content can be recovered. Photo-viewer work has its own next prompt.

## D-034 — Image viewer review and editor (2026-12-01, owner)

- Move the photo thumbnail strip toggle to the bottom of the viewer, with
  explicit Show and Hide labels. Keep Info in a closable side pane that
  follows the current photo while open.
- Give the viewer toolbar its own icon-size, label and action-order options.
  Fit scales the photo inside the window. Full Screen changes the window;
  give them different symbols.
- Continue with the editor in D-023. Use ACDSee's documented Filmstrip and
  Properties pane behavior as interaction references within Panero's design.

## D-035 — Development principles and the December 2026 review (2026-12-01, owner)

- The owner set seven development principles for all current and future
  work: intuitive, modern, responsive, consistent, reliable, maintainable
  and cross-distribution. The wording is in `AGENTS.md` ("Development
  principles"). Plans and reviews measure their recommendations against
  them.
- Development continues with Claude Code (mainly Opus) after the GPT-6.2
  period (0.1.1 integration, 0.1.2 and the viewer/editor branches).
- Before further viewer work: a review of everything since Preview 13, a
  repository and documentation cleanup, and a viewer redesign plan
  (`dev/REVIEW-2026-12.md`). The 0.2.0/0.3.0 development builds stay as
  references; `v0.1.2` stays the recoverable baseline. No implementation
  of the redesign before the owner approves the plan.

## D-036 — Owner answers to the December 2026 review (2026-12-01, owner)

The owner approved `dev/REVIEW-2026-12.md` with these answers (questions in
its section 12):

- **Q1 Release order:** 0.2.0 = redesigned viewer first, then 0.3.0 editor.
- **Q12 Cleanup:** documentation restructure only. No local cleanup
  (worktrees, local branches, build caches stay). Do not modify the
  repository history; keep the repository tidy from now on.
- **Q11 libturbojpeg:** yes, add it (lossless JPEG rotation).
- **Q2 HEIC, AVIF, lossy WebP, JPEG XL rotation:** Rotate opens Edit with
  the turn staged; the result is saved as a copy.
- **Q3 JPEG not MCU-aligned:** lossless where the transform is perfect,
  otherwise change only the EXIF Orientation tag.
- **Q5 Save default:** "Save copy" is the main button, "Replace original
  (original to Trash)" is in its menu. Owner note: "keep the last time
  option". Interpretation until the owner says otherwise: the save button
  remembers the choice used last time (and its format/quality settings);
  the first save defaults to "Save copy".
- **Q4 Unsaved edits when switching photos:** compact prompt Save copy /
  Discard / Cancel; Edit mode stays active.
- **Q6 Zoom:** one Fit ⇄ 100% toggle with a zoom menu.
- **Q7 Photo background:** follows the light/dark theme (not the
  recommendation). Full screen stays black.
- **Q8 Launcher:** independently launchable. Owner note: "opens panero".
  Interpretation to confirm at the prototype stage (V2): launching the
  viewer without a photo opens Panero (the file manager) instead of an
  empty viewer window, so the pinned icon is never a dead end.
- **Q13 Window title:** `photo.jpg — Panero`.
- **Q9 Extra adjustments:** Auto (tone and white balance), Vibrance and
  Sharpen. No noise reduction.
- **Q10 Histogram:** interactive zones replacing the levels handles.
- Defaults not objected to: straighten ±45° in 0.1° steps, edit panel on
  the right, "Temperature" with white balance expanded, double-click
  resets a slider, `F` for full screen, double-click in full screen
  leaves it, work on `feature/viewer-redesign`.
- The UI prototype choice (phase V2) will be recorded as D-037.

## D-037 — View mode layout and the V2 notes (2026-12-02, owner)

The owner answered the layout page
(https://claude.ai/artifact/PPr2tS6f8mMbMVfne1M4NS):

- **L1 Layout:** B, the header bar. One slim bar replaces the toolbar and
  the status bar. The status bar's information moves into the bar's title
  (name, position, pixel size, marks); messages appear as short notices
  over the photo.
- **Owner note on the buttons:** "please rearrange the toolbar icons in a
  meaningful order". Default order, grouped left to right by what the
  user is doing:
  - *Moving through the folder and sorting it:* Show in Panero (Open With
    windows only), Previous, Next, then Mark and Move to Trash. Marking and
    deleting are the two culling decisions, next to the arrows that move on.
  - *What you are looking at:* the photo name and details, centred.
  - *How you look at it:* Zoom (Fit ⇄ 100% with a menu), Full Screen.
  - *Changing the photo:* Rotate Left, Rotate Right, Edit (the highlighted
    main button).
  - *Details:* Info, at the edge where its pane opens.
  Groups are separated by space, not lines. The order and visible buttons
  stay configurable (right-click → Configure Toolbar). The settings live in
  a new group (`Image Viewer Header`), so the new order applies once to
  everyone, including users of the earlier development builds.
- **N5 (Q5 note):** confirmed: the save button remembers the last choice
  (Save copy or Replace original) and its settings; the first save
  defaults to Save copy.
- **N8 (Q8 note):** confirmed: launching the image viewer without a photo
  opens Panero, the file manager, in the Pictures folder (home if there is
  none).
- **I1 Icons:** the viewer follows Panero's icon setting (desktop icons by
  default, Panero Line when chosen).
- **Owner note on libraries:** "If you need some libraries you can install
  it. Take care just that the user who will use panero should not
  externally download more libraries." TurboJPEG (D-036 Q11) is therefore
  linked statically from `libturbojpeg0-dev` with its symbols hidden: it is
  a build dependency only and the package gains no runtime dependency. A
  development machine without sudo can extract the development packages
  into a local folder (`dev/scripts/local-sdk.sh`).
- The owner likes decisions as a page with options for the next step;
  continue to prepare one at each decision point.

## D-038 — V3 test results, the save window and local releases (2026-12-02, owner)

The owner tested `0.2.0~dev.2` (page
https://claude.ai/artifact/8xHu562ZDtWqYZ16M266CS). T1, T3, T5–T8 and T10
work. Changes, built into `0.2.0~dev.3`:

- **T2 Rotate shortcuts:** Ctrl+[ and Ctrl+] need AltGr on German and
  many other layouts. Now **Ctrl+L** and **Ctrl+R** (letters exist on
  every layout; Gwenview uses the same keys).
- **T9 Double-click:** a double-click closed the viewer, which surprised
  the owner when the viewer was opened from Nautilus. The owner asked for
  a simple workflow without a separate manager; the viewer is mainly used
  from Panero. Proposal, built for the owner's check: the viewer behaves
  the same wherever it was opened from. A double-click on the photo
  switches full screen; a middle click does the same (owner note), with an
  option in Settings › Mouse & keys (`Image Viewer/Middle Click Full
  Screen`, on by default). Esc leaves full screen, then Edit, then closes
  the viewer. Show in Panero (Ctrl+Enter) goes to the file manager.
- **T11 Saving:** one save window for Save… (Ctrl+S) and for leaving Edit
  with changes: *Discard Edits* (only when leaving), *Cancel*, *Save a
  Copy…* and *Replace Original*. Save a Copy asks for the folder and the
  name; the extension sets the format and the proposed copy keeps the
  photo's format (a PNG stays PNG, others become JPEG). A copy never
  overwrites a file. Quality is 100% and the metadata is kept; *Advanced*
  changes both for one save. The default button is the last choice (N5).
  When Replace is not possible the window says why. RAW photos show *Save
  Edit* (the XMP sidecar) and *Export a Copy…*. The output resize is gone
  from saving: resizing belongs in Edit, with units px, %, cm, mm and in
  (V4 prototypes).
- **Owner notes:** full screen works in Edit (the panel, bars and status
  line stay; viewing in full screen keeps the floating controls). The
  photo's name and details move from the header bar to a status line at
  the bottom (supersedes that part of D-037; the window title has the
  name too and the header has room to grow); the header keeps a movable
  space between its left and right buttons. Shorter labels: *Previous*,
  *Next*, *Trash*. On Linux desktops "Delete" means gone for good, and
  this button moves the photo to the Trash; on Windows the label is
  *Delete*, as Windows calls moving to the Recycle Bin.
- **T4, T12:** the owner has no RAW photo or large camera photo at hand.
  They are on the list of checks that wait for sample files (`dev/PLAN.md`).
- **D2:** the editor starts with screenshot prototypes (V4).
- **D1 Releases:** the owner asked whether publishing so many versions
  makes sense (13 previews and two releases in ten days) and proposed to
  build and test locally and publish only when the work is far enough,
  keeping version tags. Agreed:
  - Every build the owner tests stays local (`dist/`), is versioned
    `X.Y.Z~dev.N-1` and gets an annotated tag `vX.Y.Z-dev.N` on the
    commit it was built from. No GitHub release.
  - A version the owner approves gets its number, a changelog entry and
    the tag `vX.Y.Z`; its package is built locally. Still not published.
  - Publishing (a GitHub release with packages and notes covering
    everything since the last published version, 0.1.2) happens only when
    the owner says so: Actions › Release › Run workflow with the tag and
    *publish*. Pushing a tag no longer publishes (`release.yml` lost its
    tag trigger).
  - Versions only increase. The old `0.3.0~dev.1` (editor branch) stays a
    reference; installing a `0.2.0` build over it needs
    `--allow-downgrades` once.
  - For 0.2.0 (D1 answer a): once the owner approves a `0.2.0~dev.N`
    build, it becomes 0.2.0 by tag, locally.

## D-039 — V3.1 test results (2026-12-02, owner)

The owner tested `0.2.0~dev.3` (page
https://claude.ai/artifact/N2gSZNniBxUwF8qQrEovcy). R1 (Ctrl+L/R), R3
(middle click), R4 (full screen in Edit), R5 (status line), R6 (short
labels), R7 (save window) and R10 (remembered choice) work. T4 and T12
still wait for sample files. Changes, on `feature/viewer-redesign` after
`v0.2.0-dev.3`:

- **R2 / D1 = b, double-click:** "I never asked for double-click full
  screen." A double-click on the photo goes back to Panero: the viewer
  closes and Panero shows the photo (opened from a panel: that panel, with
  the photo selected; opened from elsewhere: Panero starts if needed).
  Supersedes the T9 proposal of D-038. The middle click keeps switching
  full screen (setting in Settings › Mouse & keys); F and F11 too.
- **R8 Save a Copy:** the copy joins the viewer's photos right after its
  original, wherever it was saved, and the viewer stays on the photo being
  edited. The notice "Saved name.jpg" has a *Show* button.
- **R9 Advanced:** works; the owner asks what else belongs there. Question
  on the next decision page.
- **D2 = a:** the button is called *Trash* (Windows: *Delete*).
- **D3 = a:** every test build gets an annotated tag `vX.Y.Z-dev.N`;
  publishing only when the owner says so. `v0.2.0-dev.3` is on 2aefc9950
  (the first commit whose `release.yml` no longer publishes on a tag
  push; never tag an earlier commit). The owner asked to check the workflow
  for avoidable token use without losing quality: the work log before the
  review moved to `dev/archive/LOG-history.md`, `AGENTS.md` asks for the
  decision index and the latest log entries only, and the test pages are
  generated from one template.
- **Header bar with labels under icons:** every button has the same
  height. Edit (accent) and Zoom are drawn in one piece and follow the
  bar's text position; their symbols (pencil, magnifier) are drawn by
  Panero, since theme icons differ between distributions. Theme icons
  smaller than the bar's size are centred, so labels line up.
- **Menu arrow:** the zoom menu's chevron sits inside the button with one
  hover shape (no separate arrow box).
- **Full screen:** the photo strip has its own state, hidden by default
  whatever the window shows, remembered (`Full Screen Thumbnails`); a
  chevron at the bottom (or Ctrl+Shift+F) shows it. The floating bar has a
  chevron on its left that expands it to the left with all of the
  header's commands in the user's order (remembered, `Full Screen Bar
  Expanded`); the name moves below the bar if they would overlap. Info
  works in full screen. The previous/next arrows are round buttons with a
  round hover, no boxes.
- **Next:** the owner continues in this session with the editor (V4) and
  reviews everything together at the end; open decisions go on one page.

## D-040 — 0.3.0~dev.2 test results and 0.2.0 (2026-12-02, owner)

The owner tested `0.3.0~dev.2` (page
https://claude.ai/artifact/2dUjm8c1eabvNtfoNB4Mo7, db doc
`decisions/viewer-v3-2-editor`). F1, F3, F5, F6, E1–E3 and E6 work; T4
and T12 still wait for sample files. Built into `0.3.0~dev.3`:

- **L1 = b, editor layout:** the tools in the middle of the edit header.
  Layouts A and C and `PANERO_EDIT_LAYOUT` are removed. The owner could
  not try A and C because the page gave no ready command: owner pages
  give copy-paste commands for every variant to try.
- **Cancel on the right** (owner note, accepted): Cancel sits next to Save
  where Edit was, so a mistaken Edit is closed without crossing the
  window. Compare, Undo, Redo and Paste are on the left.
- **Before → Compare** (owner: unclear for new users): hold to see the
  original, or a short click keeps it shown until the next click; a label
  "Original photo" on the photo says what is shown. `\` still works.
- **Histogram:** larger and folds away (`Edit Histogram`, remembered).
  The owner asked for adjusting under the histogram again and for Auto
  (colour and tone); both are V5 work, with a question on the next page.
- **E4, crop tool (H2, review 8.2):** the frame is stored in units of the
  turned photo, so straightening turns the photo under the frame instead
  of re-cropping. The crop tool shows the whole straightened photo with
  room for the handles; the frame stays axis-aligned and on the photo,
  shrinks only as much as an angle needs and grows back when the angle
  returns; eight handles with resize cursors, drag inside to move, white
  lines on a dark edge (contrast on light photos), a fine grid while
  straightening. **Apply Crop**, Enter or a double-click in the frame
  applies; Esc undoes the tool's steps since it was opened, and also
  leaves Edit when Edit was opened only for the crop tool (C, or a turn
  that needs Edit). Recipe sidecar version 3; version 1/2 frames of
  straightened photos (written only by test builds) are fitted when used.
- **E5:** *Percent* (one word); in percent there is one *Scale* field.
- **F2:** a copy saved in another folder no longer joins the strip (the
  strip shows the photo's folder); the notice names the folder. Copies in
  the same folder join as in D-039.
- **F4:** in full screen a shown strip sits below the photo, which fits
  the space above it, and stays while the other controls hide.
- **S1 = a:** Advanced has *Remove the location (GPS)*, off for every
  save (EXIF GPS IFD and `Xmp.exif.GPS*`).
- **S2:** the owner chose b but wrote "add in advanced the option to keep
  original file date and remember the last choice". The note is followed:
  *Keep the original file date*, off by default, the last choice
  remembered (`Save Keep File Date`). The date taken (EXIF) is kept either
  way.
- **Icons:** the Panero icon is flat in two colours (no sheen or
  gradients); the image viewer icon has exactly its shape in teal with the
  photo on top. Whether the viewer keeps the thin split is a question on
  the next page (built: the same split as Panero).
- **V1 = a, 0.2.0:** made from `v0.2.0-dev.4` (f13cf56e7) on branch
  `release/0.2.0`: version, What's New (one 0.2.0 section), metainfo,
  changelog, `dev/release-notes/v0.2.0.md`; tag `v0.2.0` on f81bd1563;
  package `dist/panero_0.2.0-1_amd64.deb` (test-deb 118/0/1). Not
  published. F2 and F4 were marked "works, but": their refinements are
  in 0.3.0 (a 0.2.1 only if the owner wants them in the viewer alone).
  The branch is merged into the 0.3.0 line.
- **Version order** (owner: "keep it consistent"): from now on one line
  of numbers that only grows. Published: 0.1.2. Approved, local: 0.2.0.
  In testing: 0.3.0, test builds `0.3.0~dev.N` (this one dev.3). No more
  `0.2.0~dev` builds; viewer-only fixes would be 0.2.1. AppStream needs
  `~dev` spelling in the metainfo, so 0.2.0 sorts after its test builds.

## D-041 — 0.3.0~dev.3 test results and V5 (2026-12-02, owner)

The owner tested `0.3.0~dev.3` (page
https://claude.ai/artifact/P2fjLRukH9tVoStufVvwfo, db doc
`decisions/viewer-v4-crop`). C1, C3, C4, E5, E8, S1, S2 and F2 work; T4
and T12 still wait for sample files. Built into `0.3.0~dev.4`:

- **C2, straightening:** "slugish and laggy", and the checkerboard in the
  turned photo's corners is not wanted. The crop tool now renders the
  turned photo level once; the canvas turns it while drawing, so moving
  the angle or the frame renders nothing new. The corners outside the
  photo are the plain grey of the view.
- **E7, Compare:** the original shows only while the button (or `\`) is
  held; the click-to-keep of D-040 is removed.
- **H1 = a, histogram:** three handles under the histogram, black point,
  midtones and white point. The owner: the Blacks, Exposure and Whites
  sliders work "perfect"; the handles move those sliders (black handle:
  Blacks 0…−100 over the first quarter; midtones: Exposure ±2 stops over
  the middle half, left brightens; white handle: Whites 0…100 over the
  last quarter). Double-click resets a handle.
- **A1 = b, Auto:** *Auto Light* above the light sliders (Exposure to the
  middle grey, Highlights/Shadows for large bright or dark areas,
  Whites/Blacks so the ends reach white and black) and *Auto Colour*
  above the colour sliders (grey-world white balance at three quarters
  strength, some Vibrance for muted photos). They only set sliders,
  measure a small copy of the cropped photo off the GUI thread and are
  one undo step each.
- **Sharpen** (planned for V5): a Detail section with one slider; unsharp
  mask on the finished photo; recipe sidecar version 4.
- **Crop notes:** a *Custom* ratio (width : height typed by the owner);
  the rotate and flip icons were confusing: labelled buttons *Rotate
  Left*, *Rotate Right*, *Mirror*, *Upside Down*.
- **Rotation note** ("if we rotate the image, the original image take
  should be kept", read as the file date): a turned photo keeps its file
  date, one second later than before. The exact date would make thumbnail
  caches (which compare modification times) keep showing the unturned
  photo and backup tools that compare time and size skip it. The same
  applies to Replace Original with *Keep the original file date*. The date
  taken (EXIF) was already kept. Question on the next page whether this
  is what the owner meant.
- **F4:** with the strip shown in full screen, the chevron is on the
  strip's own bar above it, as in the window, not over the photo.
- **I1, I2 = b, icons:** the viewer icon was blank in the taskbar. Qt's
  SVG renderer (used for window icons) ignores clip paths and masks; the
  icons are now drawn with plain paths only, and the viewer installs PNG
  sizes like Panero. The viewer icon has no split: one teal front with
  the photo.

## D-042 — 0.3.0~dev.4 test results; finishing 0.3.0 (2026-12-02, owner)

The owner tested `0.3.0~dev.4` (page
https://claude.ai/artifact/XisHNcxvjJTwF4LECQG3TG, db doc
`decisions/viewer-v5-auto`). C2, E7, A1, A2, D1, C5, R1 and F4 work; T4
and T12 still wait for sample files. Built into `0.3.0~dev.5`:

- **R2 = a:** a turned photo keeps its file date, one second later.
- **H1, histogram display:** "should be similar to Photoshop or
  Lightroom". Red, green and blue (256 levels each) are drawn adding up
  on a dark field, so overlaps show cyan, magenta, yellow and grey; the
  scale ignores the pure black and pure white bars, whose clipping spikes
  would flatten the rest (they are cut off at the top).
- **C6, number fields:** Panero's field style (no arrows, rounded, accent
  border while typing) for the custom ratio and the Resize fields.
- **I1:** the viewer icon gets its two teal colours back, still without
  the gap (I2 = b).
- **Zoom in Edit** (owner note): −, the zoom level (Fit/100%, menu) and +
  in the edit header. Ctrl+wheel zooms at the pointer in View and Edit
  (the photo's point under the pointer stays); + and − zoom around the
  middle of the view. Zoomed in, the edit preview is rendered in full
  detail (up to 6144 px a side), so 100% and Sharpen show real pixels.
- **Wheel in the panel** (owner note: scrolling past a slider changed
  it): the wheel scrolls the panel; a slider, number field or list takes
  the wheel only after it was clicked (has the focus), while the pointer
  is on it, and not while the panel is scrolling. Lightroom Classic lets
  any hovered slider take the wheel; the owner asked to avoid that.
- **Noise reduction** (owner note): *Noise Reduction* (brightness,
  edge-preserving) and *Colour Noise* under Sharpen, before the tone
  stage; recipe sidecar version 5. Asked for other detail tools: the
  Detail panel of Lightroom has exactly sharpening and noise reduction;
  Clarity, Texture and Dehaze sit in its Presence panel. Question on the
  next page (recommendation: Clarity after 0.3.0).
- **N1 = a, finish 0.3.0:** saving above 64 megapixels (C1 for the
  editor) is done: photos up to 256 MP are rendered in bands of 512 rows
  with an 18-row overlap for the filters, reading the decoded photo as
  it is; a large photo made smaller is scaled by Qt's area-averaging
  scaler before tone and sharpening. Bench: 100 MP in 2.1 s, 0.87 GB peak
  for the process. Next is V6 (release preparation); the next page asks
  whether 0.3.0 is made from `0.3.0~dev.5`.

## D-043 — 0.3.0~dev.5 test results; merge into main (2026-12-03, owner)

The owner tested `0.3.0~dev.5` (page
https://claude.ai/artifact/Ri1aNjNo5StoujNtCjftL9, db doc
`decisions/viewer-v5-1-candidate`). C6, I1, Z1–Z3, W1, N2 and N3 work;
T12 (large camera photos) and T4 (own RAW photo) were not tried.

- **H1, histogram:** "remove the RGB and put a note for future
  implementation to improve the histogram; from now we close it and
  leave it without the RGB". The histogram is one brightness curve again
  (256 levels, theme colours); the spike-proof scale and light smoothing
  from D-042 stay. A better histogram is on the improvements list
  (`dev/IMPROVEMENTS.md`). Supersedes the RGB part of D-042 H1.
- **D3 = d:** no more detail tools for now (no Clarity or Dehaze).
- **V2 = a, with the owner's note:** make the small fix, approve it
  without another owner test of the fix, then merge the image viewer
  work (`feature/viewer-redesign`, 0.2.0 and the 0.3.0 editor) into
  `main`, and give the owner a test build from `main` before 0.3.0 is
  released. So: `0.3.0~dev.6` from `main`; after the owner's test, 0.3.0
  is made from it like 0.2.0 (D-040). Still local (D-038); the merge is
  local until the owner pushes.
- **Improvements list** (owner note): `dev/IMPROVEMENTS.md` collects
  what to improve later and new ideas: the histogram, the tests waiting
  for large and RAW photos, and preparing a photo for print at different
  sizes.

## D-044 — 0.3.0~dev.6 test results; 0.3.0 made (2026-12-03, owner)

The owner tested `0.3.0~dev.6`, built from `main` (page
https://claude.ai/artifact/S7QnWSuwCaZBqLEPU9uiDu, db doc
`decisions/viewer-v6-release`): the histogram (H1), the editor as a whole
(E1), viewing (V1), the file manager (F1) and What's New (W1) work.

- **R1 = a:** 0.3.0 is made from `0.3.0~dev.6` like 0.2.0 (D-040): branch
  `release/0.3.0`, tag `v0.3.0`, package `panero_0.3.0-1`, merged into
  `main`. Kept local; not published.
- **Owner note:** "another review will come, probably with some small
  fixes (probably 0.3.1), and that will be released. I am happy with how
  it is working for now." So the next work is that review; 0.3.1 is the
  version planned for publishing.

## D-045 — Public beta readiness: answers (2026-12-03, owner)

The owner answered the review `dev/BETA-REVIEW-2026-12.md` on
https://claude.ai/artifact/5Ez5CVEfSAxRZG7FF9YnBw (db doc
`decisions/beta-readiness`) and four follow-up questions in the chat.
IDs refer to the review and the wording catalogue.

- **Release:** the first public beta is **0.4.0**, published as a normal
  GitHub release marked Latest, titled "Panero 0.4.0 — Public Beta"
  (B01 a, B02 a). Test builds `0.4.0~dev.N`, candidates `0.4.0~rc.N`.
  Supersedes D-044's plan of a 0.3.1 fix release.
- **Formats:** .deb + AppImage, the AppImage built on Ubuntu 24.04, with
  update information (zsync), release notes and What's New; no update
  check inside Panero yet (B03 a, B04 a, B05 a).
- **Language:** English interface for the beta; the incomplete
  translations can be switched on (B06 a).
- **Acceptance criteria:** as in the review, section 11 (B27 a).
- **Fixes:** all of B07 (B07 a). Owner desktop checks: X1, X2, X3, X5
  work on Zorin; X4 Help › Panero Handbook does nothing. FS-2 (Enter on
  the last page) and UX-6 (Settings question) did not reproduce on the
  real desktop and are not changed.
- **Delete safety:** where there is no Trash, always ask "Delete
  permanently?" with the explicit wording, even with confirmations off;
  the key bar says Delete there (B16 a). No question for moving to the
  Trash by default (the setting stays); a clear question for permanent
  deletion (B15 a).
- **First start:** one page with three ways of working (two panels with
  the classic click, two panels commander, one panel), Appearance and
  "More options…"; nothing preselected, so D-009's commander default no
  longer applies to new profiles (B08 a, B09 a). The same choice goes
  into Quick Settings. New profiles pin Documents, Downloads, Pictures
  and hide hidden files (B10 a).
- **Wording:** the catalogue is adopted (B11 a), "Mark" everywhere
  (B12 a), US English, "…", Title Case menus and a writing and design
  guide `dev/STYLE.md` (B14 a). Help › User Guide opens the guide on
  GitHub (B17 a).
- **Status bar (B13 b, then the follow-up answer):** total first, marks
  after it: "11 items (4 files, 7 folders) · 19.6 KiB", with marks
  "… · 2 marked, 57 B".
- **Look:** Panero Line is the default for toolbar, sidebar and menus
  (B18 a, supersedes D-014 I1's default); the toolbar drops Compare,
  Pack and Unpack and reads Back, Forward, Up (B19 a); check badge on
  marked files by default (B20 a); new profiles hide the rwx column
  (B21 a). The owner finds the look outdated (X6): two or three looks are
  prototyped in the real app and shown on a page before one is finished
  for the beta (follow-up answer).
- **Tests:** cloud already tested by the owner with a private account
  (B22 note); test round in VMs and a failure round (B23 a).
- **Presentation:** README rework, screenshots, issue templates,
  Discussions, SECURITY.md (B24 a). Optional P2 polish where it fits
  (B25 a); P3/P4 and rejected items go to `dev/IMPROVEMENTS.md` (B26 a).
- **New requests (owner notes):**
  - A better cloud badge, and the badge also on thumbnails.
  - Image viewer on cloud drives: browse like Windows. Opening a photo
    downloads it, moving to the next or previous photo downloads that one,
    and the next photo is fetched one ahead; downloaded photos become
    "available on this device" under the drive's keep setting. This is a
    user action in the viewer, so the rule "never read cloud files
    automatically" (D-018) still holds for panels, thumbnails and previews.
  - Phones (MTP; iPhones' photo access through AFC): shown with the drives
    (drive list, drive buttons) and in a new "Devices" sidebar section;
    GNOME's gvfs on GNOME-based desktops, KIO's mtp worker on Plasma.

## D-046 — 0.4.0~dev.1 test results (2026-12-03, owner)

Page https://claude.ai/artifact/JME3X1niWs33q9mW7y6LWU (db doc
`decisions/beta-dev1-test`) and three answers in the chat.

- Works: W1 welcome page, L1 wording and status bar, E1 English, U1
  upgrade.
- **Selection (W2):** in the click-selects ways of working ("Two panels",
  "One panel") selected files look as in other apps: the blue selection
  background with the highlighted text, no check badge. Red marks with
  the badge stay for "Two panels, commander".
- **Drive buttons** above each panel are on by default (owner note).
- **Toolbar:** Compress and Extract are back on the toolbar (supersedes
  that part of D-045 B19); in one-panel mode Extract asks for the folder.
- **Menus:** size choices are radio bullets everywhere (the toolbar's
  Icon Size menu used checkboxes; the drive buttons' bullets).
- **Phones (P1):** the drive list showed the model code (V2515) while the
  phone calls itself X300, so KIO's mtp:/V2515 did not open; GNOME Files
  also failed afterwards (KDE's MTP service and GNOME's gvfs both claim
  the phone). Phones now go through GNOME's gvfs (`gio`) on desktops
  that run it and through KIO's mtp worker elsewhere, with the phone's
  real name; Panero never starts KDE's MTP service where gvfs runs.
- **Viewer (D1, C2):** a photo trashed in the viewer and restored with
  Undo comes back into the viewer; the strip shows thumbnails of cloud
  photos the viewer has loaded (a placeholder for the others; cloud
  drives give no thumbnails without reading the file).
- **Delete questions (D2, D3):** they become movable windows in Panero's
  own look (designed with the look prototypes). Deleting inside an
  archive did not remove the file (as in Krusader): Panero must report
  the failure, never pretend success.
- **Activity (C1, D1):** prototyped now with the look and built for the
  beta (answer): tabs for files and each connected cloud drive, a
  detailed history (deleted, copied, moved, renamed, downloaded,
  uploaded, including downloads by the viewer and Quick View), a status
  like OneDrive's on Windows, and the upload/download queue.
- **User guide (H1):** shorter, still complete (Stage F).
- **Icon size (L2):** not reproducible now; ignore until seen again.
- **Look (N1 = a, N2 = a):** the prototypes concentrate on the top of the
  window (toolbar, path bars and their small buttons); prototypes come
  before the AppImage.

## D-047 — 0.4.0~dev.2 test results (2026-12-03, owner)

Page https://claude.ai/artifact/Awj2cGJ91zv9N4RMtL4CBN (db doc
`decisions/beta-dev2-test`).

- Works: T1 toolbar and drive buttons, M1 bullets in size menus, V1 Undo
  in the viewer, D1 deleting inside an archive (the failure is reported).
- **Selection (S1):** the blue selection is right, but in the inactive
  panel the selected rows must turn gray (as in other apps when a window
  or list loses focus), not stay blue.
- **Ways of working (S1 note):** there is a fourth one, one panel with
  commander marking (reachable by switching "Two panels, commander" to one
  panel; Quick Settings called it "Custom"). It becomes a named choice,
  "One panel, commander".
- **Phones (P1):** the phone still showed as "V2515". Found on the owner's
  machine: "V2515" is the USB product name, which gvfs also uses for the
  phone before it is opened; the name the phone gives itself ("X300") is
  only known once the phone is open. KDE's MTP service (kmtpd in kiod5,
  started earlier by Krusader or 0.4.0~dev.1 and still running) held the
  phone, so gvfs could not open it ("Unable to open MTP device"). Panero
  now takes the name from gvfs's open phone, from KDE's service when that
  already holds it, or from a name it remembered, and opens the phone
  through KDE's service when that one holds it.
- **Cloud thumbnails (V2):** acceptable, improve where possible. The
  strip also gets the thumbnail of the photo fetched ahead and of photos
  already completely downloaded (rclone's cache); photos never downloaded
  keep the placeholder (a thumbnail would mean downloading the photo).
- **Check badge (chat, same day):** in commander mode the red marks are
  enough: no check badge on the icon by default (supersedes D-045 B20's
  default; the option stays in Settings › Appearance). The value the
  settings dialog saved since 0.4.0~dev.1 is dropped once (migration 10).
- **N1 = a:** the B5 prototypes next.
- **Question (chat):** can Panero replace the system's file handling, also
  the Open and Save dialogs of other apps? Answered on the B5 page with an
  overview; no decision yet.

## D-048 — B5 prototype answers and 0.4.0~dev.3 test (2026-12-04, owner)

Page https://claude.ai/artifact/2cFL49SiqnDqvbQmmPgkag (db doc
`decisions/beta-b5-prototypes`), and the chat of the same day.

- Works: S1 gray selection in the other panel, W1 "One panel, commander",
  B1 red marks without the check badge, V2 cloud thumbnails in the strip.
- **Phones (P1):** after a restart gvfs had the phone (as Files opens it)
  and Panero opened it, but mtp:/ no longer did: only one program can
  open a phone, and KDE's service (kmtpd) was now the one left out. The
  owner wants the system's way first and mtp:/ as the fallback. Panero
  now always mounts through gvfs first (on desktops that run gvfs) and
  uses KIO's mtp:/ only when that fails. The name on the button is the
  phone's own ("X300") when KDE's service has seen it, now or before, and
  gvfs's ("V2515") otherwise. Correction of D-047: gvfs keeps udev's model
  code also for an open phone; the phone's own name comes only from KDE.
- **Deleting on cloud drives (D2 note):** "I can delete from OneDrive
  without being asked. Please ask always in the cloud." Deleting on a
  cloud drive or in its offline copy (synchronised both ways) always asks,
  whatever "Confirm Trash" says, and names the drive ("It is removed from
  OneDrive."); "Do not ask again" is not offered there. Found while
  checking: moving to the Trash on a cloud drive copies the file into the
  Trash on this computer and removes it from the drive (KIO); KIO also
  leaves an empty `.Trash-1000` folder at the top of the drive.
- **T1 = d, keep the current top:** "A looks good, but we still need the
  option to see the system drives." The prototypes A–C are removed.
  Toolbars show icons only by default; text stays an option (right-click
  on the toolbar › Text Position, as until now); one toolbar never mixes
  buttons with and without text.
- **D3 = a, keep the delete question:** the second question for folders
  that are not empty (permanent deletion) gets the same design: one
  question for all of them, with Skip These Folders, Delete All and
  Cancel (Cancel by default).
- **A1 = c, both:** the flyout (A) under the Activity button, with "Open
  in a window" (B) for the full history; built with real data.
- **F1 = b:** step 1, Panero as the default file manager ("Show in
  folder" in other apps, folders opened from other apps), still in the
  beta, as a switch that can be turned off again; step 2 (Panero's own
  Open/Save dialog through the desktop portal) after the beta
  (`dev/IMPROVEMENTS.md`).
- **N1 = a:** build the choices, then the AppImage.
- **Drag & drop (chat):** dragging files from Panero into a Thunderbird
  message does not work (from Files it does), and into the browser not
  always. Found: Thunderbird and Firefox are Flatpaks on the owner's
  machine and may only read Downloads, so they need the document portal.
  Panero's portal key (D-022) stopped working after the first read
  ("Invalid transfer" on the second, checked against the real portal),
  and was handed out before the files were registered, in Qt's shared
  thread pool. The drag data now registers the files in its own threads,
  hands out the key only when complete, and keeps the transfer for
  repeated reads (ended a minute after the drag, or when Panero quits);
  also for the folder tree, Locate and copying to the clipboard.
- **Working mode (chat):** work as far as possible before asking the owner
  for tests and confirmations.

## D-049 — 0.4.0~dev.4 and AppImage test (2026-12-04, owner)

Page https://claude.ai/artifact/Ckxy3u9hQpEfjrGZJwQp5T (db doc
`tests/beta-dev4-appimage`), two screenshots (Activity window, delete
question) and the chat of the same day.

- Works: A1 the flyout while copying, A2 history, Show and Undo, A3 Open in
  a Window, A4 OneDrive in Activity, D2 deleting on cloud drives asks, T1
  icons-only toolbar, AI1 the AppImage starts, AI2 OneDrive, the phone and
  Activity from the AppImage. Owner: the Activity flyout and window are
  "really great" and look more modern than the other pop-up windows.
- **F1, default file manager:** works after a restart. The owner asked to
  say that a restart (or logging out and in) is needed: a note under the
  switch in Settings. A Panero that was already running only showed
  "Panero is ready" instead of coming to the front: GNOME refuses a
  window's own request when another window had input since. Panero now
  takes the current X time as its user time and asks to be activated as a
  task bar does (X11/XWayland). Checked with GNOME Shell as the window
  manager of the test display (`dev/scripts/gui-raise-test.sh`).
- **P1, phone:** Files opened the V2515, Panero showed "X300" and did not
  open it. A Panero bug: QUrl writes the host in lower case, so Panero
  looked for the gvfs folder `mtp:host=vivo_v2515_…` while gvfs names it
  `mtp:host=vivo_V2515_…`, then fell back to mtp:/, which cannot open a
  phone that gvfs holds. The folder name now keeps the case (and is found
  regardless of case). To be re-tested with the phone connected.
- **D3:** the non-empty folder question's title was cut off at the top.
  Qt sized the window for the unwrapped title; the question now takes the
  height its wrapped title needs at its final width, title aligned to the
  top.
- **Activity window:** in the running rows the state text was drawn over
  the name (a fixed width with the "Ignored" size policy gave the name's
  column no width); the selected history row showed a frame around the
  clicked cell, like an edit box. Both fixed. "All activity" said
  "Everything is up to date" while a copy was paused; it now says
  "1 operation paused".
- **Owner notes, done now:** the flyout that opened by itself for a copy or
  move closes about 2 s after everything is done, unless the mouse or the
  keyboard was used in it. The Activity window's running rows have a second
  line with from where to where ("From /a to /b", long folders shortened in
  the middle, the full text in the tooltip) and the items; the speed is
  under the amount; cloud rows say "Uploading to …" or "Downloading from …".
- **DD, drag & drop into the Flatpak Thunderbird and Firefox:** still does
  not work, and the taskbar does not raise windows while dragging. Found:
  Panero's portal transfer works end to end (new
  `dev/scripts/gui-dnd-flatpak-test.sh`: the Flatpak Firefox under Xvfb
  reads a file dropped from a folder its sandbox cannot see). On the
  owner's Wayland desktop Panero runs under XWayland (D-031, Zorin's
  system title bar) while Thunderbird and Firefox are Wayland applications
  (the Thunderbird Flatpak has no X11 access at all: sockets
  `wayland;fallback-x11`), so the drop has to cross GNOME's X11-to-Wayland bridge, and GNOME Shell
  (the taskbar) follows only Wayland drags. Proposed: the owner tries
  Panero on native Wayland (`QT_QPA_PLATFORM=wayland`, D-031's
  alternative) for the drops and the taskbar, compares the title bar, and
  decides between the system frame and native Wayland. On native Wayland
  the window-to-the-front fix above does not apply (GNOME then needs an
  activation token from the caller).
- **Later** (`dev/IMPROVEMENTS.md`): modern pop-up windows (rename when a
  copy meets a file of the same name, New Folder, …); easier buttons for
  the second panel in one-panel mode, without large buttons.
- **N1 = b:** fix what was reported, then the shorter user guide (H1)
  first. Other distributions (Stage E) later: the owner tests them on
  other systems later.

## D-050 — 0.4.0~dev.5 test and the public beta release (2026-12-04, owner)

The owner tested `0.4.0~dev.5` (page
https://claude.ai/artifact/XyG3pYrvSEUncL2BtF8KeM, db doc
`tests/beta-dev5`). P1 (the phone: Panero shows X300, the system V2515,
both open), F1, D3, AF, H1, DD1 and DD2 work. Decisions:

- **W1 = a, Panero is a Wayland window on GNOME desktops, Zorin
  included (supersedes D-031).** DD1–DD3 confirmed the bridge: from the
  usual X11 window drops into the Flatpak Thunderbird and Firefox fail,
  from a Wayland window they work, and "Show in folder" still brings
  Panero to the front there. `main.cpp` sets `QT_QPA_PLATFORM=wayland;xcb`
  on GNOME Wayland sessions when Qt's Wayland plugin and the QGnomePlatform
  title bar are installed (Qt 5 alone chooses X11 on GNOME), and removes
  it again once Qt has chosen, so programs Panero starts choose their own.
  An explicit `QT_QPA_PLATFORM` still decides. Without the title bar
  plugin (the AppImage) Panero stays an X11 window with the system frame.
  The .deb recommends `qtwayland5`.
- **AW, the Activity window's wording:** "Paused · From /…/L to /…/R" was
  too literal; the owner asked for the usual wording. The title says it
  as Windows and Files do: "Copying 3 items from Downloads to Documents"
  (folder names; the whole folders in the tooltip); the second line has
  only the state and the items, the speed under the amount.
- **Columns (owner note):** when the window was resized, the left panel's
  columns stayed fixed. Krusader (after Dolphin) switched "Automatically
  Resize Columns" off for a tab as soon as a column edge was dragged, and
  that tab's columns no longer followed the window. Now a dragged edge
  moves width between the columns beside it (the Name column keeps
  filling the panel), the setting is saved under a new key (`Fit
  Columns`), so tabs switched off that way are filled again, and a panel
  narrower than the Name column's minimum shrinks Name to the minimum
  instead of keeping the old widths. The header menu's option stays.
- **N2 = a and the owner's note "After this we can release":** after
  these fixes Panero 0.4.0 is released as the public beta (B01: a normal
  release titled "Panero 0.4.0 — Public Beta", Latest). The owner tests
  other distributions later; the release notes say Panero was tested on
  Zorin OS 18. About shows "0.4.0 Beta" (`PANERO_RELEASE_LABEL`).

## D-051 — Print Photos (2026-12-05, owner request; design by the agent)

The owner asked (2026-12-05) for "Prepare for Print" (D-043 idea): photos
at exact physical sizes, one photo with its crop or several of different
sizes and copies on one sheet, for beginners; print, PDF and images for
photo services; non-destructive; from the viewer and the file manager; no
release. The owner left the workflow to the agent ("determine the most
intuitive workflow"); D-048 asks to work as far as possible before the
next test. Plan: `dev/PRINT-PLAN.md`.

Decided (built in test build 0.5.0~dev.1):
- One window "Print Photos" (photos and per-photo settings left, the sheet
  in the middle, output right), opened by "Print…": Ctrl+P and the photo
  menu in the viewer (also "Print N Marked Photos…"), the file menu in
  the panels. No wizard, no desktop-publishing tools.
- Sizes are exact: positions in mm on a page of the paper's size, CUPS
  told not to scale (`print-scaling=none`), the printer's minimum margins
  respected, Borderless offered when the printer has it. Nothing is made
  smaller without the user's action: too large → Print Borderless / Make
  It Fit / another paper; overlaps → Arrange Again.
- Output at 300 ppi without enlarging; warnings below 150 ppi (soft) and
  100 ppi (blurry). A saved RAW edit (XMP) is printed as shown.
- Automatic arrangement (MaxRects, frames may be turned), more sheets when
  needed, the group centred; dragging makes the layout manual.
- Settings remembered in `panerorc` [Panero Print]; layouts are not saved.
- A notice bar of its own (KMessageWidget shows every type in the
  highlight colour under Panero's appearance).

Open for the owner on the test page: C1 default Fill or Fit, C2 centred
or top-left, C3 images per photo or per sheet, C4 a Print button in the
viewer header, C5 saving layouts.


## D-052 — Print Photos redesign; the system title bar (2026-12-05, owner)

The owner rejected the design of 0.5.0~dev.1 (a separate window opened
from a menu, the system file dialog to add photos, a small crop on the
sheet, a 5 mm margin, 10.0 × 15.0 cm sizes) and answered the proposal
page https://claude.ai/artifact/NdZyzckNddyAeZVxGvkzh5 (db doc
`decisions/print-redesign`), all as recommended (supersedes the window
parts of D-051; its rules on exact sizes, resolution and outputs stay):

- **R1 = a:** printing is a mode of the image viewer like Edit: a Print
  button in the header and Ctrl+P; Print… in the file manager opens the
  viewer in this mode. The separate window goes.
- **R2 = a:** photos are chosen in the strip: ✓ in the print, + to add,
  a badge with the copies; marked photos start in the print. No file
  dialog; photos from elsewhere through Panero (marks, a drop).
- **R3 = a:** a Crop tab shows the photo large behind a fixed frame of
  the print size; drag and zoom the photo; Whole photo as an option.
- **R4 = a:** presets 9 × 13 (8.9 × 12.7 cm), 10 × 15 (10.2 × 15.2),
  13 × 18 (12.7 × 17.8), 15 × 20 (15.2 × 20.3), A4 page, Passport
  (3.5 × 4.5), Custom.
- **R5 = a:** no margin of Panero's own; Borderless is chosen
  automatically when a photo should fill the paper and the printer can;
  it can be switched off.
- **R6 = a:** no gap between photos by default (one cut between two),
  with cut guides; the gap can be changed (owner note).
- **R7 = a:** build it as test build 0.5.0~dev.2 with a test page.

**Title bar (owner note on the same page):** the owner wants the system
title bar back: Panero's Wayland window (D-050 W1) does not look like the
other windows, and its edges and corners are hard to grab (a few pixels).
On GNOME, Wayland windows draw their own title bar (GNOME offers no
system frame to them), so the system title bar means an X11 window, and
then drops into the Flatpak Thunderbird and Firefox fail again (D-049
DD). Decision for 0.5.0~dev.2, to be confirmed on its test page: the
system title bar is the default again; Settings › Appearance has a
switch for the Wayland window, with that trade-off in its text. Supersedes
the default of D-050 W1.

## D-053 — Print and Photo Sheet; one crop; the Wayland window fixed (2026-12-05, owner)

The owner tested 0.5.0~dev.2 (page
https://claude.ai/artifact/XV5NxFchua9uZcDKyodQcR, db doc
`tests/print-dev2`; summary in `dev/LOG.md`) and answered the proposal
https://claude.ai/artifact/WhSZ3vPQwFAQmk6gminwVg (db doc
`decisions/print-sheet`). Supersedes the crop, tab and title-bar parts of
D-052 (sizes, no own margin, automatic Borderless and the gap stay):

- **S1 = a, two commands:** **Print…** (Ctrl+P) is the normal print of
  the photo shown: printer, paper, size (Fill the paper first), fill or
  whole photo, copies. **Photo Sheet…** (Ctrl+Shift+P) puts several
  photos in different sizes on sheets (10 × 15, 13 × 18, A4 …) and saves
  each sheet as one JPEG at its exact size for a photo lab or kiosk, or
  prints it, or saves a PDF. Both are in the viewer (Print button and its
  menu) and in the file manager's menu on photos.
- **S2 = a:** Print… with several photos chosen prints each photo on its
  own paper with the same settings; copies of a small size share a paper.
- **S3 = a, one crop:** cropping for printing is Edit's Crop (the same
  canvas, frame and handles, straighten, rotate, flip) with the frame
  locked to the print size, as a step with Cancel and Done; only for the
  print, the photo file is not changed. Edit › Crop and the print crop
  zoom like Adjust (−, Fit, +, Ctrl+wheel). The fixed-frame crop of
  0.5.0~dev.2 goes.
- **S4 = a, strip badges (Photo Sheet):** hollow ✓ = added with the
  automatic centred crop; filled **green** ✓ = cropped by the user
  (owner note); + = not on the sheet. Cropping a photo adds it. Adding a
  photo always arranges the sheets again (owner note).
- **S5 = b:** no edge on JPEG sheets for labs: photos may reach the
  sheet's edge (owner note: edges only matter for home printers, which
  have their own).
- **T1 = a, the window:** dev.2's switch did nothing on Zorin: Ubuntu's
  Qt 5.15 chooses Wayland on GNOME by itself and Panero never forced X11.
  The owner wants Wayland (drops into Flatpak apps) with easy edges and
  the system pointer. Panero stays a Wayland window on GNOME when Qt's
  Wayland plugin and QGnomePlatform's title bar are installed (otherwise
  X11, so no plain Qt title bar), takes GNOME's pointer theme and size
  (`XCURSOR_THEME`, `XCURSOR_SIZE`) and adds an 8 px grab band inside the
  left, right and bottom edges with larger corners, which hands the
  resize to GNOME (`QWindow::startSystemResize`). The Settings switch
  goes. Supersedes the title-bar part of D-052.
- **Also:** sheets lie one under the other (wheel scrolls, Ctrl+wheel
  zooms, a large "‹ Sheet 1 of 2 ›" bar); the selected photo gets only a
  frame; Arrange Again is a button; "Print a test sheet" goes; a photo
  taken out and added again keeps its crop for the session.
- **N1 = a:** build it as test build 0.5.0~dev.3 with a test page.

## D-054 — Fixes after the 0.5.0~dev.3 test; Save popup; closing asks (2026-12-06, owner)

The owner tested `0.5.0~dev.3` (page
https://claude.ai/artifact/4yaBKDew6v5A4xZ47ZXwV7, db doc
`tests/print-dev3`; results in `dev/LOG.md`) and answered the proposal
https://claude.ai/artifact/KFQeHVWGxYnnkrzr1sHSyn (db doc
`decisions/print-dev3`), all as recommended.

- **S2 = a, saving:** Save PDF and Save JPEG open one Panero Save popup
  (in Print and Photo Sheet): a Name, filled in and selected ("Photo
  sheet 10x15 2026-12-06" for sheets, the photo's name plus the size for
  a print), Save in (the photos' folder, or Pictures when they are on a
  slow drive; Pictures, Desktop, the last folder used, Other folder… with
  the system's folder chooser), a line saying what is written (several
  files get numbers after the name), Cancel and Save; an existing file is
  replaced only after asking. Replaces the folder-only JPEG choice and
  the system Save dialog for the PDF.
- **C1 = a, closing with unsaved work:** closing the viewer asks
  "Cancel / Close Without Saving / Save…" when the work is unsaved: in
  Photo Sheet when a sheet has photos, in Print when the user cropped or
  changed something. A save or a print counts as saved until the next
  change. Save… runs the chosen output and closes after it succeeded.
  Built: Close in the bar and Esc only leave the mode and, as before,
  keep the photos and crops until the viewer closes, so nothing is lost
  there and they do not ask; on closing the viewer the mode is shown
  again with the work before the question.
- **T1 = a:** the Wayland window stays as in D-053. The system's X11 title
  bar together with drops into the Flatpak apps is not possible on GNOME
  (D-049, D-050).
- **Clear fixes (owner notes):** a click anywhere on the viewer's Print
  button opens its menu (no small arrow); the crop panel shows the same
  size chips; Custom's fields are always shown, grayed until Custom is
  chosen (clicking one chooses Custom); Enter applies a typed size; the
  passport chip reads "3.5 × 4.5". P3 (measured) and S5 are tested on the
  next build.
- **N1 = a:** test build 0.5.0~dev.4 with a test page; merge into `main`
  after the owner's OK, no release.

## D-055 — Product direction, round 1: a file manager with a family of tools (2026-12-07, owner)

The owner answered the round 1 page
https://claude.ai/artifact/Cmfon5x947Eav5HGCcVorP (db doc
`decisions/direction-round1`). The research and proposals are in
`dev/DIRECTION-2026-12.md`; the candidate IDs (PH-, DOC-, MED-, TXT-, FM-,
X-) are defined in its section 6. Everything was answered as recommended,
with the additions and notes below. A4 was reopened (see D-056).
Nothing is implemented before the master plan (Phase 24).

- **G1 = a:** Panero becomes a file manager with a family of tools:
  - Panero Photos (today's image viewer);
  - Panero PDF;
  - Panero Player;
  - later, Panero Text.

  Each tool opens from a panel and also on its own from the app menu.
  All share one design, the same keys, one Undo and one Activity list.
- **G2 = a:** each tool covers the everyday job, then hands over with
  "Open in …" (GIMP, LibreOffice, Kdenlive). The limits for each tool are
  in DIRECTION section 7.
- **G3 = a:** the tools are named Panero Photos, Panero PDF, Panero Player
  and Panero Text.
- **G4 = a:** the icon family as drawn in `dev/mockups/tool-icons/`:
  Photos teal as today, PDF crimson and coral, Player indigo and violet,
  Text amber and yellow.
- **T1 = a:** Panero PDF comes in two steps.
  - First: reading (page strip, outline, search, zoom, remembers the
    page), printing through Panero's print, page changes (rotate, delete,
    reorder, extract, combine, split), and Create PDF from photos.
  - Then: filling forms and placing a signature from a picture.

  Highlights and notes are decided in round 2.
- **T2 = a:** Panero Player plays video and audio and trims without
  re-encoding. It has no media library.
- **T3 = a:** Photos shows and plays videos (PH-1).
- **T4 = a:** Panero Text comes late in the order; formatted Markdown in
  Quick View comes early.
- **T5, photos:** planned are PH-2 (import), PH-3 (Convert & Resize),
  PH-4 (date taken in Multi-Rename) and PH-6 (slideshow). The owner also
  added PH-5 (markup), PH-7 (ratings), PH-9 (apply an edit to all marked
  photos) and PH-8 (similar photos). PH-10 (histogram) stays an option;
  PH-11 is no.
- **T6, file management:** planned are FM-1 (actions for the file type),
  FM-2 (search bar), FM-3 (duplicates) and FM-11 (modern pop-ups). The
  owner also added FM-4, FM-5, FM-6, FM-8, FM-9 and FM-10, with these
  notes:
  - **FM-2:** an option "Search inside documents". When it is on, the
    results also list documents that contain the words, without where in
    the file; the user opens the document and searches there. Offered
    only if it stays fast, which is measured before it is built.
  - **FM-4:** recent places can be hidden. The usual folders (Home,
    Desktop, Documents, Downloads, Pictures, Music, Videos) are pinned by
    default.
  - **FM-5:** the metadata columns can be hidden.
  - **FM-8:** round 2 reviews the risks again before it is planned. Panero
    should at least never open another file manager or a system file
    dialog itself. Today the "Open" button after saving in Prepare for
    Print does exactly that (`QDesktopServices::openUrl` in
    `PaneroPrintMode::showResult`); this is to be fixed. The owner wants
    other programs' Save dialogs to be Panero's when that can be done
    safely.
  - **FM-7 (tags):** rejected: "never needed, not in the future".
  - **FM-12 (checksum):** not chosen; it stays a future idea.
- **F1 = a:** Quick View uses the tools' engines and actions and continues
  in the tool at the same page or time.
- **F2 = a:** whether files opened from other programs go to Panero's
  tools is the owner's choice: one switch per tool, off by default.
- **A1 = a:** one Panero process; each tool's code is loaded the first
  time it is used. **Owner requirement:** a crash of a viewer or tool must
  not lose or damage a copy, move or packing that is running; there must
  be a fallback. Round 2 specifies it: running operations survive the
  crash or are recovered, and on the next start partial files are removed
  or offered for resuming.
- **A2 = a:** a shared tool kit comes before the first new tool. The
  owner's note: the image viewer is the starting point but not the model
  as it is; it gets polished too, and round 2 reviews the kit's design.
- **A3 = a:** Poppler and the qpdf program (run as a separate process) for
  PDF; libmpv for playback.
- **A4, reopened:** the owner asked whether porting first, before the
  tools, is better, and whether a fresh start from a newer Krusader (2.9,
  2.10) would be more future-proof. "I do not mind a fresh start, but
  just if meaningful." Measured in DIRECTION section 9.4 and asked on the
  round 1b page; decided in D-056. Round 2 waits for it.
- **O1 = a:** the order is foundation → PDF → Player and videos in Photos
  → photo work → forms, signature, trimming → file management → Text.
  Where Qt 6 goes follows D-056.
- **O2 = a:** one test build per phase. Small phases may share one build.
- **General notes:**
  - Retest everything when the work is done.
  - The owner reported two bugs (now Known problems in `dev/PLAN.md`):
    the Activity flyout sometimes stays open after a copy has finished,
    and cancelling a ZIP creation leaves the partial archive behind (it
    must be removed).
  - All of Panero's pop-ups get the new design (FM-11).
  - The first start gets more setup steps, including adding a cloud
    drive (round 2).
  - The Qt 6 and Krusader question is settled before round 2.

## D-056 — The base: merge upstream, Qt 6 when Zorin has KF6, upstream fixes now (2026-12-07, owner)

The owner answered the round 1b page
https://claude.ai/artifact/D6xgjj5js5knN6Fvjrz3te (db doc
`decisions/base-round1b`), all as recommended. The measurements and
reasons are in `dev/DIRECTION-2026-12.md` section 9.4. This replaces A4
of D-055.

- **B1 = a, merge:** Panero gets Krusader's Qt 6 work by merging upstream
  into Panero, after formatting Panero's Krusader files the way upstream
  does. There is no fresh start from a newer Krusader. Later Krusader
  releases come in the same way.
- **B2 = a, timing:** Panero switches to Qt 6/KF6 in one dedicated phase
  when Zorin OS offers KF6 (expected Zorin OS 19 on Ubuntu 26.04, 2027;
  a beta counts). It switches earlier if another trigger fires: a target
  distribution drops KF5, a needed function exists only in Qt 6, or a
  Wayland problem can be solved only with Qt 6. The new tools come first.
  Until the switch, the rules in `dev/ARCHITECTURE.md` section 7 apply:
  - work stays in Panero's own modules;
  - only APIs that Qt 6 still has;
  - engines that do not depend on the Qt version;
  - upstream fixes are taken over;
  - the triggers are checked at every phase end.
- **B3 = a, upstream fixes:** upstream Krusader's bug fixes since 2.9.0
  that apply to Panero are taken over in the foundation phase. Each one
  is checked against Panero's code and tested; they include crashes in
  bookmarks, archives, ISO images, sort order and tabs. After that,
  upstream fixes are checked at every phase end.

## D-057 — The tools in detail (round 2) (2026-12-07, owner)

The owner answered the round 2 page
https://claude.ai/artifact/Hi4gvWN4sUf86hk3N8ynzB (db doc
`decisions/round2`). The specification is `dev/TOOLS-SPEC.md`, now
updated to these answers. The mockups were shot from the real build
(local branch `mockup/round2`, never merged). All answers are as
recommended except PH1.

- **K1 = a:** all seven polish points (K-1–K-7) are part of the
  foundation. A design build comes first for the owner's OK, before the
  other tools copy the design.
- **P1 = a:** Panero PDF shows continuous pages with a page column (pages
  or outline, can be hidden). One page at a time is used in full screen
  for presentations.
- **P2 = a:** a PDF is printed by sending the PDF itself to the printer,
  with Panero's printer and paper choice.
- **P3 = a:** highlights and notes come with forms and signature (phase
  29), using the same drawing tools as Markup in Photos.
- **P4 = a:** text is selected with the mouse and copied.
- **M1 = a:** the player's controls float over the video and hide after
  2 s.
- **M2 = a:** trimming works as shown: a cut at the nearest key frame
  without re-encoding, using the FFmpeg libraries that come with mpv in
  a helper process, saved as a copy.
- **M3 = a:** audio plays in Player with the cover, the title and the
  folder as a list. There is no library.
- **PH1 = b (not the recommendation):** imported photos go to
  `Pictures/YYYY-MM` (a folder per month, by date taken).
- **PH2 = a:** ratings are stars 1–5 (XMP Rating), with a filter in the
  strip and a Rating column.
- **F1 = a:** F3 opens Panero's tool for PDFs, videos and music, and
  Krusader's viewer for text until Panero Text exists.
- **S1 = a:** "Inside documents" uses the desktop's index (LocalSearch or
  Tracker, Baloo) when it is there, and Panero's own direct search
  otherwise.
- **FM8 = a:** Panero can be other programs' Open and Save dialog,
  through a switch in Settings. A separate `panero-portal` process
  shows it, with an automatic fallback to GNOME's dialog on any error or
  delay. It is built last in the file manager phase. Panero never opens
  another file manager itself.
- **FM11 = a:** Krusader's remaining pop-ups get Panero's design in the
  foundation.
- **C1 = a:** every operation is recorded in a journal. At the next start
  Panero offers to continue it or to clean up, and cancelling removes
  partial files. A separate background process for copies stays a later
  option.
- **FS1 = a:** the first start becomes a short assistant: way of working,
  look, folders, cloud drives, what opens with Panero, ready.
- The phases 25–31 and the Qt 6 phase follow the page; the master plan
  is in `dev/PLAN.md`.

## D-058 — Print fixes after the owner's calibration prints (2026-12-08, owner)

The owner printed the calibration charts (`dev/PRINT-PLAN.md` §11) on an
HP Smart Tank 7300 on plain A4: in portrait every size measured exactly,
and the saved 10 × 15 JPEG has the lab size. Proposal
https://claude.ai/artifact/GGAcud8N9bjrTiTGZKDMrr (db doc
`decisions/print-calibration`), all answered (a):

- **L1 = a, landscape:** landscape sheets printed wrongly (the driver
  turned or placed the landscape page). Printers now always get an
  upright page; `PaneroPrintRender::print()` turns a landscape sheet a
  quarter clockwise onto it (the sheet's left edge on the page's top),
  which matches how the printer's minimum margins are already turned in
  `PaneroPrintLayout::marginsMm()`. PDF and JPEG keep landscape pages.
- **E1 = a, the printer's edge, as the owner narrowed it:** only the
  right and the bottom. The printer reports 2.96 mm on every side (IPP
  `media-*-margin` 296); the owner measured about 2.5 mm more lost at the
  right and the bottom. The proposal said "at least 5 mm"; built as 6 mm
  (`PaneroPrintLayout::printerEdgeMm`), because 5 mm would still cut
  about 0.5 mm on this printer. Applied in `PaneroPrintSizes::paperFor()`
  (printers only), not to borderless papers, PDF or JPEG.
- **J1 = a, Print's JPEG:** Print… offers JPEG Files for a Photo Lab and
  Sheets as JPEG Files. With the lab files the Paper section stays and
  says "No paper: each photo is saved as its own file at its print size
  (10.2 × 15.2 cm → 1800 × 1200 pixels)"; sheets get names with their
  paper ("beach 10x15 on A4").
- **N2 = a:** test build 0.5.0~dev.5; the owner prints one landscape
  sheet and a photo near the right and bottom edges; if right,
  `feature/print-photos` is merged into `main` (no release).

## D-059 — Panero's pop-ups for the remaining dialogs (FM-11) (2026-12-08, owner)

Design page https://claude.ai/artifact/NwGb3cuybiM8uivNsXJhUr (db doc
`decisions/fm11-popups`), built from real `PaneroPopup` prototypes
(branch `mockup/fm11`, never merged). The owner confirmed the answers in
the chat on 2026-12-08:

- **P1 = a:** questions with one field become Panero pop-ups: New
  Folder, New Text File, New Symlink and Hardlink, Redirect Link, a new
  folder for pins, an archive's password. The heading says where;
  problems with the name show under the field at once; the verb button
  is greyed until it can work.
- **P2 = a:** Copy and Move (F5, F6) ask with one pop-up in both modes:
  the path (with a folder button), recent and pinned folders as chips,
  and Later (today's queue, F2). It replaces Krusader's
  `KUrlRequesterDlgForCopy` and the one-panel `PaneroDestinationDialog`.
- **P3 = a, P4 = b:** "File already exists" is Panero's pop-up: both
  files with size and date (which is newer or larger), Replace, Keep Both
  ("notes (2).txt"), Skip, "Same for the other N". **Enter is Keep
  Both** (files are safe first; Replace is one click). Folders that clash
  are merged, as today.
- **P5 = a:** the forms Compress, Extract, Split, Combine, Checksums,
  Folder Sizes, Mark Group and Connect to Server become pop-ups with a
  few fields; rarely used options sit under "More options". The checksum
  wizard becomes one pop-up with the result; Mark Group a pattern field
  with recent patterns as chips; Folder Sizes shows its result as a
  message.
- **P6 = a:** Properties and Change Attributes become Panero's
  Properties pop-up (rename, type, size, where, dates, Opens with,
  "Others can: not open it / view it / change it", Run as a program);
  "All Properties…" opens KDE's dialog for owner, group, special
  permissions and checksums.
- **P7 = a:** KIO's other questions during a copy (cannot read, cannot
  write) become a warning pop-up with the same answers: Skip, Skip All,
  Retry, Cancel.
- **P8 = a:** Search, Synchronize Folders, Locate, Manage User Actions,
  Mount Manager, Frequent Folders and the packing progress window stay
  until their phases (Search FM-2 and Disk Usage FM-6 in Phase 30;
  packing moves into the Activity there). Only their wrong titles and
  texts are fixed now ("Panero::…", "ActionMan - …", "MountMan - …",
  "Konfigurator").

## D-060 — 0.6.0~dev.2 tested; the backports; how testing works from now on (2026-12-11, owner)

The owner's results (pasted summary; the questions are in
`dev/pages/p25a-dev2.json`):

- **Works:** D2, D3, D5, D6, D7, D9, D10, D12, P1, P2, C4, Q2, Q3.
- **Findings for 0.6.0~dev.3:**
  - D4: Later works; its name should say what it does, for example
    "Add to Queue".
  - D8: Ctrl+P is the usual Print; Split must not take it. Split and
    Combine belong in the right-click menu.
  - D11: the port field's up/down arrows are drawn wrongly.
  - C1: a copy continued after an interruption sometimes ends with a
    file smaller than the original. **Reliability bug, first.**
  - C3: while packing, no progress and no name of the file being packed
    are visible.
- **Not tried** (D1, C2, Q1, O1–O3, V1, V2): Claude checks these itself.
- **Backports (`dev/BACKPORTS.md`):** B1 = a (remote editing with an
  external editor, Phase 30, with tests); B2 = a (fix only the rpm/deb/war
  archive case, the location bar stays immediate); B3 = a (a failed delete
  or move to the Trash says so in a Panero pop-up, with a window test);
  B4 = a and B5 = a (only if the check shows the crash or the wrong
  window place; Claude makes these checks itself).
- **N1 = a:** fix the findings and the chosen backports in 0.6.0~dev.3;
  then Phase 25A is done and 25B starts.
- **How testing works from now on (owner's note):** most of the checks
  could have been done by Claude. Claude tests by itself (window tests,
  screenshots) and puts screenshots of what the owner should judge on the
  page for accept / reject / comment; the owner tries only what needs a
  person (real hardware, feel, taste). Work continues phase after phase
  until a decision of the owner or a blocker is needed. It must make no
  difference which Claude account a session uses (owner pages are local
  files, D-060 and `dev/pages/README.md`).

## D-061 — 0.6.0~dev.4 tested; 25B done; how Photos saves (2026-12-18, owner)

The owner's answers on `dev/pages/p25b-dev4.json` and
`dev/pages/p25b-activity.json` (db docs `tests/p25b-dev4`,
`tests/p25b-activity`), and the approval "go ahead and do all steps" of
the agent's proposal for Phases 26 and 27 (the recommended answers of the
Phase 26 and 27 pages).

- **25B accepted** (all 18 checks); D1, T1 = a; N1 = a (start Phase 26).
- **Activity button (A1 = c, note):** the look is a setting, Settings ›
  Appearance › Look › "Activity button": a ring with the percentage,
  **the percentage and the time left (default)**, or a small card (what
  runs, a bar, percentage and time). The other prototypes (A, E–H) are
  removed. The taskbar cannot show progress on Zorin (only a count while
  Panero is not in front), so nothing is drawn outside the window.
- **S1 = a:** Shift+F8 = Delete Permanently (with Shift+Del and Ctrl+Del).
- **Notes:** the zoom control's − and + use the whole height when text is
  under the icons; **Edit** for one photo in Quick View's footer and the
  menu's Photos section; programs whose icon is only in
  `/usr/share/pixmaps` (VS Code) show it.
- **W1 = a (and the note "saving in the photo viewer should have the
  Panero look"):** Print, Create PDF, Photo Sheet and the editor's Save a
  Copy / Export a Copy use the kit's Save popup (name, folder, format for
  a copy) and Panero's file chooser for Other Folder…; the editor's save
  question is a Panero pop-up. Supersedes D-054's "system's folder
  chooser".
- **W2 = a:** a file the user agrees to replace goes to the Trash before
  the new one is written, in Photos as in PDF.
- **C1 = a:** Create PDF has Margins: None or Small (1 cm). "The photo's
  own size" as the page is deferred: Print's layout has one paper for
  all pages; per-page papers come with Phase 28 or on request.

## D-062 — Phase 27 integrated; libmpv's licence (2026-12-18, owner)

The recommended answers of the Phase 27 page (`dev/pages/p27-advance.json`),
approved with "go ahead and do all steps":

- **S1 = a:** in Photos, Space plays and pauses a video (as every player);
  → and the strip still go to the next file.
- **S2 = a:** one Player window: another video or song opened from Panero
  plays in the window already open.
- **L1 = a:** Ubuntu's `libmpv2` binary is GPL-3+ (it links libsmbclient).
  Only the Player's plugin links it. The Panero package as a whole is then
  distributed under the GPL version 3; Panero's own code stays
  GPL-2.0-or-later (GPL-2.0-or-later allows GPL-3). Recorded in
  `LICENSING.md`, `debian/copyright` (Comment) and `dev/PROVENANCE.md` §4.1.
- **Test build:** Phases 26 and 27 go to the owner together as
  `0.8.0~dev.1` (from `feature/p27-player`); nothing goes into `main`
  until the owner accepts them.

## D-063 — 0.8.0~dev.1 tested: video, icons, defaults, Activity, PDF's Hand (2026-12-19, owner)

The owner's answers on `dev/pages/p26p27-dev1.json` (db doc
`tests/p26p27-dev1`) and the notes, with the request "recheck the video
issue and fix it, together with the other fixes".

- **Accepted:** every N, R, P, G, F, V, M and H check; T4 works. T2 and
  T3 were not tried yet (they come back on the next page).
- **N1 = b:** another round first, `0.8.0~dev.2`. **M1 = b:** `main`
  stays as it is until the next release.
- **T1, video "not playing properly" in Photos, Quick View and the
  Player.** Rechecked on the owner's kind of session, GNOME 46 on Wayland
  with the owner's phone videos (HEVC, turned by their metadata), in a
  private GNOME Shell; the Xvfb window tests (X11) could not show it:
  1. For pictures drawn in memory (Photos, Quick View, the Player without
     OpenGL) libmpv leaves the fourth byte of each pixel undefined; a
     Wayland window takes it as transparency, so the picture was
     transparent, black or torn. Panero makes every frame opaque.
  2. libmpv 0.37's default chroma scaler, with hardware decoding and a
     picture turned by its metadata, turns the colour differently from the
     brightness: ghosted colours in the Player. Panero asks for the
     bilinear chroma scaler (no visible difference otherwise; the start
     stays under 400 ms).
  3. Hardware decoding asks the main graphics chip first (VA-API, then
     what else is safe): on a laptop with two graphics chips the second
     one stays asleep.
  4. A turned video's frame in the strip, its size in Photos and in the
     Player are given as shown (a phone video held upright: 1080 × 1920).
  New window test `dev/scripts/gui-wayland-test.sh` (a private, headless
  GNOME Shell): the taskbar icons and the colours of a turned test video
  in the Player (OpenGL and memory), Photos and Quick View.
- **Taskbar icons (note):** GdkPixbuf did not recognise Panero's SVG icons
  (a long comment before `<svg>`), so the tools' windows had no icon in
  Zorin's taskbar. The `<svg>` element now comes first, and each tool also
  installs PNG icons in the usual sizes.
- **Defaults after installing (note):** at its first start after being
  installed, once per user ("Tools Made Default"), Panero makes Panero PDF
  and Panero Player the default programs of their file types. The program
  that was the default before is remembered and comes back when the switch
  is turned off in Settings › Desktop Integration; a switch the user has
  set is left alone; Photos stays as it was (asked on the next page). Done
  by Panero, not by the package: a package does not change a user's own
  choices.
- **T5, Activity ("do not pop up the activity, it can remain just in the
  bar"):** a new copy or move no longer opens the Activity list; it shows
  in the Activity button (ring, percentage, time left). The list opens on
  a click, as before; questions and errors still come as pop-ups.
  Supersedes the flyout that opened by itself (D-049).
- **PDF (note "more similar to Adobe Reader: a pan or arrow, or select
  text"):** Select Text (V) and Hand (H) in the header, as in Adobe
  Reader. The Hand drags the pages and still follows a clicked link; the
  middle button drags with either; Ctrl+A selects the text of the page
  shown; a right-click offers Copy, Select All on This Page, Select Text
  and Hand. The choice is remembered.
- **Found while testing:** a quit signal (SIGTERM, as at logout) saved the
  settings inside the signal handler; with a video playing that broke the
  program's memory and the quit became a crash. The handler now only
  wakes the main thread, which saves and quits.

## D-064 — 0.8.0~dev.2 tested; a Cloud button; Phase 28 integrated (2026-12-19, owner)

The owner's answers on `dev/pages/p27-dev2.json` (db doc `tests/p27-dev2`)
and the requests after it.

- **Accepted:** all ten pictures (W1–W3, I1, I2, D1, A1, H1, H2); T2–T6
  work. **T1 (video with the owner's own files):** works, except "full
  screen is also breaking the app, it is all black".
- **P1 = a:** Photos becomes the default program for photos too, once.
  It has its own "done" key ("Photos Made Default"), so those who already
  had "Tools Made Default" from dev.1 or dev.2 get it at their next start;
  a switch the user has set is left alone.
- **N1 = a:** Phases 26 and 27 are done; Phase 28 next. `main` stays
  unchanged (M1 = b of D-063).
- **The Activity button split (owner's question, option a of three):**
  a **Cloud button** beside Activity, shown only once a cloud drive is
  set up. One drive: its own icon; several: a cloud. The same ring as the
  Activity button: the accent arc shows the uploads' and downloads'
  progress (a turning quarter when their size is unknown); a badge in the
  shapes and colours of the Activity's places: a tick when up to date,
  pause, a red "!" when a drive needs attention. A drive that is not
  connected yet only greys the icon (drives connect when opened; a cross
  there looked like an error at every start). A click opens the **Cloud
  Drives** flyout: the drives' state, their transfers and history, tabs
  All and one per drive when there are several, Open (the drive) and Open
  in a Window. The **Activity button and its flyout show the file
  operations only** (copies, moves, deletions, packing). The Activity
  window stays the one place for everything (All activity, Files, All
  cloud drives, each drive). Clear History clears what is shown.
  Supersedes the one combined button and flyout of D-033 and the cloud
  quarter and red dot on the Activity button (D-048 A1). The proposal
  named Pause/Resume for the cloud list: rclone's uploads cannot be
  paused, so there is none. Toolbar layout 41 (the local toolbar file is
  rebuilt once, shortcuts kept).
- **Full screen black on Wayland (T1):** Qt 5.15 draws a window with an
  OpenGL widget through one shared GL surface; in full screen with Qt's
  own window decorations (GNOME) that surface stays black. Reproduced
  with a few lines of Qt in a private GNOME Shell; a plain window, or a
  native OpenGL child window, is fine. On Wayland the Player now renders
  with OpenGL off-screen and reads each frame back into a normal window
  (`ImageSurface`, `Engine::OpenGL`); X11 keeps the OpenGL widget.
  `PANERO_PLAYER_RENDER=widget` brings the widget back for comparison.
  `gui-wayland-test.sh` goes into full screen and back with the Player
  (OpenGL and memory) and Photos' video.
- **Notes:** the Player's strip has no mark circles (a list to play);
  the mouse wheel over a video in Photos goes on to the next item, as
  over a photo (touchpads: one step per gesture); "Opening image…" no
  longer flashes while browsing: the photo before stays until the next
  one is read (at most 400 ms, then an empty page).
- **Phase 28 integrated** (`feature/p28-photos` up to `94f7f83b2`):
  Import, Convert & Resize, the date taken in Multi-Rename, the
  slideshow, star ratings, Paste Edit to Marked Photos. The parts of
  Phase 29 built on that branch later (PH-8, PH-5, Fill & Sign) are left
  for Phase 29. **Videos in the slideshow** (TOOLS-SPEC §3.3): a video
  plays to its end, or its first 10 seconds; the slideshow bar's Videos
  menu chooses, shown when the show has videos (remembered).
- Test build `0.9.0~dev.1`.

## D-065 — 0.9.0~dev.1 tested; Import and Convert & Resize out; Phase 28 done (2026-12-21, owner)

The owner's answers on `dev/pages/p28-dev1.json` (db doc `tests/p28-dev1`).

- **Accepted:** the Cloud button and its flyout (K1–K4), video in full
  screen on Wayland (F1), the Player's list without marks (F2), the date
  taken in Multi-Rename (N1), the slideshow and its videos (W1, W2),
  ratings and their filter (T1, T2), Paste Edit to Marked Photos (E1–E3);
  X1–X3 and X5 work with the owner's own files, OneDrive and photos.
- **Import (PH-2) out:** I1–I3 and X4 rejected: "I do not want the import
  from camera or phone … I never used import in my life, I always copy by
  myself." Q1 (Import… in Photos' menu) = a with the note "completely
  remove the import". The module, its notice and its tests are removed;
  TOOLS-SPEC §4.1 and D-057's PH-2 are dropped.
- **Convert & Resize (PH-3) out:** C1, C2 rejected: "remove the convert
  and resize. We do not really need it. If we edit, we can resize it
  anyway." The mode, its menu entries and the program's work are
  removed; the rules (`PaneroConvert`) stay for Send by E-mail (Phase 30,
  smaller photos for e-mail).
- **Marks easier to see** ("the blue dot with the check looks good, but
  it is not so clear to see (what is better, red, green or what?)"):
  agent decision, to be confirmed on the next page: the mark colour of the
  file manager (red: "Marks are red rows", D-047, STYLE), so a mark looks
  the same in the panels and the tools; the strip's badge 24 px instead of
  20, a white ring and a soft shadow; the Mark button's filled circle in
  the same red. Green stays the colour of "adjusted" in Print (D-053),
  blue the accent of buttons and the current photo.
- **The Rating button** ("the zoom icon on it … is wrong"): with labels
  under the icons (the owner's header) every menu button of a tool header
  drew the zoom's magnifier, every accent button a pencil. Each button
  draws its own icon now (Rating a star, Print a printer, Pages its own).
- **Browsing the phone** ("really slow or it is freezing Panero … Files is
  faster … DCIM and then Camera … do not delete anything from the
  phone"): measured read-only with the owner's phone
  (`dev/scripts/phone-browse-bench.sh`): the Camera folder (2,158 files)
  took 3.3 s in Panero, 1.1 s with GIO, the way Files lists. Panero lists
  gvfs folders with GIO now (1.3 s), does not list folders ahead there (a
  phone answers one request at a time) and does not read a folder just
  read again at once. No stall of the window in any step, in Photos on
  the phone neither. The Import notice's scan (removed) read the whole
  DCIM each time a phone was opened.
- **Old-style windows** ("for example the batch rename"): every dialog
  window gets Panero's window style when it is first shown
  (`PaneroWindowStyle`, installed once in `main.cpp`): the pop-ups' design
  (D-059) for bigger windows. Sections are bold headings without frames,
  tabs are pills, fields, lists and buttons are rounded, buttons have no
  icons, the verb is in the accent colour. That reaches Multi-Rename,
  Settings, Synchronize Folders, Search, Locate, Manage User Actions,
  Mount Manager, Frequent Folders, What's New, Report a Problem, KDE's
  Keyboard Shortcuts and Configure Toolbars, and every new window without
  code of its own. Pop-ups and the Activity window keep their own.
  Multi-Rename's Start is "Rename" now, last in the row; its pattern parts
  are chips. Search and Disk Usage are replaced in Phase 30 (Find, What
  takes space). Measured: the style takes 4–9 ms for a window, 70 ms for
  Settings (all its pages).
- **N1 = a:** Phase 28 is done; Phase 29 next. The fixes above and Phase 29
  go into one test build, `0.10.0~dev.1`.

## D-066 — 0.10.0~dev.1 tested; Phase 29 done; PDF tabs (2026-12-22, owner)

The owner's answers on `dev/pages/p29-dev1.json` (db doc `tests/p29-dev1`).

- **Accepted:** D1, D2, D4, D6 (marks in red, the Rating star, every other
  window and Manage User Actions in Panero's style), Similar Photos
  (S1–S3), Markup (K1, K2), Fill & Sign (F1–F6), Trim (M1–M3); X1–X6
  work with the owner's phone, photos, a real form and videos. D3
  (Multi-Rename) and D5 (Synchronize Folders) were not marked: shown
  again on the next page.
- **Q1 = a:** marks stay red, the file manager's mark colour.
- **Q2 = a:** Fill & Sign is an accent button with its name, beside Pages.
- **Q3 = a:** Cancel sits beside the main button (Save, Done, Open) in
  every mode, as the round 2 mockups: Fill & Sign moves its Cancel, and
  so do Print's crop step and the file chooser; TOOLS-SPEC §1.1 follows.
  Modes with nothing to discard (Print, Similar Photos) keep Close on the
  left.
- **Q4 = a:** "starts at the nearest key frame" stays as it is.
- **N1 = a:** Phase 29 is done; Phase 30 next (integrated on
  `feature/p30-work`, test build `0.11.0~dev.1`).
- **The PDF icon** ("why do I see the pdfs … having as icon the adobe
  reader icon? is it something that you did … The look does not match
  with the other icons"): Panero's file icons are Papirus (D-024), and
  Papirus draws PDF files with Adobe Acrobat's mark. Panero now ships
  its own PDF icon in their place: Papirus's text page in PDF red with
  white lines, at every size (made by `fetch-papirus-icons.sh`, noted in
  the theme's SOURCE).
- **Tabs in Panero PDF** ("please add tabs if I want to open a second
  pdf. I should be able to drag the tab out to have than that one in a
  windows, or drag it back to have a tab. If multiple are open, ask
  before closing"): the kit's `PaneroTabbedWindow` (for Panero Text
  later). A second PDF opened from Panero, the command line or Open…
  comes into the PDF window used last as a tab; a file already open
  shows its tab. The tabs sit above the header (each header belongs to
  its PDF, as in a browser or Acrobat) and show from two PDFs on, in any
  window, so a one-tab window can be dragged onto another. A tab dragged
  off the row becomes a window; dropped on another window's tabs it
  becomes a tab there, where it is let go; the tab's menu has Move to
  New Window, Close Tab, Close Other Tabs. Ctrl+Tab, Ctrl+Shift+Tab,
  Ctrl+W, a middle click. Closing a window with several PDFs asks
  ("Close 3 PDFs?", Close All or Cancel); a PDF with unsaved changes in
  a mode still asks for itself. Agent decisions: the tabs above the
  header (Panero Text's mockup had them under it; one design for both is
  asked on the next page), Esc still closes the window (with the
  question), the window 60 px wider by default (1160) so that the header
  with two named buttons keeps Print and Properties.
- **Drop-down lists** (the owner's note during the round: "the drop
  downs from the settings (check others too) is having a display issue"):
  since `PaneroWindowStyle` (D-065) gave combo boxes a style sheet, Qt
  drew their lists through its menu delegate: a tiny list over the field
  with cut-off rows, in Settings and every styled window, and in the
  pop-ups' combo boxes (Compress, Save). The lists open under the field
  again with whole rows (a styled delegate, the rows' look in the sheet);
  window tests open one in Settings and one in Compress.

## D-067 — 0.11.0~dev.1 tested; the phone freeze fixed; Panero Text (2026-12-22, owner)

The owner's answers on `dev/pages/p30-dev1.json` (db doc `tests/p30-dev1`)
and the messages after it ("This will be probably the last phase for now,
just fixes after it. we leave qt6 for later"; "implement with the next
step the phase 31 too and that is the last from the list. Also create me
a short list with what is still open for future to implement").

- **Accepted:** every picture except A1; X1–X5 and X7 work; X8 not tried.
- **A1, Extract Here** ("should place the extracted stuff in a folder
  named like the archive itself"): Extract Here makes a folder named like
  the archive (`photos.zip` → `photos/`), also from Quick View; an archive
  whose only entry is a folder of that name is not doubled
  (`z.zip` with `z/…` gives `z/…`); a name that is taken gets " (2)";
  two archives named alike in one go get "a" and "a (2)".
- **X6 and the note "send by email is not working. When click it nothing
  opens":** on the owner's Zorin the desktop's mail program is Evolution,
  which ends at once there (an EGL error), and `xdg-email` cannot attach
  files for Thunderbird as a Flatpak. Panero now starts the mail program
  itself from its desktop entry (`PaneroSendMailCommand`: Thunderbird's
  `-compose` with `attachment=`, Evolution's and KMail's `mailto:` with
  `attach=`; a Flatpak through the document portal), watches it for a
  few seconds, and when it ends with an error or a crash says so in a
  pop-up that offers the other installed mail programs (Thunderbird
  first) with "Use it from now on"; with no program that can attach (a
  web mail as the default), the pop-up offers the installed ones or "Show
  the Files".
- **X9, Panero's dialog in Firefox** ("it is not opening … Maybe a
  restart is needed"): it was: the desktop portal reads its settings only
  when it starts. Turning the switch on or off now asks "Restart the
  Portal Now" (the user's `xdg-desktop-portal.service`, through systemd's
  D-Bus; programs that are open keep working) or "At the Next Sign-In".
  The owner page has the short test asked for (where to click to see
  Panero's dialog).
- **Find's Name column** ("I cannot make the name column larger and I
  cannot read the full file name"): the panel's columns always filled the
  panel exactly, so the Name column could not grow past it. Dragging its
  edge now widens it past the panel (a horizontal scroll bar appears);
  every panel, not only the results.
- **Q1–Q5, Q7, Q9 = a** (as built). **Q6 = a:** Set Up Later on the
  first step gives "Two panels" (a click selects, the right button opens
  the menu). **Q8 = a:** the places in Panero's dialog are the sidebar's
  pinned folders (`PaneroPinnedFolders`, one list for both).
- **N1 = b:** another round, and Phase 31 with it (the owner's message):
  one test build **0.12.0~dev.1** (a new tool is a new minor version, as
  in each phase; agent decision).
- **The phone freeze** (LOG 2026-12-22): KIO's `file:` jobs run in worker
  processes again (`KIO_ENABLE_WORKER_THREADS=0`, unless the variable is
  set), so cancelling a slow listing never waits on the window's thread;
  the sidebar's folder tree stops at a phone's top folder (and never lists
  `virt:` or `krarc:`); handing over to the running Panero waits at most
  3 s (a probe, then the call) and otherwise opens in a process of its
  own. **Copies through GIO (item 3): not built (agent decision,
  measured on the owner's phone, 10 photos):** the FUSE copy took 2.3 s,
  `gio copy` 1.3 s, KIO in a worker process 3.0 s; with the worker
  processes the window never waits, so the gain is too small for a second
  copy engine. In `dev/IMPROVEMENTS.md`.
- **Panero Text (Phase 31):** built with the recommended answers of
  `p31-text-options` (never answered; the owner asked for the phase to be
  built): tabs (X1, at the top as every tool, Q9), the Markdown preview
  beside the text (X2), F3 and F4 on a text file open it ready to edit
  (X3), the first save puts the version from before into the Trash and
  Panero's Undo brings it back (X4), the recovery file in
  `~/.local/share/panero/text-recovery` (X5), the administrator's files
  read only with "Edit as Administrator…" (X6), Kate's other features
  under View › More and the right-click menu (X7). Agent decisions,
  against the proposal's text:
  - **Saving** uses KTextEditor's own safe save (Qt's `QSaveFile`: a new
    file beside it, renamed over the old one; the file's permissions
    kept; a link's target written, the link stays; the administrator's
    files through KTextEditor's polkit helper) instead of
    `PaneroSafeWriter`: it already writes the way §1.2 asks, and the
    helper path only exists there.
  - **A link** opens the file it points to (the tab shows that file).
  - **The editor's settings** are under View › More › Editor Settings…
    (KTextEditor's own pages), not in Panero's Settings: no tool has a
    page in Panero's Settings, and the program links no KTextEditor.
    What View shows (word wrap, line numbers, spaces and tabs, code
    folding, the mini map, the text size) is kept for every file and
    window; the mini map is off until turned on.
  - **A binary file** (`panero --tool text`, the chooser) gets a message
    with "Open as Text Anyway"; from the file manager F3 on it still
    opens Krusader's viewer with its hex view, as before.
  - **Panero Text becomes the default program for text files once** (its
    own "Text Made Default" key, as Photos in D-064 P1), for 33 text
    types (plain text, Markdown, logs, CSV, source code, JSON, XML, YAML,
    shell scripts …; not HTML, SVG or desktop entries). The switch is in
    Settings › Desktop Integration; turning it off gives the types back.
  - **A failed save** is shown by KTextEditor's own message box (it
    cannot be replaced from outside), the success notice only after the
    file is written.

  - **An editor program the user set** (Settings › General › Editor,
    anything but "internal editor") keeps F4 and Shift+F4; Panero Text
    takes them only with Panero's own editor, the default. F3 and Open in
    Text always open Panero Text.
- **Found in the last check before the test build (2026-12-22):**
  - A SIGTERM (the session's end) while a video played in Quick View
    sometimes crashed Panero after it had saved ("corrupted double-linked
    list"): windows still open at a quit are never deleted, so libmpv's
    threads went on drawing while the program was torn down. libmpv now
    ends when the program quits (`PaneroMpv::end` on `aboutToQuit`, the
    surfaces free their render contexts first).
  - On GNOME (Wayland) Panero read the pointer theme with GSettings,
    which starts a thread that reads the environment, and then set
    environment variables: Panero PDF crashed at its start once in the
    Wayland test. The pointer theme is now read in a short-lived child
    process, so Panero stays one thread until Qt starts.
  - Extract Here: a failed or cancelled extraction removes the empty
    folder it made.

## D-068 — Phases 25–31 merged into `main`; a full review next (2026-12-22, owner)

The owner, while 0.12.0~dev.1 was being finished: "before you finish, do
another check and see if all the features were correctly implemented …
After this step we want to make a full review by another agent, leave me
a prompt for it, and also merge into the main."

- **Merged:** `feature/p30-work` (Phases 25A–31 with every test round's
  fixes, test build 0.12.0~dev.1) into `main` with a merge commit, after
  the last check (D-067) and the window suite. Supersedes M1 b of D-063
  (`main` changes only with a release): `main` now carries a test build;
  the next public release is made from it after the review and the
  owner's test. Nothing is pushed or published by the merge (D-038:
  releases and tags stay local until the owner asks).
- **The review:** a fresh session with another agent reviews what came
  into `main` since 0.4.0 (`v0.4.0..main`); the prompt is in `dev/PLAN.md`
  (Priorities). Its findings go into a review file and its fixes onto a
  branch of their own, as with the earlier reviews.
- The advance branches (`feature/p25a-base` … `feature/p30-files`,
  `mockup/*`) stay as they are, never merged on their own
  (`dev/ADVANCE-WORK.md`).

## D-069 — 0.12.0~dev.1 tested; one viewer and editor; the dialog like Panero (2026-12-22, owner)

The answers to `p31-dev1` (db doc `tests/p31-dev1`): everything accepted
or working except F1 (rejected), X2 and X4 (problems, no note). Q1 a, Q2
a, Q3 a, N1 b (another round). Two messages followed in the chat. The
branch is `feature/fixes-0.12-dev2` from `main`.

- **One viewer and editor** (the owner: "replace the old krusader
  viewer/editor with panero text"): F3 and F4, View and Edit in Find,
  Locate, Synchronize Folders, the preview pop-up and user actions all go
  through `PaneroFileOpener`: pictures to Panero Photos, PDFs to Panero
  PDF, videos and music to Panero Player, everything else to Panero Text.
  Krusader's viewer and editor windows (`app/KViewer/`), the Lister and
  the old per-panel sidebar are removed (about 4,700 lines).
  - Any other file shows as **bytes** (offset, 16 bytes, characters);
    a text over 50 MB shows as lines, read only, a part at a time, so a
    file of any size opens at once.
  - Files on servers and phones open from a working copy in Panero's own
    folder (only the user can read it) that is sent back after each save;
    a failed send keeps the copy and says so.
  - F4 on a picture opens Photos at Edit. An editor program the user set
    keeps F4 and Shift+F4, as before.
- **A photo opened from another program** and "Show in Panero" from it
  (the owner: "open a new tab on the left panel … Or would it be better
  to have a second session of panero?"): a **new tab in the left panel**,
  in the running Panero; the open tabs stay. A second session was not
  built: two Paneros would write the same settings and tabs, each with
  its own Undo and Activity. (Starting Panero twice by hand still works.
  Found while answering this: the second one took a connected cloud drive
  away from the first, perhaps with files on their way; now it uses the
  first one's connection.)
- **F1, the Name column** (rejected: "make the name possible to resize.
  It should not be overly dimensioned as you did"): the normal view is
  the start again; the column can be dragged wider, never past what its
  longest name needs.
- **X4:** on Wayland a second file opened into a window that was already
  open stayed behind the other windows, so F3/F4 seemed to do nothing.
  The window now comes to the front with the activation token of the key
  or click (`PaneroWindowFront`), in every tool and for Panero itself.
- **X2:** the page's command could not work (`gdbus call` leaves at once,
  and the portal closes a dialog whose program is gone). The next page
  uses a real program.
- **VS Code's frozen Save** ("it opens a second vscode windows but it is
  fully frozen"): not Panero. VS Code draws GTK's own dialog; GTK plays
  the desktop's sound for it, and the sound server hung in the kernel,
  waiting for the laptop's sound chip. Panero changes nothing here; the
  owner got the ways out (a restart, event sounds off, VS Code's own
  dialog with `files.simpleDialog.enable`).
- **The Open and Save dialog like Panero itself** (the owner: "Add the
  folder tree also, and the cloud too, It should look similar in the end
  with panero itself. Also how the path is added"): the sidebar's
  sections Pinned, Recent, Cloud, Devices and Folders (the tree), the
  panels' path bar, the panels' columns, New Folder, hidden files, and
  the extra choices the other program offers. Cancel and the main button
  are at the bottom when the dialog is a window of its own (the window's
  title says what it is for); inside a tool the header keeps them.
  - A cloud drive is connected by the running Panero (its D-Bus service),
    never by the dialog; when Panero is not running, a click on the drive
    starts it minimised. Only drives are offered, not servers: other
    programs can only read real folders.
  - On Wayland the dialog is tied to the program's window (xdg-foreign
    through KWayland): it stays above it, takes the keyboard and closes
    with the program. KWayland is an **optional** build dependency
    (`libkf5wayland-dev`); without it the dialog is a window of its own.
    A program under XWayland gets the dialog under XWayland too.
- **Which programs show Panero's dialog** is the program's choice (the
  portal), checked in private Wayland sessions: Flatpak programs, Firefox
  and Chromium, GTK 4 programs with the current file dialog. VS Code (its
  Electron asks for version 4 of the portal, Zorin 18 has 3),
  LibreOffice, and some GNOME programs (Image Viewer, Text Editor) draw
  their own dialog and keep it. **Panero does not force them**
  (`GTK_USE_PORTAL` and the like for the whole session): it would gain
  two or three programs and can break others, GNOME's own portal first.
- **"Fully remove the files from the os"** (the owner, as an idea): with
  Files hidden from the whole session (`gui-without-files-test.sh`)
  Panero opens folders, "Show in folder" (closed, closing and running),
  Properties, the Trash, the computer and the network. Zorin itself still
  needs Files or Nemo for the icons on the desktop
  (`zorin-desktop-icons`), so removing the package installs Nemo; hiding
  or ignoring Files is the better way, and Panero does not do it.
- **The desktop's own addresses** (`trash:///`, `network:///`,
  `computer:///`, `recent:///`, phones) open the matching place in
  Panero when another program asks for them.

## D-070 — The full review answered; 0.12.0~dev.2 tested (2026-12-23, owner)

Pages `review-012` (https://claude.ai/artifact/7nX1YnDCBpkATLMFBBs8Yd, db doc
`tests/review-012`) and `p31-dev2`
(https://claude.ai/artifact/AAGeutnebPbsSXggtwAHcf, db doc `tests/p31-dev2`).

**0.12.0~dev.2:** all nine pictures accepted, X1–X5 work. N1 (a): done; the
review it asks for has been made, and the merge into `main` waits for the
fixes. Q1 (a) with a note: the Open and Save dialog gets **thumbnails or
the list, as Panero has them, and the quick preview** if it can be done
there. The option said "later"; the note asks for it, so it goes into dev.3
with the dialog's other fixes (B13).

**The review** (`dev/REVIEW-2026-12-0.12-dev2.md`, column "Decision"): the
owner agreed with every group's rating.

| Build | What | Findings |
|---|---|---|
| 0.12.0~dev.3 | A1–A8, B1–B16 ("now"), Q2, Q3, Q4 and the notes on dev.2 | 78 |
| 0.12.0~dev.4 | C1–C13 ("next") and Q1 | 57 |
| 0.12.0~dev.5 | D1–D5 ("later"); the owner's addition to Q8: "and also a dev 5 with what is chosen as later" | 41 |
| not done | E1 (2-16, 2-17, 3-21, 3-23), the AppImage's repair (9-3) | 5 |

(9-11, the private address in old commits, is Q7.)

- **Q1 (a) One Panero:** the icon brings the open window to the front, "New
  Window" starts a second one when it is wanted. In dev.4. A second main
  window in the same process is not small (the main window is a global in
  about 270 places), so "New Window" is a second process; 4-9 is fixed with
  it.
- **Q2 (a)** Extract asks as Copy does (Keep Both, Replace, Skip) when files
  of the same name are there. In dev.3.
- **Q3 (a)** "3 files moved to the Trash · Undo" each time; a question only
  when the files come from several folders. In dev.3.
- **Q4 (a)** Copy Share Link asks first for Google Drive too. In dev.3.
- **Q5 (a)** The boxes on the last page of the first start stay ticked.
- **Q6 (b)** No AppImage in the next public release, only the .deb (against
  the recommendation; the owner: "the 0.4.0 was probably never used by
  anyone. No issue here."). What 9-3 says is wrong with it stays written
  down for whoever wants to bring it back.
- **Q7 (a)** The owner switches "Keep my email addresses private" on at
  GitHub; the public history is not rewritten.
- **Q8 (a)** Together, in builds: dev.3, dev.4, and dev.5.
- **Q9 (a)** A short second review by a fresh agent, only of the fixed
  places, then the merge and the release. With dev.5 added it comes after
  dev.5 (agent decision; the page said "after dev.4").

**Pushing** (the owner's note: "after you finish push it. We have many
changes that I do not want to lose."): the branch is pushed when the fixes
are finished. Until then not: the findings file describes open security
faults (1-1, 1-10, 1-12, 2-11) and the repository is public. They are fixed
in parts 2 and 3 of dev.3; from then on a push gives nothing away, and the
session that finishes them asks the owner.

**A new idea, to be proposed after these builds, not built yet** (the
owner): one Panero in the system tray, in the right part of Zorin's bar,
with the clouds' activity, like OneDrive's icon in Windows but for every
cloud Panero knows, and a setting whether it starts with the computer. A
first look is in `dev/IMPROVEMENTS.md`, "Ideas".

## D-071 — One test build with all the fixes (2026-12-24, owner)

The owner, after part 1: "Implement all other fixes and I will check the
final version with all the fixes". So there are no builds dev.4 and dev.5:
**0.12.0~dev.3** has everything D-070 put into the three builds, and the
owner tests once. The order stays (parts 2, 3 and 4, then the lists "dev.4"
and "dev.5" as parts 5 and 6), as do one commit per topic and a test for each
fix. Everything else of D-070 stands: what is not done, no push before 1-1,
1-10, 1-12 and 2-11 are fixed, and the owner is asked before it.

## D-072 — Choices made while fixing the review's findings (from 2026-12-24, agent)

Small decisions of the build 0.12.0~dev.3, by module, where a finding left the
way open or the code showed something else. The owner can change any of them.

**Panero Text** (3-1, 3-3, 3-4, 3-13, 3-15, 7-4, 7-7, 7-12, 7-14, 7-16)
- D-067 says that KTextEditor saves safely. It does not: with KF5 5.115 it
  opens the file, empties it and writes. Panero writes texts itself now
  (`PaneroTextWriter`): beside the file, flushed, then in its place. A file
  with another owner or a second name, or in a folder that takes no new files,
  is written in place, and its old content comes back when that fails.
- Only what was typed changes. "Remove trailing spaces" and "New line at the
  end" of the editor are off unless the user switches them on. The editor's
  modelines and `.editorconfig` files for these two are not followed.
- Several kinds of line ends in one file cannot be kept (the editor has one for
  the whole file): the window says so when the file opens.
- After its own save Panero calls three private slots of KTextEditor by name,
  so its recovery file and Undo go on correctly. `gui-text-save-test.sh crash`
  says when a later version no longer has them.
- A file that nobody typed in is read again by itself when another program
  changes it; else the user chooses. New: Save a Copy… (Ctrl+Shift+S).
- The Markdown preview is made on a worker and apart from the view, which is
  about thirty times as fast; pictures are decoded on a worker and kept.
- The working copy of a file on a server has a folder named after its address,
  with a lock while it is open.

**Archives** (1-1 to 1-4, 1-10 to 1-12, 1-14, 1-16)
- An archive is unpacked into a hidden folder in the destination
  (`.panero-extract-…`); what is not there yet is renamed into place, the rest
  goes the way of every other move, with its question (the owner, D-070 Q2). A
  folder onto a folder of the same name is merged. On a slow drive the hidden
  folder is in the temporary folder.
- Compress has a new choice for an archive that is there: Add to It or Replace.
  Without a choice (another way into `pack()`) the new archive gets a free name.
- When a packer leaves files out (it could not read them), the archive stays and
  Panero says that it is not complete; it was an error, and the archive was
  removed, or nothing was said.
- A password never stands on a command line where the program can read it from
  its input: 7z always, a zip through 7z when 7z is there. zip and unzip cannot;
  they are used for a password with other than plain characters (7z refuses it)
  and where 7z is not installed. rar, arj and ace were left as they are: none of
  them is on the development computer, so nothing could be checked.
- The krarc worker (archives opened as folders) follows the same rules, waits as
  long as the packer needs (it gave up after 30 seconds and said "done"), and
  looks at the right archive before it renames.
- The progress window waits while a question is open; it could cover it.

**Copy and undo** (1-5 to 1-8, 1-15, D-070 Q3)
- A folder that is typed in F5 or F6 and not there yet is always the folder the
  items go into, also for one folder: "~/new" is made, and "Pictures" becomes
  "~/new/Pictures". One *file* can still get a new name that way. Undo removes the
  folders that were made, when they are empty.
- Multi-Rename is one step of Undo: all names, or none when one cannot be
  given back.
- One Undo at a time, and one that was refused (Cancel) stays the next step.
- Undoing a copy or a new folder asks in Panero's own pop-up; it was KDE's.
- "3 items moved to the Trash · Undo" stands over the panels above the status
  lines, in the place of the other messages of the window (Copy Share Link, an
  interrupted copy): one message at a time.
- Each Panero writes its number into the list of operations. An operation of a
  Panero that still runs is not "interrupted".
- After a crash a file counts as half copied only when it is shorter than the
  original and ends with the same bytes as the original at that place. It goes to
  the Trash; everything else stays.

**Synchronize Folders** (1-23, 1-24)
- The run is a class of its own now (`SynchronizeRun`); the window only shows it.
- Copies come first, deletions last, and nothing is deleted after Stop. Local
  deletions are one step in the Trash, with the message and Undo of F8. On a
  server they are permanent: the window says so and asks, and a folder that has
  something else in it than the list showed stays.
- Each file that would be replaced or deleted is looked at again first. When its
  size or date is no longer the one of the comparison, it stays. "Confirm
  overwrites" stays off by default: the list has shown what is replaced.
- The window stays open when something was left out, with Compare Again.
- Names that end with a space were cut off, so another file could be overwritten
  ("notes.txt " wrote over "notes.txt"); found while testing.

**Cloud drives** (2-1 to 2-9, 2-11, 2-12, 2-14, 2-19, D-070 Q4)
- The folder in which drives appear is read-only while nothing is mounted in it,
  so no program can put files where a drive was. When a drive goes, every tab in
  it goes to the home folder. Files that an earlier version left there stop the
  connection, with a button that opens the folder.
- What rclone's bisync says is read in one place (`PaneroBisync::parse()`). Three
  results wait for the user: a repair, more than half deleted on one side, the
  folder gone in the cloud. Until then nothing is synchronized or deleted.
- A repair keeps the newer version of each file and puts the other one in
  `.panero-backup` in the cloud or in the Trash here.
- Changed on both sides: the newer one keeps its name, the other one gets
  `.conflict1` (both were renamed before).
- A server without file times is compared by checksums. Without both a folder
  cannot be kept in sync, and Panero says so: comparing sizes alone overlooks a
  change of the same length.
- Panero deletes a local copy itself only when it knows that the cloud has it (the
  last good run is newer than the file's last change); everything else goes to
  the Trash.
- Quit, Disconnect and Sign Out ask when files still wait for their upload (Wait
  is the default). After "Anyway" the next start connects the drive by itself,
  without a message, until the files are there.
- Sign out: when changes cannot be uploaded, "Keep Them" is the default.
- Free Up Space leaves out what a program has open. rclone holds a file for five
  seconds after it was read, so Panero looks at the programs and waits a little.
- A sign-in that is typed in the server's address is taken out of it and put in
  the fields; it stood in rclone's command line and in the settings.
- Copy Share Link asks first for Google Drive too, so it has "…" there.

**The desktop** (4-1, 4-2, 4-9, 1-9, D-070 Q1)
- One Panero is not a setting: "Single instance mode" in the settings is gone.
  A start opens a window of its own only with `--new-window` or `--profile`, from
  another home folder, or when the open window does not answer within 3 seconds.
- Main windows have a bus name of their own (`…panero.Window`), so a tool that was
  opened first no longer gets the folders. Krusader's D-Bus objects
  `/Instances/…` (open a tab from a script) are gone: nothing used them.
- New Window has no key: Ctrl+N is Connect to Server, and Ctrl+Shift+N is New
  Folder in Files. It can be given one in Configure Shortcuts.
- Files for the document portal go in groups of 16. A drag of more than 5,000 files
  is offered as plain paths only.
- Without a free file watcher the panels are read again when an operation ends.
  Changes that other programs make to the size of a file are still not seen then
  (Ctrl+R); a file watcher costs one of 128 per user, and Panero cannot get more.
- KDirWatch compares whole seconds and drops the second of two changes in one
  second. A panel compares the folder's exact time itself, when Panero's own
  work ends and once more a second later.

**How every window starts and ends** (3-8, 3-14, 3-24, 4-4, 7-6)
- One place prepares the main windows, one connects a new one, one runs the tools
  (`app/main.cpp`), however Panero was started.
- Unsaved work (an edit in Photos, changed pages, a filled form) is kept beside
  Panero's data a moment after each change, readable by the user only and without
  password fields. It is offered when the same file is opened again.
- On Wayland the desktop is asked to name the unsaved work before it ends the
  session; on X11 Panero asks itself (Cancel Log Out, Log Out).
- Quit counts what the tools write (Combine, Trim, Paste Edit …) as work that runs.
  A tool that is asked to close while it writes a file finishes it first.
- The display stays on while a film plays, not for music and not while it is
  paused.

**New files and replaced ones** (3-6, 3-7, 3-9 to 3-12, 3-20, 5-8, 5-11)
- What the tools make is written beside its place under a hidden name, checked,
  and put there in one step (`PaneroNewFiles`); what it replaces goes to the
  Trash, and Undo brings it back.
- A file whose permissions forbid changes is never replaced in place, although the
  folder would allow it.
- Before an open photo, PDF or text is saved it is compared with the version that
  was read. When another program changed it, Panero asks.
- A link stays a link: the file it leads to is written.

**Photos** (5-2 to 5-19)
- Without the location a copy also has no place names, and no copy keeps the
  stored small picture of the original.
- Blur and Pixelate grow with the size of the picture, so large letters cannot be
  read under them either.
- An edited PNG has 8 bits a colour unless the photo has 16.
- An animation too large for memory is shown as a picture and says so. Playing it
  from the disk is in `dev/IMPROVEMENTS.md`, as is a watch on the open folder.
- Similar Photos keeps the photo with the most pixels; a smaller one is only
  preferred above 80 % of them.
- In a slideshow the time of a photo starts when it is on the screen; after 30
  seconds without it the show goes on. A video the show starts on plays.
- A rating is one Undo step, as a rotation is.
- Slideshow, Home and End follow the order that is shown.

**PDF** (6-1 to 6-16)
- Notes get an appearance of their own (`PaneroPdfAppearance`) in an incremental
  update, so other programs print them. The letters are shapes.
- Boxes of one name are one field, also when they were made separately.
- A digitally signed PDF is not changed without a question; Enter saves a copy.
- Extract and Split start from an empty PDF: no bookmarks and no attached files of
  the document they come from, and the pop-up says so. Combine keeps those of the
  first PDF.
- Which printers there are is asked each time Print opens.

**Printing** (6-3, 6-4)
- Photos and PDF write the sheets to a PDF and hand it over with `lp`. Qt's own
  printing never says that the printer refused, and "Sent to" was wrong then.

**Panero Player** (7-5, 7-8 to 7-11, 7-15, 7-17)
- A film that cannot be played is named, and the next one plays.
- Nothing of a film on a cloud drive is read in advance.
- Trim keeps place, camera, chapters and (in MKV files) fonts. What a container
  cannot hold is named in the message.
- Only the end of the film ends a clip; a read error is an error.

**Find, Recent, exports** (8-6, 8-11, 8-12, 8-16, 8-17)
- The desktop's index only gives the first hits. Every other document is read, PDF
  and office files last: the index has no numbers, no parts of words and not every
  folder.
- Hide Recent empties Panero's list and stops it; it was only out of sight.
- Export Settings leaves out what the user did (recent folders and files, servers,
  searches, tabs), unless it is asked for, and only the user may read the file.
- Import numbers the files it keeps (`.before-import-2`), and Import Krusader
  Settings leaves all groups that only Panero has.
- Names that are not UTF-8 are a limit of Qt: it cannot find such files. Copy, Move
  and Delete name them and go on with the others; the Open and Save dialog says how
  many it cannot show.

**Drives and servers** (8-9, 8-14, 8-15, 2-13, 2-15, 2-18)
- All places that mount a drive use one helper (`PaneroVolumes`). Drives with a
  password (LUKS) are opened by Panero through UDisks; Solid leaves the question to
  a part of Plasma.
- There are two kinds of slow folders. `PaneroSlowPaths::isSlowPath()` is a cloud
  drive: nothing is read in advance. `mayWait()` is also a folder the computer
  mounted from a server: it is read on a worker, but gets previews as before.
- `.Trash-<uid>` at the top of a cloud drive is made by KDE. Panero removes the
  empty folder 30 seconds after the last file went.

**Archive passwords** (10-9)
- The program that reads archives asks Panero over the session bus. A protected
  archive opens without a question; the first file that is read asks, once.
- Passwords are in memory only, for five minutes or until Panero closes. KDE's
  wallet is no longer used: passwords that Krusader stored there are not read.

**Large folders** (8-10)
- While another program adds files, a panel reads its folder again after nine times
  the time the last reading took. With more than 2,000 files, previews are made for
  what is shown and a page around it.

**Look and words** (8-18, 10-1 to 10-18)
- The accent is `#2a7bae` (white on it: 4.6 to 1). Quiet texts have a contrast of
  4.5 at least. `paneroappearancetest` checks the pairs.
- Panero's own style (`PaneroStyle`) is used whatever the desktop's is, and every
  command has a symbol of Panero's line set (`icon-check.py`).
- Narrow windows: titles give room first, then buttons lose their names, then
  commands go into a "…" menu. Save and Cancel always stay (`PaneroBar`).
- Windows with many fields scroll them and never open larger than the screen
  (`PaneroFit`). The smallest screen Panero is tested on is 1024x600.
- Enter presses the button that has the focus. Without one it is the filled button.
- Questions at closing: Cancel, Don't Save, Save, in that order everywhere.
- A window's title is the file's name, without the name of the tool.
- "Mark", not "select"; "Info" for the command of the key I; places have names
  (Trash, Search Results), no addresses. `text-check.py` checks what a program can.
- Ctrl++ marks by pattern on every keyboard. On a US keyboard it is the same key as
  Ctrl+Shift+= (this folder into the other panel, D-024): marking wins there, and
  Alt+Shift+O does the other.
- Panels have no automatic underlined letters: Alt and a letter belongs to menus.
- Who stops something gets no message that it was stopped.
- The sample user actions have no keys, and those that ran as root are gone.

**Building and testing** (9-1 to 9-13)
- Qt 5.15 and KDE Frameworks 5.115 are the oldest versions; the branches for older
  ones are gone.
- The texts of the licences of rclone's 237 modules are in the package, and
  fetching rclone stops when a module has none.
- Krusader's own papers are in `doc/krusader`, unchanged.
- `sanitizer-suite.sh` runs in CI every week and after a merge into `main`.
  `release.yml` makes an AppImage only when it is asked to (D-070 Q6).
- Programs whose text Panero reads are asked to answer in English
  (`paneroenglish.h`), whatever the desktop's language is.

## D-073 — The version numbers: 0.5.0 is next (2026-12-25, owner)

The owner: the numbers went from 0.1.0 to 0.12.0 although 0.4.0 is the last public
release, and should not grow "so crazy". 0.5 to 0.12 were only test builds; the jump
came from a new middle number for each phase.

- **The next public release is 0.5.0**, with everything since 0.4.0. Its test builds
  are `0.5.0~rc.N`, because `0.5.0~dev.1` to `dev.5` exist (Print Photos).
- **After it the last number grows** with each release, also with new functions:
  0.5.1, 0.5.2, … The middle number grows only when the owner says so (a big step, for
  example Qt 6). 1.0.0 is the first official release.
- **A test build has the number of the next release**, and only its own counter grows
  (`0.5.1~dev.1`, `~dev.2`, …), however many there are.
- **Tags:** the 17 tags `v0.5.0-dev.1` … `v0.12.0-dev.3`, which are not on GitHub, go
  there as `test/0.5.0-dev.1` … `test/0.12.0-dev.3` (if the owner wants them there,
  question G3), so that no version above 0.5.0 stands beside the release.
  `dev/HISTORY.md` says which test build had what.
- **Linux and Windows have the same number.** A Windows build that needs changes in
  the code comes with the next last number, for both.

To do with the first 0.5.0 build, nothing is changed yet: `CMakeLists.txt`, the
metainfo, one section 0.5.0 in place of the test builds' in `app/panero-whatsnew.md`
and one entry in `debian/changelog` (Debian wants growing numbers there), and
`dev/release-notes/v0.12.0.md` becomes `v0.5.0.md`. Tests that name a version are
checked. On the owner's computer apt asks once, because 0.5.0 is lower than
0.12.0~dev.3, and What's New does not open by itself that one time
(`shouldShowAfterStart`). The settings stay.

## D-074 — 0.12.0~dev.3 tested; the way to 0.5.0 and Windows (2026-12-25, owner)

The page `p31-dev3`, submitted for good on 2026-12-25: all twelve pictures
accepted, X3, X7 and X8 work, X5 and X6 were not tried. What the owner wrote:

- **X1, New Window** "is not opening a second one". It did open: exactly over the
  first, with its size and folders, because their desktop centres new windows. A
  second window is now a little smaller, so the one behind is seen around it. That
  size is not kept as the usual one.
- **X2, Open and Save:** no accent line around the files, the thumbnails in the same
  rounded card, Details and Thumbnails as one control as in the main window (any
  click switches), and no button moves when the view changes: Sort shows in both.
- **X4, the message after F8:** an × closes it. All the short messages have it,
  except those of work that still runs.
- **The toolbar:** Activity is left of Cloud. The percentage and the time stand on
  its left while files are copied, and no button moves. A window without room for
  them keeps the round button. A toolbar the user changed gets only the new order.
- **N1 (a)** the short second review, then the merge. **G1 (a)** the history stays,
  the old branches go (`dev/HISTORY.md`, tags `archive/…`). **G2 (c)** cleaned up on
  this computer only; nothing on GitHub is changed, its old branches neither.
  **G3 (b)** the tags of the test builds stay on this computer, so the names
  `test/…` of D-073 are not needed.
- **The order of the work** (the owner): the next build; the owner checks it and
  gives the OK; then the merge, the push and the release 0.5.0; then Windows. For
  Windows a page with a decision for each part that is affected, each with a
  recommendation; the owner decides.

## D-075 — 0.5.0~rc.1 tested (2026-12-25, owner)

The page `v050-rc1`: all six pictures accepted; T2, T3 and T7 work; T5 and T6 were
not tried. **R1 (c)** "Not yet: another build first", so nothing went to GitHub.
**R2 (a)** the old branches on GitHub are deleted after the push, and the seven
archive tags pushed. **R3 (a)** the issues 17 and 27 are closed after the release.
**R4 (a)** the old stash is deleted (done). The owner answers the page for Windows
later. The notes:

- **T1, New Window** "is still not opening another session". What D-074 says about it
  was wrong, or not the whole of it: the journal has the command line of each start,
  and the owner's desktop ran `panero -qwindowtitle Panero`, not
  `panero --new-window`. GNOME reads a program's menu file once; when an update adds
  an action (New Window, on 2026-12-24) and changes neither the name nor the command,
  GNOME goes on with what it read until the next log-in. It then has a "New Window" of
  its own, which starts the program again, and Panero answered by showing the window
  that was open. Everybody who updates from 0.4.0 would have met this.
  - **Now:** Panero started again with nothing to show opens a second window. A folder
    or a file from another program still goes to the window that is open. A click on
    the icon in the taskbar is not a start: the desktop brings the window to the
    front itself.
  - This is what file managers do, and it does not depend on the desktop. It is
    also a change of D-070 Q1 for one case: `panero` in a terminal, and Panero's
    entry in a menu, used to bring the open window to the front.
  - Not a second window: a double click on the icon (within a second of the first
    window), and a window that nobody sees (in the tray, started for a cloud drive).
- **T1, the photo:** after a double click on a photo, Panero comes to the front, also
  when another program opened the photo or was used in between. The photo's window
  closed first, so the desktop had given the focus away before Panero asked for it;
  now it closes when Panero has it. Esc does the same for a photo opened from a panel.
- **T4:** after Undo or Ctrl+Z the same short message says what happened: "2 items
  restored from the Trash", "Undone: Move". Only when it worked; an undo that fails
  shows its error alone.

## D-076 — 0.5.0~rc.2 accepted; 0.5.0 pushed, not released (2026-12-25, owner)

The page `v050-rc2`: all three pictures accepted, T1 to T3 work. **N1 (a)** Panero chosen
again in the menu opens a second window. **R1 (a)** "OK: merge, push and release 0.5.0".
Then, in the chat, the owner changed the last part: "the 0.5.0 is done. we can skip
releasing it. you can finish and push the 0.5.0, and after that work on the windows
version. When the windows works, we release together the linux and windows."

- **0.5.0** is the program of rc.2 with its version number: merged into `main`, tagged
  `v0.5.0`, pushed. No release on GitHub. The owner uses its package.
- **The next public release is 0.5.1, for Linux and Windows on the same day.** Its notes
  say what is new since 0.4.0, because 0.5.0 had no release.
- A serious fault in the meantime (files lost, a crash) is no reason to wait: then Linux
  gets the next number at once, if the owner says so.
- After the push: the old branches on GitHub are deleted and the archive tags pushed
  (R2 of `v050-rc1`). The issues 17 and 27 wait for the release (R3: "after the
  release").

## D-077 — Panero for Windows: what the first version has (2026-12-25, owner)

The page `win-decisions` (its options and reasons: `dev/pages/win-decisions.json`).
Against the recommendation: W6, W12 and W13.

- **W1 (a) Everything**, the file manager and all four tools. **W2 (a)** Panero's look with
  Windows' icons for files, folders and drives, and Windows' title bar. **W3 (a)** Windows
  11, tested there; Windows 10 as far as it goes.
- **W4 (a) Clouds** are the folders of the programs the user has (OneDrive, Google Drive,
  Dropbox …), as D-020 says: Panero signs in nowhere. **W5 (a)** no Cloud button on the
  toolbar.
- **W6 (b) Phones now**, not later. The owner: "I will leave another smartphone connected
  and tested once in vm by me."
- **W7 (a)** shared folders only, no SFTP for now.
- **W8 (a)** Photos and PDF print with Panero's page; the printer's own settings are behind
  a button.
- **W9 (a)** F3 and F4 open Panero Text. **W10 (a)** Panero offers its tools under Open
  with, the user chooses; a button opens Windows' settings. **W11 (a)** "Open in Panero" in
  Explorer's menu for folders and drives, a tick in the installer.
- **W12 (b) Windows' own question** (Do you want to allow…) for files that only an
  administrator may change. It needs a small program with administrator rights; it does
  as little as possible and is reviewed on its own.
- **W13 (b) Only the installer**, no ZIP to run without installing. (CI may still make the
  folder it tests.)
- **W14 (a)** the first release without a signature, then SignPath is asked. **W15 (a)**
  people download a newer version themselves.
- **W16 (a) Tests** in the owner's virtual machine and on GitHub's Windows computers. The
  owner sets the access up once more.
- **W17 (a)** one test build with everything, `0.5.1~dev.1`, then 0.5.1 for both.

## D-078 — Choices made while building Panero for Windows (from 2026-12-25, agent)

What D-077 left open. The owner can change each of them.

- **Files of an administrator (W12): no program of Panero's gets the rights.** The answer
  spoke of "a small program with administrator rights, reviewed on its own". Windows has
  one already: its file operation (`IFileOperation`, which Explorer uses) asks "Do you want
  to allow…" and does the one step itself. Panero names the files and never has the rights,
  so there is nothing of Panero's to attack or to review, and the question names Windows
  itself instead of an unknown publisher. The code is `app/windows/paneroadminfiles.*`.
  - It is used for copying, moving, renaming, a new folder or text file, the Recycle Bin
    and deleting in the panels, for Undo of these, and in Panero Text for "Edit as
    Administrator…". Other places (Multi-Rename, Synchronize Folders, Photos, unpacking an
    archive there) say that the folder may not be changed.
  - Panero asks for it only when the user's own rights are not enough. That is looked at
    before the operation, for 0.3 s at most, and never on a network drive, where an
    administrator of this computer has no say.
  - Undo is offered only where it cannot take anything that was there before.
- **What may be changed is asked of Windows** (`PaneroAccess`): Qt knows only the read-only
  mark there, and "C:\Program Files" counted as writable.
- **Phones (W6)** are a KIO worker of Panero's own, `mtp:/Phone/Storage/…`, over Windows
  Portable Devices, with the same address as on Linux. A file that is replaced on the
  phone is renamed first and deleted when the new one is there.
- **One small program per tool** (`panero-photos.exe` …): Windows names a program under
  "Open with", in its settings and on the taskbar after its file. Each only starts
  `panero.exe --tool …`.
- **One Panero** (Linux: D-Bus) is a named pipe that only the same user can open.
- **Printing:** Panero draws the pages itself through GDI at the printer's resolution (at
  most 600 dpi for PDF), and "Printer Settings…" opens the printer's own window. No PDF
  goes to the printer, since Windows' printers do not take one.
- **All archives go through the 7-Zip in Panero's folder, the tar family too.** Windows has
  a `tar.exe`, and the previews used it. A test on GitHub's Windows showed that it leaves
  out a file which another program holds and still says that all went well, and that it takes
  a file named "@list" for an archive. An older Windows 10 has one without bzip2 and xz.
- **A function that cannot work on Windows is not shown there** (Locate, the terminal inside
  the window, Mount Manager, SFTP and WebDAV servers, "Run as different user"). What Linux
  leaves to small programs Panero does itself: thumbnails and checksums. Compare by Content
  still needs a program; Panero finds WinMerge and KDiff3 and says where to get one.
- **Commands** (command line, user actions) are those of the Command Prompt, not of
  PowerShell: it starts at once, and it is what KDE's quoting of names is made for.
- **The password of an archive** goes from Panero to its archive program over a named pipe
  only the same user can open (Linux: D-Bus), never on a command line.
- **An installed Panero changes no default.** Windows allows that only to the user; the
  installer offers the tools and the settings page opens Windows' own page.
