# Work built in advance (2026-12-11 to 2026-12-13, continued from 2026-12-16)

Updated: 2026-12-17, after the owner pages for the advance phases
(Phase 30 built in advance before them: Send by E-mail, the Archive row,
Copy Share Link, Recent and the pinned defaults, Duplicates, the
metadata columns, What takes space, Find, the first-start assistant,
other programs' Open and Save dialogs). Copies of this file are on
several branches; when they differ, the one with the latest "Updated"
date is current (on the same day: the one that names the most work).

The owner asked on 2026-12-11: "continue to implement in advance from the
following phases one after another … stop just if you have a blocker", so
that the phases are already done, or nearly, when the owner tests them. This
file is the map of that work, the same on every branch that has it, so an
agent can continue it or take it phase by phase into the branch being
tested. The details are in each branch's `dev/PLAN.md` (its phase sections)
and `dev/LOG.md`.

**Owner's rule (2026-12-16): nothing is merged.** Work built in advance
stays on its own branches. When the owner has time, they approve or fix
Phase 25A; then an agent integrates the next phase's branch, makes its
test build, and so on, phase by phase, with all the later steps. Double
work in the integration is accepted.

**Stopped on 2026-12-13 at a safe point**, continued on 2026-12-16 after
the owner installed `libmpv-dev`, `libjack-jackd2-dev` (keeps the JACK2
library QEMU uses), `libavformat-dev`, `libkf5filemetadata-dev` and
`qpdf` (11.9, so `build/sdk-qpdf` is no longer needed on this machine).

## The branches

Stacked: each branch was made from the one above and contains all of it
(checked on 2026-12-13 with `git merge-base --is-ancestor`), except
`feature/p27-player`, which was made from `feature/p26-pdf` on
2026-12-16 and sits beside `feature/p28-photos`, and `feature/p29-trim`,
made from `feature/p27-player`.

| Branch | Tip | Contents | Owner's test build |
|---|---|---|---|
| `feature/p25a-base` | see `git log` | Phase 25A and the dev.3 fix round (D-060) | `0.6.0~dev.3`, local tag `v0.6.0-dev.3`, owner page `build/owner-pages/p25a-dev3.html`: **waiting for the owner's test** |
| `feature/p25b-toolkit` | `56ee185f6` | Phase 25B: the tool kit (`app/ToolKit/`), Photos on it ("Panero Photos"), the K-1–K-7 polish as a design build, the file type's actions (FM-1) | `0.6.0~dev.N`; owner page `build/owner-pages/p25b-design.html` (K-1–K-7, D1, T1) not yet seen |
| `feature/p26-pdf` | `17d46cc19` + the page spec `0239bd141` | Phase 26: Panero PDF (reading, search, copy text, printing, Pages mode with qpdf, Combine, Extract, Split, Create PDF from photos, photos as pages), the kit's file chooser and Save popup, Panero Photos and PDF as default programs (F2), Quick View's PDF pages on Panero PDF's engine | `0.7.0~dev.N` |
| `feature/p27-player` | `0248fa3b9` + records | Phase 27 complete, **made from `feature/p26-pdf`** (not from the photo branch): Panero Player on libmpv (`app/Player/`), music with covers and gapless, Quick View on the Player's engine (Qt Multimedia gone), F3 and "Open in Player", the Player's default-program switch, videos in Photos (PH-1) | `0.8.0~dev.N` |
| `feature/p29-trim` | `6dd79742a` + records | Phase 29's Trim (MED-3), **made from `feature/p27-player`**: Trim as the Player's mode (timeline with frames and handles, snapping to key frames, Play Selection, Save Clip…), the cut in the helper program `panero-trim` (libavformat stream copy), "Trim…" in a video's file menu (the menu's new Video and Audio sections) and Quick View's footer | `0.10.0~dev.N` (Phase 29, with the photo branch's part) |
| `feature/p30-files` | see `git log` | Phase 30 in progress, **made from `feature/p28-photos`**: Send by E-mail (FM-10), Extract Pages… for a PDF, the Archive row (Extract Here, Extract To…) of the type's actions (FM-1), Copy Share Link (FM-9), Recent and the pinned defaults (FM-4), Duplicates (FM-3), the metadata columns (FM-5), What takes space (FM-6), Find (FM-2), the first-start assistant (§7), other programs' Open and Save dialogs (FM-8): **built** | `0.11.0~dev.N` |
| `feature/p28-photos` | `dbfdab1a0` + the page specs | Phase 28 complete: date taken in Multi-Rename (PH-4), slideshow (PH-6), star ratings (PH-7), Paste Edit to Marked Photos (PH-9), Convert & Resize (PH-3), Import from a phone, camera or card (PH-2). Phase 29 ahead: Similar Photos (PH-8), Markup in Edit (PH-5), PDF Fill & Sign and notes (DOC-5/6/7) | `0.9.0~dev.N` (Phase 28), `0.10.0~dev.N` (Phase 29) |

