<!--
SPDX-FileCopyrightText: 2026 Panero contributors
SPDX-License-Identifier: GPL-2.0-or-later
-->

# Panero tools: functional specification

Status: **approved, 2026-12-07 (D-055, D-056, D-057).** This is the
specification the implementation follows; the phases in `dev/PLAN.md`
point to its sections. Each choice the owner made on the round 2 page
https://claude.ai/artifact/Hi4gvWN4sUf86hk3N8ynzB (db doc
`decisions/round2`) is marked **(D-057 …)**. The page's mockups were shot
from the real build (local branch `mockup/round2`, never merged). For
PDF (continuous), Pages, Player (floating controls) and Trim, they are
the reference designs. Photos' polish gets its own design build first. Once they are recorded, this
file is the specification the implementation follows, and the phases in
`dev/PLAN.md` point to its sections. Reasons and research are in
`dev/DIRECTION-2026-12.md`. The rules every tool follows are in
`dev/STYLE.md` ("Rules for every tool"), and the architecture is in
`dev/ARCHITECTURE.md` section 7.

Candidate IDs (PH-, DOC-, MED-, TXT-, FM-) are those of DIRECTION
section 6.

## 1. The tool kit and the polished Photos

### 1.1 Window anatomy (every tool)

Each tool window has these parts, top to bottom:

1. **Header bar.** One row of commands in groups:
   - navigate (previous, next, the tool's own navigation);
   - act on the file (mark, Trash);
   - view (zoom, full screen, the layout);
   - change (the tool's modes: Edit, Pages, Trim …);
   - output (Print, Save, Share);
   - details (Info).

   The primary action is in the accent colour. Labels can be switched
   on, and the user arranges the commands as today.
2. **Content area.** It never moves when panels open or close: panels
   take room from the side and the content refits.
3. **Strip** (optional per tool): the files of the folder or session, or
   the pages of a PDF, with thumbnails, marks and state badges.
4. **Status line**: the name, then the position ("4 of 6"), then facts
   (size, page, duration), then the marks.

There are two more layers:
- **Modes** (Edit, Print, Pages, Trim, Fill & Sign, Markup) replace the
  header with their own: Undo and Redo (or Close, for a mode with
  nothing to discard) on the left, the mode's tools in the middle as a
  segmented control, and Cancel beside Save, Done or Open on the right
  (the owner's choice, D-066, as the round 2 mockups). A mode can add a
  panel on the right. Esc steps back one level.
- **Full screen** shows the content only. Floating controls appear on
  mouse movement and hide after 2 s, and the strip can be shown.

### 1.2 Shared parts (`app/ToolKit/`)

| Part | Today | In the kit |
|---|---|---|
| Header bar with groups and customizing | `PaneroViewerToolbar`, `PaneroHeaderButton` | `PaneroToolHeader`, groups as above, per-tool command sets |
| Mode bar (Undo · segments · Cancel, Save) | Edit, Print | `PaneroModeBar` |
| Documents as tabs, dragged out into windows and back | — | `PaneroTabbedWindow` (PDF; Text later) |
| Strip with badges | `PaneroThumbStrip` | `PaneroStrip` with a provider interface (photos, pages, videos) |
| Notices | `PaneroViewerNotice` | unchanged API, one style |
| Full screen with floating controls | in `PaneroImageViewer` | `PaneroFullScreen` |
| Pop-ups: question, closing question, Save popup | delete question, `PaneroPrintSaveDialog` | `PaneroPopup` family, also used by the file manager (FM-11) |
| Safe writer, Undo, Activity | `PaneroImageSave`, viewer Undo | `PaneroSafeWriter`; Undo and Activity entries per tool |
| Window identity | `setDesktopFileName` around `show()` | `PaneroToolIdentity` (app ID, icon, `.desktop`) |
| File session | `PaneroViewerSession` | `PaneroFileSession` (files, current, marks, sort, folder watch) |

### 1.3 Polish (the owner: the viewer is not the model as it is)

These were found in the current build (screenshots on the round 2 page):

| ID | Today | Proposed |
|---|---|---|
| K-1 | mixed icon styles: a filled Trash, a filled blue Info circle, heavy filled zoom squares in Edit, a two-colour app button | one family (Panero Line, 1.75 stroke, 20 px in headers), one hover/pressed shape |
| K-2 | thumbnails start at the left; square white checkboxes with a red tick | strip centred on the current file, rounded thumbnails, the current one with an accent ring; a round mark badge (filled accent with a tick) shown when marked and on hover |
| K-3 | separate small arrow under the photo to hide the strip | the strip's toggle in the status line (and the existing key) |
| K-4 | "Fit ⌄" text plus separate zoom buttons | one zoom control: − · 100 % ⌄ · + (the menu holds Fit, Fill, 100 %, 200 %) |
| K-5 | classic scrollbars with arrows in panels; an old-style "Reset" push button | thin scrollbars without arrows that widen on hover; flat text buttons in panels |
| K-6 | status line in plain grey text | the name in normal weight and the facts muted, the same in every tool |
| K-7 | "Print⌄" with no space before the arrow | menu buttons get the arrow with spacing, as in the file manager |

**(D-057 K1):** all seven, in the foundation, with a design build for
the owner's OK before the other tools copy it.

### 1.4 Quick View and the tools (F1)

| File type | Quick View shows | "Open in …" continues in | F3 opens | Enter opens |
|---|---|---|---|---|
| Photos, images | image (today) | Photos, same photo | Photos | default program, or Photos if switched on (F2) |
| PDF | page with page arrows (Poppler) | PDF, same page | PDF (D-057 F1) | default program, or PDF if switched on |
| Video | first frame, play in place (libmpv) | Player, same time | Player | default, or Player if switched on |
| Audio | cover, title, play (libmpv) | Player, same time | Player | default, or Player if switched on |
| Markdown | formatted, Source toggle | Text (later); until then the editor (F4) | Krusader's viewer | default program |
| Text, code | highlighted (today) | the editor (F4) | Krusader's viewer | default program |

Quick View's footer shows the type's actions (FM-1), such as Rotate,
Print, Combine and Trim.

### 1.5 Opening tools on their own

- App menu entries: Panero, Panero Photos, Panero PDF and Panero Player
  (Text later). Each has its own icon from the drafts in
  `dev/mockups/tool-icons/`.
- Started without a file, a tool shows a start page. It has recent
  files (that tool's own history, which the user can clear) and an
  "Open…" button that opens a Panero file chooser in the tool's window.
  The chooser is a panel with places and a filtered list, not the system
  dialog. As built (D-069): the places are the main sidebar's (Pinned,
  Recent, Cloud, Devices, Folders), the path is the panels' path bar, the
  list has the panels' columns. Thumbnails in place of the columns and
  Quick View beside them are switches kept for the next dialog (D-070).
- F2 (D-055): in Settings → Default programs, one switch per tool ("Open
  PDFs with Panero PDF"), off by default. When switched on, Panero
  registers its `.desktop` file for the MIME types through
  `xdg-mime default`; switching off restores the previous handler, which
  Panero remembers.

## 2. Panero PDF

### 2.1 Step 1: reading, printing, pages, creating

- **Tabs** (the owner's wish on 0.10.0~dev.1, D-066): several PDFs are
  tabs of one window (the kit's `PaneroTabbedWindow`), above the header,
  shown from two PDFs on. A second PDF comes into the window used last;
  a file already open shows its tab. A tab dragged off the row becomes a
  window, dragged onto another window's tabs a tab there. Closing a
  window with several PDFs asks first.
- **Reading** (DOC-1):
  - continuous pages with a page column (pages or outline, can be hidden)
    (D-057 P1);
  - zoom (Fit Width, Fit Page, 50–400 %, Ctrl+wheel, pinch);
  - rotate the view;
  - the outline (bookmarks) in the side column;
  - links (internal ones jump, external ones ask before opening the
    browser);
  - remembers the last page per file;
  - presentation in full screen (one page per screen, ←/→, Space);
  - a password prompt for protected files, using Panero's popup.
- **Search** (Ctrl+F in the tool): a field in the header. Hits are
  highlighted on the page and listed with the page number; Enter and
  Shift+Enter move between hits. The text is extracted in a worker, page
  by page, so the first hits appear at once.
- **Copy text** (D-057 P4): drag over text to select it, then Ctrl+C;
  double-click selects a word.
- **Print** (DOC-2): the PDF itself is sent to the printer (D-057 P2); the printer and paper choice
  as in Print Photos (D-053), plus the pages (all, the current one, a
  range, the marked pages), copies, two-sided if the printer offers it,
  and Actual size or Fit to paper.
- **Pages mode** (DOC-3): a grid of page thumbnails (mockup on the page).
  - Commands: Rotate Left, Rotate Right, Delete, Extract…, Insert
    (from another PDF or from photos), Split…, and moving pages by
    dragging.
  - Done saves with the safe writer: the original goes to the Trash and
    one Undo restores it.
  - The qpdf program does the page work in a separate process. Progress
    and cancelling go through Activity.
- **Combine** (DOC-3): marked PDFs in the file manager → FM-1 "Combine
  into One PDF…" → Save popup (name, folder) → qpdf.
- **Create PDF from photos** (DOC-4): marked photos → "Create PDF…", in
  the file manager (FM-1) or in Photos. A side panel offers:
  - the page size (A4, Letter, the photo's own size);
  - margins (none, small);
  - fit or fill;
  - quality (original, or smaller for e-mail).

  It reuses Print Photos' PDF writer. The output goes through the Save
  popup.

### 2.2 Step 2: forms, signature, notes

- **Fill & Sign mode** (DOC-5, DOC-6):
  - Form fields are highlighted and can be typed into; checkboxes and
    choices work. Saving writes the field values (Poppler).
  - **Signature:** "Add Signature" lets the user draw one or take it from
    a photo (the background is removed: white becomes transparent, with
    a threshold slider). Panero keeps it in its data folder (owner-only
    permissions) and places it with the mouse; resizing keeps the
    proportions. On save it becomes part of the page, as a flattened
    copy, with the original in the Trash.
  - The page and the notice say clearly that this is a picture of a
    signature and not a digital certificate.
- **Highlights and notes** (DOC-7, D-057 P3): highlight text and add
  notes with the same drawing tools as Markup in Photos (PH-5), saved
  into the PDF as standard annotations so other readers show them.

### 2.3 Limits

These are not planned in Panero PDF:
- editing text, OCR, compressing, PDF/A, redaction → "Open in
  LibreOffice Draw / Okular / Xournal++" when installed;
- EPUB, DjVu, XPS → the default program.

### 2.4 Performance

- First page visible in ≤ 300 ms for a 20-page text PDF from a local
  disk.
- Rendering runs on worker threads at the screen's resolution, with a
  cache of ±2 pages, and the strip is drawn lazily.
- No PDF is read on a slow path or cloud path without the user's open
  (D-018).
- The plugin loads only on the first PDF.

## 3. Panero Player and videos in Photos

### 3.1 Player (MED-1, MED-4)

- **Engine:** libmpv through its render API, in the plugin. Hardware
  decoding is on where it works.
- **Controls** float over the video and hide after 2 s (D-057 M1,
  mockup): play/pause, the time, a seek bar
  with hover previews (a thumbnail every few seconds, made in a worker),
  volume, subtitles, audio track, speed, full screen and "⋯" (chapters,
  frame steps).
- **Folder as playlist:** the strip shows the folder's videos, or for
  audio a track list with covers. The next file plays when one ends
  (setting: off, next file, repeat).
- **Resume:** files longer than 5 minutes resume where they were left,
  with a notice "Resumed at 12:40 · Start Over".
- **Subtitles:** files with the same name (`.srt`, `.ass`, `.vtt`) are
  found automatically, and embedded tracks are listed. Text size is a
  setting.
- **Audio files** (D-057 M3): the cover (embedded or `cover.jpg`), the
  title, artist and album from the tags, and the folder in order without
  gaps between tracks. There is no music library.
- **Keys:**
  - Space: play/pause.
  - ←/→: 5 s back or forward; Shift+←/→: 1 min.
  - ↑/↓: volume.
  - , and . : one frame (paused).
  - M: mute.
  - F or F11: full screen.
  - PgUp/PgDn: previous or next file.

  Every key works on every keyboard layout; speed is only in the menu,
  because [ ] are not layout-safe.
- **Frame as photo:** "Save Frame…" saves the current frame as a JPEG or
  PNG through the Save popup, in full resolution.

### 3.2 Trim (MED-3, phase 29, D-057 M2)

- **Trim mode:** a timeline with frame thumbnails and two handles, and
  play from the start handle.
- The cut snaps to the nearest key frame and shows it before saving
  ("starts at 0:12.4, the nearest key frame").
- "Save Clip…" writes a copy without re-encoding through the Save popup.
  It never replaces the original by default.
- **Engine:** the FFmpeg libraries that libmpv already brings (libavformat
  remux with stream copy). The cut runs in a small helper process, so a
  damaged file cannot crash Panero. There is no new package.

### 3.3 Videos in Photos (PH-1)

- The strip shows videos with a duration badge. The canvas plays them
  inline with a minimal bar: play/pause, seek, mute and "Open in Player".
- Edit and Print are greyed out for videos; marks, Trash and Copy work as
  for photos.
- In a slideshow (PH-6), videos play to the end, or for the first 10 s
  (a setting).

### 3.4 Quick View (MED-2)

- libmpv replaces Qt Multimedia. The bar is the same as in Photos.
- "Open in Player" continues at the same time.
- Never on slow paths without a click: Quick View shows the type and
  "Play" (D-018).

### 3.5 Limits

These are not planned in Panero Player:
- re-encoding, converting, a music library, streaming → "Open in
  HandBrake / Kdenlive / Elisa / Rhythmbox" when installed;
- editing tags (MED-5) is a future idea.

## 4. Photo work

### 4.1 Import from phone, camera or card (PH-2) — dropped (D-065)

Built in Phase 28 and taken out after the owner's test: the owner copies
photos from a phone themselves. A phone's folders are browsed as any
folder (gvfs, listed by GIO in one request; D-065).

### 4.2 Convert & Resize (PH-3) — dropped (D-065)

Built in Phase 28 and taken out after the owner's test ("If we edit, we
can resize it anyway"). The size and format rules (`PaneroConvert`) stay
for Send by E-mail (smaller photos for e-mail, Phase 30).

### 4.3 Other photo work

- **PH-4, date taken in Multi-Rename:** new tokens for the date and time
  taken (`[d:YYYY-MM-DD HH.mm.ss]` style; Exif first, then the file
  date), and a preset "Date taken".
- **PH-5, Markup:** a tab in Edit with arrows, rectangles, ellipses,
  text, a highlighter, and blur or pixelate for an area. It is saved
  like other edits (a copy or Replace Original); the PDF notes (DOC-7)
  use the same tools.
- **PH-6, Slideshow:** in full screen, with the interval (3, 5 or 10 s),
  the order (as shown, or random) and videos included. Space pauses;
  ←/→ move. The display stays awake.
- **PH-7, Ratings**, stars 1–5 (D-057 PH2):
  - The rating is written as XMP Rating (Exiv2), which other programs
    read.
  - Set it with the header's star menu and keys. Digits are not
    layout-safe (AZERTY), so the keys are Ctrl+Alt plus the physical keys
    1–5, read by scan code, with the menu always available.
  - The strip can be filtered by rating, and the panel has a "Rating"
    column.
- **PH-8, Similar photos:** photos taken within seconds of each other
  with a close perceptual hash are grouped, and the sharpest one
  (Laplacian variance) is suggested. "Keep the best" marks the rest, and
  the Trash comes with Undo. It runs in a worker on local folders only.
- **PH-9, Apply to all marked:** Edit's "Paste Edits" gains "Paste to
  Marked Photos…". It saves copies or replaces the originals (asked
  once) and runs in a worker with Activity and one Undo.

## 5. File management

### 5.1 Actions for the file type (FM-1)

The context menu has a section named after the type, and Quick View's
footer and the tools show the same actions.

| Type | Actions |
|---|---|
| Photos | Open in Photos, Rotate Left/Right (lossless), Create PDF…, Print…, Photo Sheet…, Send by E-mail…, Slideshow |
| PDF | Open in PDF, Print…, Combine into One PDF… (2 or more marked), Extract Pages…, Send by E-mail… |
| Video | Open in Player, Trim…, Save Frame…, Send by E-mail… (with a size warning) |
| Audio | Open in Player |
| Archive | Extract Here, Extract To… (Krusader's unpack) |
| Any file on a cloud drive | Copy Share Link (FM-9) |

### 5.2 Search (FM-2)

- **Where:** the existing in-panel search bar ("Find in This Folder…",
  Ctrl+F) becomes the one search. Krusader's Search window (Ctrl+S)
  stays, under Advanced.
- **The bar:**
  - a field;
  - a scope ("This folder" or "and subfolders", the latter as default
    once a word is typed and Enter pressed);
  - chips:
    - type: Photos, Documents, Music, Videos, Archives;
    - date: Today, This week, This month, This year;
    - size: over 10 MB, over 100 MB, over 1 GB;
  - "Inside documents".
- **Results** replace the panel's list ("Search results in Documents ·
  48 found") with the usual columns and a Folder column. Marks, actions,
  Quick View and Undo work there. Esc or the bar's × returns to the
  folder.
- **Inside documents** (D-057 S1):
  - The search finds the files whose content contains the words: text,
    PDF, office documents (ODF, OOXML), Markdown. There is no position in
    the file; the user opens the document and searches in it.
  - Fast path: the desktop's index when it is running. On GNOME (Zorin)
    that is LocalSearch/Tracker, which is checked on this machine: the
    content of documents is indexed. On KDE it is Baloo. The query runs
    over D-Bus in a worker.
  - Without an index: a direct scan in a worker, streaming the results,
    with a progress line and Stop. It reads text, PDF text (Poppler) and
    the XML inside ODF and OOXML. It is limited to local folders and
    never touches cloud folders (D-018).
  - **Budget:** with the index, results in under 1 s; with the scan, the
    first results in under 2 s on an SSD. If a scan of the chosen folder
    is estimated at over 30 s, the bar says so before starting.

### 5.3 Duplicates (FM-3)

- **Start:** "Find Duplicates…" for the current folder (with or without
  subfolders) or for the marked folders.
- **How:** files are grouped by size first, then by a hash of the first
  64 KB, then by a full hash, in a worker with Activity. Cloud folders
  are never included.
- **Results:** a panel with groups, the largest saving first ("12 groups
  · 3.4 GB can be freed"). The keep rules mark the others: keep the
  newest, the oldest, the one in folder X, or the shortest path.
- **Then:** the user reviews, and "Move Marked to Trash" asks once and
  comes with Undo.

### 5.4 Sidebar: recent places and pinned folders (FM-4)

- Pinned folders by default: Home, Desktop, Documents, Downloads,
  Pictures, Music and Videos. These are the XDG folders, so the names are
  localized. The user can unpin or reorder them, as today.
- **Recent** section: the last 8 folders and files. It combines Panero's
  own history with the desktop's recently used list
  (`recently-used.xbel`).
- The section can be hidden (sidebar menu, and Settings → Sidebar) and
  cleared. It is shown by default; the owner may hide it.

### 5.5 Metadata columns and Info (FM-5)

- Columns available from the column menu: Dimensions, Date Taken,
  Duration, Pages, Artist, Album, Camera and Rating. They are hidden by
  default (the owner: "possible to hide").
- Values are read with KFileMetaData in a worker, only for visible rows,
  and cached by path, size and date. They are never read on slow or
  cloud paths.

### 5.6 Other

- **FM-6, What takes space:** Krusader's Disk Usage view, redesigned: a
  list of folders sorted by size with bars and drill-down (the radial
  map stays as a second view). It is computed in a worker and stops on
  network or cloud folders unless asked.
- **FM-9, Copy Share Link:** for files on OneDrive, Google Drive and
  Dropbox, through `rclone link`. The link goes to the clipboard with a
  notice "Link copied · anyone with the link can view". An expiry is
  offered where the service supports it.
- **FM-10, Send by E-mail:** attaches the marked files through
  `xdg-email --attach`. Photos are made smaller first ("E-mail size",
  PH-3) when the total is over 10 MB, with the choice shown. When no mail
  program can take attachments, Panero says so and offers to open the
  folder in Panero with the files marked.
- **FM-11, Panero's pop-ups everywhere:** the questions Krusader still
  shows in its own style get Panero's popup design:
  - rename on conflict, overwrite, New Folder, New File;
  - Pack and Unpack, Properties, Change Attributes, Split and Combine
    files, the confirmations.

  An inventory comes first (a screenshot of each in the real build).
  This is done in the foundation (D-057 FM11).
- **FM-8, other programs' Open and Save dialogs** (D-057 FM8, the full
  version as an opt-in switch, built last in phase 30):
  - **Minimum (always):** Panero never opens another file manager itself.
    The Print "Open" button today calls `QDesktopServices::openUrl` and
    will open the folder in Panero instead. All of Panero's "Show in
    folder" actions go to a panel.
  - **Full:** a separate small `panero-portal` process implements
    `org.freedesktop.impl.portal.FileChooser` and shows Panero's
    chooser. It is configured per desktop (`portals.conf`) by a switch in
    Settings that also restores the previous setting.
  - Safety for the full version: on any error or after 5 s without a
    window, it hands the request to GNOME's own backend, so another
    program's dialog never fails.
  - It applies to programs that use the portal: Flatpak apps, Firefox,
    Chromium and GTK 4 apps. Older GTK 3 programs keep GNOME's dialog;
    this is a limit of the desktop. Checked with real programs in D-069:
    VS Code (wants version 4 of the portal), LibreOffice and some GNOME
    programs draw their own; Panero does not force them.
  - As built (D-069): above the program's window on Wayland too (KWayland,
    optional); cloud drives are connected by the running Panero.

## 6. Crash safety for running operations (D-055 A1)

What happens today: copies and moves run in KIO's worker processes. If
Panero crashes, the worker stops with it and leaves a `.part` file.
Packing runs external programs and leaves a partial archive. The proposal
(D-057 C1, the journal):

- **Journal:** before an operation starts, Panero writes one line to
  `~/.local/state/panero/operations.jsonl`: its type, sources,
  destination and the temporary names. It writes the line again at the
  end, so an entry without an end marks an interrupted operation. The
  write uses fsync and follows the one-settings-store rule (no secrets,
  only paths).
- **Next start:** a notice says "A copy to Documents was interrupted ·
  Show". It lists what was done and what was not, with **Continue** (the
  rest, skipping identical files), **Remove Partial Files** (the `.part`
  files and the incomplete archive) or **Keep as It Is**.
- **Cancelling** an archive removes the partial archive (the owner's bug)
  and a cancelled copy removes its `.part` file. Both are covered by
  tests.
- **Engines that can crash** (PDF rendering, video decoding) run where
  that is cheap:
  - the qpdf program and the trim helper in their own processes;
  - Poppler and libmpv in-process, with workers that check the time.

  A separate background process for all operations (copies survive a
  crash of the window) stays a later option (D-057 C1).

## 7. First start (owner note, D-055)

A short assistant replaces the one-page first start (D-057 FS1). Every
step has Skip, and "Set up later" always ends it with the defaults.

1. **Welcome and way of working:** Commander (two panels, F-keys),
   Simple (one panel, a larger sidebar) or Your own. Today's three ways
   carry over.
2. **Look:** System, Light or Dark; the icon style; the text size.
3. **Your folders:** the pinned folders (FM-4), Recent shown or hidden,
   hidden files.
4. **Cloud drives:** connect OneDrive, Google Drive, Dropbox and others
   with Panero's Add Cloud flow (rclone), or "Later". It explains that
   cloud files are read only when opened.
5. **Open with Panero:** folders from other programs (the default file
   manager switch, off by default), photos with Photos, PDFs with PDF,
   videos and music with Player (F2). The tools' boxes are on at the
   first start, because Panero makes them the default programs then
   (D-063, D-064); a box turned off here stays off.
6. **Ready:** the three most useful keys and a link to the guide.

## 8. Text and Markdown

- **Markdown in Quick View** (early, TXT-…): rendered with Qt's own
  Markdown support (`QTextDocument::setMarkdown`, no new dependency).
  Links open after a click, images load only from local paths, and there
  is a "Source" toggle; the formatted view is the default.
- **Panero Text** (last tool phase): a KTextEditor-based window with the
  kit's header (Save, Find, word wrap, Markdown preview side by side).
  Its specification is section 8.1, proposed before the phase.

### 8.1 Panero Text (proposal, 2026-12-17; built in Phase 31, 2026-12-22, D-067)

**Built** with the recommended answers X1–X7 below (the options page was
not answered; the owner asked for the phase to be built). Where the build
differs from the text below (D-067): saving is KTextEditor's own safe save
(`QSaveFile`, its polkit helper for the administrator's files) instead of
`PaneroSafeWriter`; a link opens the file it points to; the editor's
settings are under View › More › Editor Settings… instead of Panero's
Settings › Text; a binary file opened in the tool gets a message with
"Open as Text Anyway" (F3 from the file manager still shows any other file
in Krusader's viewer with its hex view); the default-program switch is
turned on once at the next start, as for the other tools (D-064); an editor
program set in Settings › General › Editor keeps F4 and Shift+F4. The tabs
sit at the top, as in every tool (D-067 Q9).

**Since D-069** (the owner: one viewer and editor) Krusader's viewer and
hex view are gone, and what this section says about them is superseded:
Panero Text shows any other file as its bytes, a text over 50 MB as lines
(read only, any size at once), and files on servers and phones from a
working copy that is sent back after each save.

**Since 0.12.0~dev.3** (D-072): Panero writes the files itself, with
`PaneroTextWriter` and `PaneroSafeWriter` as §1.2 asks. KTextEditor's own
save, which "Built" above calls safe, empties the file and writes over it, so
a full disk lost the text (review 3-1); only the administrator's files still
go through its helper. Panero also watches the open file (review 3-3).

Written ahead of Phase 31 (owner, 2026-12-17: the steps that can be done
in advance). The questions X1–X7 are on the owner page
`dev/pages/p31-text-options.json`, with pictures from a mockup made from
Kate's real editor component in the kit's window (branch `mockup/txt`,
never merged). The recommended answers are written in below; the page's
answers replace them.

**What it is.** Panero's tool for plain text, code, configuration files
and Markdown: open, read, change and save them safely. Not an IDE:
projects, version control, language servers and rich text stay with
Kate, VS Code and LibreOffice (TXT-4, rejected).

**The engine.** KTextEditor, Kate's editor component (KF5 5.115 here,
KF6 later; Krusader's F4 already uses it as a KPart, so nothing new is
installed for the user). The tool links the library itself
(`KTextEditor::Document`, `View`, `ConfigInterface`): the build needs
`libkf5texteditor-dev` (a sudo install before the phase). Highlighting
for about 300 languages, find and replace with regular expressions,
encodings, line endings, indentation, spelling (Sonnet), code folding,
the "changed on disk" bar and its own Undo come with it.

**The window** (TOOLS-SPEC §1.1):
- Header: Open… · Undo · Redo · (space) · Find and Replace · Preview
  (Markdown only) · View ⌄ (word wrap, line numbers, spaces and tabs,
  text size) · **Save** (accent) · Print… · Info. The user arranges the
  commands as in the other tools.
- X1 (rec. a): several files are **tabs** in one window, under the
  header; a changed file's tab has a dot. Ctrl+Tab moves between them,
  Ctrl+W closes one (asking about unsaved changes with Panero's pop-up:
  Save, Don't Save, Cancel). There is no strip: text files have no useful
  thumbnail.
- Status line (Panero's, not Kate's): the name, then line and column,
  encoding, line endings, the file type, "read only" or "changed, not
  saved". Encoding, line endings and type are menus there.
- Start page (no file): recent text files and Open… (the kit's file
  chooser), as PDF and Player.
- Markdown (X2, rec. a): the formatted text **beside** the source, both
  scrolling together, with the Preview toggle in the header; the preview
  uses Quick View's Markdown rendering (Qt's own; links open after a
  click, only local pictures).
- The place in each file (line, column) is remembered, as the Player
  remembers the time.

**Opening** (X3, rec. a): F3 and F4 on a text file open Panero Text,
ready to edit (Save turns on when something changes); a file the user
cannot change opens read only with a notice. Krusader's viewer stays
for "View as text" and the hex view (TXT-3). Quick View keeps showing
text and Markdown; its "Open in Text" continues at the same line. A
"Panero Text" menu entry and the default-program switch for text files
follow the F2 pattern (off by default).

**Saving** (X4, rec. a): always safe: written next to the file, flushed,
checked, then renamed over it in one step (`PaneroSafeWriter`; the
file's permissions, owner where possible, and links kept). The first
save in a session puts the version from before into the Trash, so
Panero's Undo (Ctrl+Z in the file manager, and the notice's Undo)
brings it back; later saves in the same session do not add copies.
Encoding and line endings stay as they were unless the user changes
them.

**After a crash** (X5, rec. a): Kate's recovery file is kept in Panero's
own data folder (`~/.local/share/panero/text-recovery`, readable by the
user only), never next to the file (no hidden files in the user's
folders, nothing written to network or cloud folders while typing).
After a crash Panero Text offers Recover or Discard when the file is
opened again.

**The administrator's files** (X6, rec. a): `/etc` and other files the
user cannot change open read only with a notice and "Edit as
Administrator…"; Save then asks for the password through the system's
prompt (polkit, KTextEditor's own helper
`org.kde.ktexteditor.katetextbuffer`, as Kate does). Panero itself never
runs as root for this.

**Kate's other features** (X7, rec. a): bookmarks, code folding, the
mini map, spelling, the vi mode, multiple cursors and the like are in
the right-click menu and under View ⌄ › More, not in the header; their
settings sit in Panero's Settings › Text. Kate's own menus and toolbars
are not shown.

**Limits (proposed without a question):** files over 50 MB open read
only with a note (editing them is slow in KTextEditor); a binary file
opens in Krusader's hex view; files on cloud drives load first (the
"Load" of Quick View); one window (as the Player, S2).

**Budgets:** a text file of 1 MB shown within 300 ms; typing never
waits for the disk; the tool's plugin is loaded only when used.

## 9. Measured budgets and checks (all phases)

- Start to window stays about 325 ms: tools and engines are plugins
  loaded on first use. Idle memory stays as today, measured with the
  budget script.
- **First content:**
  - Photos as today;
  - a PDF page within 300 ms;
  - video playing within 500 ms (local SSD);
  - a Quick View switch within 100 ms for cached kinds.
- **No GUI-thread I/O on slow paths:** the cloud freeze test from Phase
  22 is extended to each tool.
- **Every phase delivers:** unit tests for the data parts, a window test
  per new screen (the shared helper), screenshots in light and dark, the
  budget numbers in `dev/LOG.md`, and an owner test page with
  copy-paste commands.