Planned branches from 2026-12-16 (each from the branch it needs, none
merged):

| Branch | From | For |
|---|---|---|
| `feature/p27-player` | `feature/p26-pdf` | Phase 27: Panero Player, videos in Photos, Quick View on libmpv — **done 2026-12-16** |
| `feature/p29-trim` | `feature/p27-player` | Phase 29's Trim (MED-3), which needs the Player — **done 2026-12-16** |
| `feature/p28-photos` (continued) | — | Phase 29's PDF Fill & Sign and notes (DOC-5/6/7) — **done 2026-12-16** |
| `feature/p30-files` | `feature/p28-photos` | Phase 30, the file manager — **built in advance** |

An integrating agent takes Phase 27 into the stack after Phase 26 is
accepted, and the photo branch after it; Trim then needs both: merge
`feature/p29-trim` after `feature/p27-player` and `feature/p28-photos`
are in (it contains `feature/p27-player`, so only its own commit and
records are new).

Commits on `feature/p28-photos` after `feature/p26-pdf`, oldest first:
`790219dde` PH-4, `13d58e13e` PH-6, `88f800ce6` and `ff6d3b927` PH-7,
`36f798c91` PH-9, `b10e3f513` PH-3, `94f7f83b2` PH-2, `a8ac477a3` PH-8,
`61bbdfcaa` PH-5, the records of the stop, then on 2026-12-16
`6b4c35e07` Fill & Sign's data layer, `b2786b7c6` the tool tiles and
swatches moved to the kit, `c1ff0ca84` the Fill & Sign mode, and its
records.

Commits on `feature/p27-player` after its records of 2026-12-16
(`d03b286ba`): `587134696` the turned video drawn in memory (a crash
found while making the owner pages, below), `0248fa3b9` the key-frame
fixtures for its test, and the records.

Commits on `feature/p29-trim` after `feature/p27-player`'s records of
2026-12-16: `36c785e35` Trim, its records, then on 2026-12-17
`01f8a3863` the same turned-video fix (the Player's files are the same
on both branches; `587134696` is its cherry-pick), `6dd79742a` the Trim
test's wait for the header and its pictures drawn in memory, and the
records.

Commits on `feature/p30-files` after `feature/p28-photos`, oldest first:
`9c9881c09` Send by E-mail and Extract Pages…, `bbf096008` the Archive
row, `1200b592e` Copy Share Link, `8007ed03d` Recent and the pinned
defaults, `866e36bb8` and `b47ad24b5` Duplicates, `4cbdc1ef6` the
metadata columns, `e3fb6bc78` What takes space, `158dbf896` and
`0b04ba0eb` Find (FM-2), `168e071b5` the first-start assistant,
`5f6a7545d` the Open and Save dialogs (FM-8), then the owner pages'
commit (the specs, the assistant's accent buttons, the records).

## How to continue

- **Fixes from an owner test** (done by the integrating agent, not by the
  advance work) go on the branch of the phase tested, then are merged
  forward, one branch into the next:

  ```
  git checkout feature/p25b-toolkit && git merge feature/p25a-base
  git checkout feature/p26-pdf      && git merge feature/p25b-toolkit
  git checkout feature/p28-photos   && git merge feature/p26-pdf
  ```

  Conflicts are expected only in `dev/PLAN.md` and `dev/LOG.md` (each
  branch records its own phase): keep both sides' text.
- **Going phase by phase:** when the owner accepts a phase, its branch is
  the base of the next test build; the next branch already contains it,
  so the next phase needs only its own test build (`dev/PLAN.md`, the
  phase's "Test build" line) and the owner's checks. Merge into `main`
  only as the plan says (after the owner's test; releases stay local,
  D-038).
- **Continuing in advance:** the order agreed on 2026-12-16: Phase 27 on
  `feature/p27-player` (done 2026-12-16); PDF Fill & Sign and notes on
  `feature/p28-photos` (done 2026-12-16); Trim on `feature/p29-trim`
  (done 2026-12-16); Phase 30 on `feature/p30-files` (from
  `feature/p28-photos`, done 2026-12-17, the order of its items in
  `dev/PLAN.md`); at the end the owner pages for the test builds
  (done 2026-12-17, below). Nothing more is planned in advance: the
  next steps need the owner (the tests, the questions on the pages).
  Stop at a blocker (a sudo install, an owner decision, the
  owner's devices). Never merge.

## Owner pages for the advance phases (2026-12-17)

One page per phase, for when the owner reaches it (the phase's own test
build comes later, from the integrating agent, with its own dev page if
needed). Each shows what the phase's window tests showed, with Accept /
Reject on every picture and the open questions with a recommendation.

| Page | Spec (committed on) | Checks | Questions |
|---|---|---|---|
| `p26-advance` Panero PDF | `dev/pages/p26-advance.json` (`feature/p26-pdf`, `feature/p30-files`) | 21: reading, printing, Pages, Combine, Create PDF | W1 Photos' "Other folder" chooser, W2 Replace, C1 Create PDF's paper and margins |
| `p27-advance` Panero Player | `p27-advance.json` (`feature/p27-player`, `feature/p30-files`) | 13: videos, music, videos in Photos | S1 Space plays a video in Photos, S2 one Player window, L1 Ubuntu's GPL-3 libmpv |
| `p28-advance` Photo work | `p28-advance.json` (`feature/p28-photos`, `feature/p30-files`) | 12: Import, Convert & Resize, date taken, slideshow, ratings, Paste Edit to Marked | Q1 Import… in Photos later |
| `p29-advance` Finishing touches | `p29-advance.json` (`feature/p28-photos`, `feature/p29-trim`, `feature/p30-files`) | 14: Similar Photos, Markup, Fill & Sign, Trim | Q1 Fill & Sign as an accent button, Q2 Cancel beside Save everywhere, Q3 the key-frame note |
| `p30-advance` The file manager | `p30-advance.json` (`feature/p30-files`) | 24: mail, archives, share link, Recent, Duplicates, columns, What takes space, Find, the assistant, Open and Save dialogs | Q1–Q8 (Recent's click, Esc in Duplicates, size or space, Find's names, Undo in results, Set Up Later's layout, the share link's expiry, the dialogs' places) |

- **Make a page:** `dev/scripts/owner-page.py dev/pages/<id>.json`
  (writes `build/owner-pages/<id>.html`, pictures embedded); test it
  with `xvfb-run -a dev/scripts/owner-page-test.py
  build/owner-pages/<id>.html`. The owner opens it with `xdg-open
  ~/Projects/panero/build/owner-pages/<id>.html` (a copy in
  `~/Downloads` for a Flatpak browser); the answers come back as
  `~/Downloads/<id>-results.json`.
- **The pictures** are the window tests' own, read from `build/` of the
  checkout that makes the page: `pdf-shots`, `print-shots`,
  `settings-shots` (Phase 26), `player-mem-shots`, `photos-video-shots`
  (27), `import-shots`, `rename-shots` and `build/*.png` of the photo
  tests (28, 29), `pdf-fill-shots`, `trim-mem-shots` (29), and the
  Phase 30 tests' `*-shots` folders. The Player's and Trim's pictures
  are drawn in memory: `PANERO_TEST_PLAYER_RENDER=memory
  dev/scripts/gui-player-test.sh` (and `gui-player-trim-test.sh`) write
  `build/player-mem-shots` and `build/trim-mem-shots` (the normal run
  forces OpenGL, which Xvfb's llvmpipe draws with a black grid). They
  were made in `feature/p29-trim`'s worktree and copied into the main
  checkout's `build/`.
- **Found and fixed while making them:**
  - A phone video held upright (a turn of 90 or 270 in the file) made
    libmpv abort when the Player drew in memory (Quick View, Photos,
    and the Player on a computer without a graphics card): libmpv's
    software drawing cannot turn the picture (`mp_image_crop`
    assertion). The Player now asks libmpv not to turn it
    (`video-rotate=no`), reads the turn (`video-dec-params/rotate`) and
    turns the frame itself; the video's size and Save Frame follow.
    On `feature/p27-player` and `feature/p29-trim`; the Player test
    plays such a video drawn in memory.
  - "Cannot be played" showed the previous video's last frame behind
    it: the message is now on an opaque black stage.
  - The first-start assistant's buttons were plain: the step's verb
    (Next, Start Panero) now has the pop-ups' accent look
    (`PaneroPopup::styleButton`, `feature/p30-files`).
  - The Trim test sometimes clicked before the Player had reported its
    header (under load): it now waits for the trace.
- **Seen, not changed:** the status line of a turned video says the
  file's own size (320 × 180, unturned); the file chooser shows dates
  in a short format unlike the panel's; a PDF list box's chosen row is
  Poppler's white on black (F6 on the Phase 29 page); subtitles of a
  turned video turn with the picture when drawn in memory.
- The Player's start budget ("it starts within 500 ms") was missed by
  15–90 ms during these runs; the Player's start measured with and
  without the turned-video fix (three runs each: 586/569/544 against
  585/558/553 ms) showed the machine's load (about 3.6), not the
  change.

## Waiting for the owner

- The dev.3 test (`p25a-dev3.html`, results as `p25a-dev3-results.json`).
- The five pages of the work built in advance (`p26-advance.html` to
  `p30-advance.html`, above): each when its phase comes, or earlier to
  answer its questions.
- The 25B design page (`p25b-design.html`).
- Phase 26: a real printer; Create PDF's margins and "the photo's own
  size"; open questions W1 and W2 (`dev/OPEN-QUESTIONS.md`).
- Phase 27: Wayland (no weston on this machine), a real GPU (OpenGL
  drawing and hardware decoding; on llvmpipe the Player draws in memory),
  real sound, a real music folder; whether Space should play a video in
  Photos (it does) and whether one Player window is right (it is one);
  the licence note on Ubuntu's GPL-3+ libmpv2 (`dev/PROVENANCE.md`).
- Phase 28: Import with a real phone (the Plasma `mtp:/` path through KIO
  is untested; the window test uses a card folder).
- Phase 29, Fill & Sign: real forms (a tax or school form); the saved
  files in other readers (Okular, a browser, Adobe Reader: values,
  notes, the signature); signing with a real touchpad or pen; whether
  "Fill & Sign" should be an accent button with its name like Pages (it
  is an icon in the header's Change group now).
- Phase 29, Trim: phone videos (an iPhone's HEVC, an Android phone's
  MP4), the clips in other players and on a phone, a long film (a few
  GB) for the speed, whether the note "starts at the nearest key frame"
  is clear; **Cancel's place in modes**: beside Save in Pages and Trim
  (as the mockups), on the left in Fill & Sign (as TOOLS-SPEC §1.1);
  one of them should change (recommendation: beside Save everywhere,
  as the approved mockups, and TOOLS-SPEC §1.1 follows).

- Phase 30, Send by E-mail: with a real Thunderbird or Evolution (the
  attachments, the subject); a web mail as the mail program (Panero then
  says it cannot attach and shows the files marked); the sizes (smaller
  copies from 10 MB of photos, a warning from 20 MB of other files).
- Phase 30, Copy Share Link: a real OneDrive, Google Drive and Dropbox
  link (only with the owner, on a file in a `test-panero` folder: making
  a link changes the file's sharing, so no test does it on a real
  drive); whether the expiry popup is wanted for OneDrive and Dropbox.
- Phase 30, Recent: with the owner's own recent files; a click on a
  recent file shows it in its folder (the sidebar navigates; Enter then
  opens it): or should it open the file?
- Phase 30, metadata columns: the owner's own music, videos and photos
  (the values, the speed of a large folder); how many of them fit a
  panel (about 500 px holds one or two besides Name, Ext, Size and
  Modified).
- Phase 30, Duplicates: a real folder of photos with copies (how long a
  large folder takes, the keep rules, Undo); Esc closes the list (as the
  search results will) while Quick View's Esc only goes back to the
  files: keep it so, or the same as Quick View?
- Phase 30, What takes space: the owner's Home and `/` (how long they
  take, which folders are not counted), the map, Move to Trash and Undo;
  whether the file size (as the panel shows) or the space on the drive
  should be counted (sparse files, many small files).
- Phase 30, Find: the owner's own Documents with Inside Documents (the
  desktop index's speed and answers), Home by name (the time), the bar
  and the Folder column in a narrow panel, the "virt:" path bar; the
  names "Find…" (Edit, Ctrl+F; the toolbar's Search) and "Advanced
  Search…" (Tools, Ctrl+S, Krusader's window); whether Undo after a
  Trash in the results should bring the row back (it brings the file
  back only).
- Phase 30, the first-start assistant: the texts of the six steps;
  Set Up Later on the first step keeps Krusader's commander marking
  (mouse selection 5) as before: or should it be "Two panels"?;
  Connect a cloud drive (Add Cloud opens 0.6 s after the window); the
  text size as "List rows".
- Phase 30, Open and Save dialogs (FM-8): only with a real `.deb` on the
  owner's Zorin (xdg-desktop-portal reads backends only from
  /usr/share): the switch, a new sign-in, then Firefox, Chromium and a
  Flatpak app opening and saving; the switch off and GNOME's dialog
  back; Wayland; whether the places should be the sidebar's pins; the
  extra choices some programs offer (not shown, their first value is
  answered).

## Open items inside the built phases

- Phase 25A (found on 2026-12-17, not changed so that the branch stays
  the dev.3 build): `app/JobMan/paneroactivitywindow.cpp` line 504 has
  a C++17 `if (init; condition)` in a test trace (GCC warns
  `-Wc++17-extensions`; Panero is C++11). Fix it in 25A's fix round:
  declare `show` on its own line before the `if`.
- The Player: the status line of a turned video gives the file's own
  size (unturned); subtitles of a turned video drawn in memory turn with
  the picture.
- Phase 30: Copy Share Link is in the file menu only (not in Quick
  View's footer, where cloud files wait for "Load"); Send by E-mail sends
  a folder's files never (the folder is left out after a question).
- Integrating Phase 30 with Trim: both change `panerotypeactions.cpp`
  (Video: Trim… there, Send by E-mail… here: keep both, Trim… first),
  `panelcontextmenu.cpp` (the Video and Audio sections there; the mail,
  Extract To… and share link entries here), `panelfunc.cpp`
  (typeAction) and `gui-type-actions-test.sh`. PaneroPopup's height
  (`fitSize`) changed here for every popup: rerun `gui-popups-test.sh`
  and Trim's test after the merge. The sidebar has a fifth section
  (Recent): its splitter state is kept under a new key ("Splitter
  Sections 5"), so the sidebar's section sizes start from the defaults
  once. Duplicates adds `KrusaderView::takeOverlay` and a line in
  Quick View's controller (`open`/`close`); the Tools menu in
  `paneroui.rc` is version 41 here (if another branch raised it too,
  take the higher number plus one). The metadata columns add column ids
  after Rating (MAX_COLUMNS 0x13): a branch that adds its own columns
  must renumber after them. What takes space renames Tools' "disk usage"
  action (same name and shortcut, new text and icon) and splits
  Krusader's `fileTree.cpp` into the `PaneroFileTree` library
  (`app/DiskUsage/CMakeLists.txt`). Krusader's Disk Usage window
  (`diskusagegui`) is no longer opened: remove it once the owner accepts
  FM-6 (the `DiskUsage` widget stays for the sidebar's viewer).
  Find (FM-2) adds the column id Folder after the metadata columns
  (`KrViewProperties::Folder` 0x13, MAX_COLUMNS 0x14), raises
  `paneroui.rc` to version 42 (Tools: "advanced search" in place of
  "find"; the toolbar keeps "find", which now opens Find), changes
  `krsearchbar.*`, `listpanel.cpp` (the bar's place and its folder),
  `VirtualFileSystem` (`setFiles`, static helpers), KrView's quick
  search and filter (they match the shown name) and moves the cloud
  folder rule of Duplicates and What takes space into
  `app/Panel/panerocloudscope.*`. Not built: the estimate before a scan
  over 30 s (TOOLS-SPEC §5.2; the status counts, Stop stops).
  The first-start assistant rewrites `panerofirststart.*` (one page
  became six steps in a QStackedWidget), adds
  `PaneroNavigationDock::defaultPins()` and `addCloud()` (public), the
  key `[Panero Pins] Left Out Defaults` (default pins a new user left
  out) and `[Panero] Connect Cloud After Start` (read once by
  `PaneroFirstStart::afterStart`, called from `main.cpp`), renames the
  Help action "panero first start" to "Welcome Assistant…" (same
  name), and changes the first-start clicks of `gui-settings-test.sh`
  and `gui-panel-test.sh` (Next five times, then Start Panero): a branch
  whose tests click the old one-page first start must do the same.
  The Open and Save dialogs add `app/Portal/` (Linux; `panero-portal` in
  libexec, `panero.portal` and a D-Bus service file under /usr/share,
  allowed in `test-deb.sh`), a hidden `--portal-chooser` option in
  `main.cpp` (before KCrash and the single instance), a group in
  Settings › Desktop Integration (`kgpanero.*`, Konfigurator links
  `PaneroPortalCore`), and to the ToolKit's `PaneroFileChooser` a Save
  kind, a choice of filters, a `Result` with the filter and the keys
  Ctrl+Enter / Enter in an empty list (the old `choose()` is kept).

- Trim: data streams (GPS and sensor tracks, time codes), chapters and
  cover pictures are not copied; the last frame or two can be wrong
  where B-frames needed the part cut off (as ffmpeg's own stream copy);
  a new clip joins the Player's list only through "Play It"; the helper
  is built where the Player is (Linux; not in the Windows package).
- Integrating Trim with the photo branch: both change
  `app/Panel/panelcontextmenu.cpp` (Trim: the Video and Audio
  sections), `app/Panel/panelfunc.cpp`, `app/ToolKit/panerotypeactions.cpp`,
  `app/QuickView/paneroquickview.cpp`, `dev/scripts/make-fixtures.sh`
  and `dev/scripts/gui-type-actions-test.sh` (the photo branch has 14
  checks, Trim adds 3 about the video: keep all; the test's folder then
  has the photos, the text file and `c-clip.mp4`).

- Phase 27: no screensaver inhibit while a video plays (libmpv's own
  needs its window; a later item); Copy Image of a video frame in
  Photos is off; PH-6's slideshow videos (10 s or to the end) need both
  branches, so they come with the integration of 27 and 28.
- Integrating 27 and 28: `app/icons/panero-line/map.txt` (both add
  icons: keep both lists), `PaneroStrip`/`PaneroMediaBar` in the kit,
  `paneroimageviewer.{h,cpp}` (PH-1 here; slideshow, ratings, markup
  there), `dev/PLAN.md`, `dev/LOG.md`, `dev/ADVANCE-WORK.md` (keep the
  newer "Updated" one and add the other's rows).

- PH-2 Import: "Import…" in Photos' "⋯" menu (needs a device list) and
  matching renamed copies by content hash are not done.
- PDF notes (DOC-7) share Markup's tool tiles, colours and sizes (now
  in the kit), not `PaneroMarkupItem`: a PDF note is saved as a
  standard annotation with document sizes in points (lines 1.5/3/5 pt,
  text 10/14/20 pt), not painted into pixels, so the PDF tool draws its
  own preview with the same sizes Poppler writes.
- Fill & Sign: existing annotations in a file are shown (Poppler draws
  them) but not edited; field scripts (formatting, calculations) do not
  run; signature fields (digital signatures) are skipped; a list box's
  chosen row gets Poppler's own appearance (a black bar; readers that
  honour NeedAppearances draw their own).

## How Fill & Sign was built (DOC-5/6/7)

- Poppler-Qt5 24.02's `poppler-form.h` needs C++17 (`std::optional`), so
  `app/PdfTool/paneropdfdocument.cpp`, still the only file with Poppler,
  is compiled as gnu++17 (agent decision, LOG); the rest stays C++11.
  `QLinkedList` (Poppler-Qt5's line points) is allowed there with a
  local warning switch; Poppler-Qt6 takes a QVector.
- Signatures become part of the page with `qpdf --overlay`: an overlay
  PDF with one page per signed page at its displayed size (QPdfWriter),
  `--to=` the signed pages; checked on a page with /Rotate 90 (unit test
  `paneropdffilltest::signsOnTurnedPages`). `--flatten-annotations` was
  not used: it would flatten the form fields too.
- The view (`PaneroPdfView`) has a layer for modes: it paints on a
  see-through widget above the field editors and gets the mouse first;
  the field editors take the mouse only in the Fill tool.
- qpdf: the system's 11.9 since 2026-12-16.

## How Trim was built (MED-3)

- The cut is `PaneroTrimCut` (`app/Player/panerotrimcut.*`, static
  library `TrimCut`), run by the helper `panero-trim`
  (`panerotrimhelper.cpp`): `key-frames FILE MS`, `cut FILE START END
  TARGET`, `inspect FILE`; answers are lines (`key-frames B A D`,
  `progress N`, `done START DURATION STREAMS`, `error CODE DETAIL`).
- Panero snaps the start when its handle is let go (`snappedStart`: the
  nearer key frame; the one before when the one after leaves under
  100 ms), writes to a hidden `.panero-clip-XXXXXX.<ext>` next to the
  target, checks it with `inspect` (length within 5 % or 0.6 s, a
  stream), then moves it in place (a file of the same name to the Trash
  first) and records Undo.
- FFmpeg 6.1 here; the turn of a video is kept through the codec
  parameters (6.1) or the stream's side data (older, `#if`).
- `PANERO_TRIM_TEST_DELAY` slows the helper for the window test only.

## Tests used for the advance work

Window tests (Xvfb, throw-away homes; stage first with
`DESTDIR=$PWD/build/stage cmake --install build`; never build while they
run): `gui-markup-test.sh` 4, `gui-similar-test.sh` 5,
`gui-import-test.sh` 11, `gui-convert-test.sh` 5,
`gui-paste-marked-test.sh` 5, `gui-rating-test.sh` 9,
`gui-slideshow-test.sh` 10, `gui-rename-test.sh` 5,
`gui-imageviewer-editor-test.sh` 11, `gui-imageviewer-view-test.sh` 10,
`gui-imageviewer-panel-test.sh` 19, `gui-print-test.sh` 103,
`gui-type-actions-test.sh` 14, `gui-panel-test.sh` 75, `gui-pdf-test.sh`
111; `ctest` 38/38 on `feature/p28-photos`. All passed at the stop.
After Fill & Sign (2026-12-16) on `feature/p28-photos`:
`gui-pdf-fill-test.sh` 36, `gui-pdf-test.sh` 111, `gui-markup-test.sh` 4,
`gui-imageviewer-editor-test.sh` 11; `ctest` 39/39 (new:
`paneropdffilltest` 8; the form fixture is `panero-fixture-pdf --form`).
On `feature/p27-player`: `gui-player-test.sh` 40, `gui-quickview-test.sh`
64, `gui-photos-video-test.sh` 18, `gui-settings-test.sh` 31,
`gui-tools-test.sh` 20, `gui-type-actions-test.sh` 8,
`gui-imageviewer-view-test.sh` 10, `gui-imageviewer-panel-test.sh` 19;
`ctest` 34/34. Media fixtures: `dev/scripts/make-fixtures.sh` (ffmpeg).
On `feature/p29-trim`: `gui-player-trim-test.sh` 38,
`gui-type-actions-test.sh` 11, `gui-player-test.sh` 40,
`gui-quickview-test.sh` 64, `gui-photos-video-test.sh` 18,
`gui-tools-test.sh` 20, `gui-settings-test.sh` 31; `ctest` 35/35 (new:
`panerotrimcuttest` 10).
On `feature/p30-files`: `gui-send-mail-test.sh` 22,
`gui-share-link-test.sh` 13, `gui-type-actions-test.sh` 19,
`gui-popups-test.sh` 51, `gui-pdf-test.sh` 111, `gui-quickview-test.sh`
45, `gui-dialog-test.sh` 4, `gui-fileops-test.sh` 17,
`gui-convert-test.sh` 5, `gui-cloud-test.sh` 12, `gui-recent-test.sh`
15, `gui-settings-test.sh` 29, `gui-panel-test.sh` 75,
`gui-duplicates-test.sh` 39, `gui-metadata-columns-test.sh` 17,
`gui-date-taken-test.sh` 4, `gui-space-test.sh` 36,
`gui-search-test.sh` 43, `gui-archive-test.sh` 17,
`gui-first-start-test.sh` 27, `gui-portal-test.sh` 47; `ctest` 45/45 (new:
`panerorecentlisttest` 5, `paneroduplicatestest` 7, `panerofilefactstest`
7, `panerospacetest` 9, `panerosearchtest` 9, `paneroportaldialogtest` 9). `gui-cloud-freeze-test.sh` (a gdb
diagnosis) was changed the same way as the cloud test but not run.
After the owner pages' fixes (2026-12-17): on `feature/p27-player`
`gui-player-test.sh` 44 + the start budget (533 ms; 43 drawn in memory),
`gui-photos-video-test.sh` 18, `gui-quickview-test.sh` 64, `ctest`
34/34; on `feature/p29-trim` `gui-player-test.sh` 44 + the start budget
(missed under load, above; 43 drawn in memory), `gui-player-trim-test.sh`
38 (38 drawn in memory), earlier the same day `gui-photos-video-test.sh`
18, `gui-quickview-test.sh` 64, `ctest` 35/35; on `feature/p30-files`
(the assistant's buttons) `gui-first-start-test.sh` 27,
`gui-popups-test.sh` 51, `gui-settings-test.sh` 29.
