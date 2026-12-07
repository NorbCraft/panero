<!--
SPDX-FileCopyrightText: 2026 Panero contributors
SPDX-License-Identifier: GPL-2.0-or-later
-->

# Panero product direction: research and proposals (December 2026)

Status: **planning complete 2026-12-07.** Round 1 → D-055 (A4 reopened),
round 1b → D-056, round 2 → D-057 (specification `dev/TOOLS-SPEC.md`,
master plan in `dev/PLAN.md`). This file is the record of the research
and the reasons. Round 1 was answered as recommended, with the owner's
additions and notes, except A4 (Qt 6), which the owner reopened. Section 9.4 measures the base question; the
round 1b page https://claude.ai/artifact/D6xgjj5js5knN6Fvjrz3te (db doc
`decisions/base-round1b`) asked it. It was answered as recommended
(D-056): merge upstream, switch to Qt 6 when Zorin has KF6, take
upstream's fixes now. The round 1 page is
https://claude.ai/artifact/Cmfon5x947Eav5HGCcVorP, db doc
`decisions/direction-round1`. Until D-056 is recorded, the proposals
below stand as written, and D-055 says what was approved. Round 2 then turns the approved direction into
functional specifications and mockups; the result is a master plan in
`dev/PLAN.md`. This file stays as the record of the research and the
reasoning. Once approved, its durable parts move into the authoritative
documents (`dev/STYLE.md`, `dev/ARCHITECTURE.md`, `dev/PLAN.md`,
`dev/IMPROVEMENTS.md`).

Labels used below: **Established** = already decided by the owner (with
the decision); **Proposal** = recommended here, waiting for an answer;
**Assumption** = the agent's reading, to be confirmed.

## 1. Summary

- **Panero should become a file manager with a small family of tools for
  the file in front of you:** Panero (the file manager), Panero Photos
  (today's image viewer, editor and print), Panero PDF, Panero Player
  (video and audio) and, later, Panero Text. Each opens on its own like
  the image viewer, and all of them share one design, one set of keys,
  one Undo and one Activity list.
- **Each tool finishes everyday jobs and stops where a job becomes a
  project.** Photos does global adjustments, crops, prints and batch
  conversions, not layers or retouching. PDF reads, prints, reorders,
  merges, fills and signs, but never edits a PDF's text. Player plays and
  trims, but never re-encodes or edits a timeline.
- **The value is in the connections:** phone → import → Photos → edit →
  print or share; scans or photos → PDF → sign → send; phone videos play
  in Photos and open in Player; Quick View continues in the tool at the
  same page or time.
- **A shared foundation comes first:** the viewer's header bar, strip,
  full screen, notices, Save popup, closing question, safe writing and
  file session become a tool kit that every tool uses.
- **Heavy engines are loaded only when used:** Poppler (already used),
  libmpv for playback, the qpdf program for page operations, Kate's
  editor component (already a dependency). Startup time and memory stay
  as they are for someone who never opens a PDF.
- **Stay on Qt 5 / KDE Frameworks 5 for now; write new code ready for
  Qt 6; port in one dedicated phase** when the primary system moves to a
  KF6 base (Zorin OS after 18, likely built on Ubuntu 26.04) or a target
  distribution drops KF5. Ubuntu 26.04 still ships KF5 as legacy packages,
  so nothing forces the port before 2027.
- **Order:** foundation and small wins → Panero PDF → Panero Player
  (with videos in Photos) → more photo work (import, convert and resize)
  → forms and signing, trimming → file-management additions (actions,
  duplicates, search) → Panero Text → the Qt 6 port.

## 2. Where Panero is

Panero started on 2026-11-17 from Krusader 2.8.1 (Qt 5, KF5) with 39
backported fixes (D-001, D-007). In three weeks it gained:

| Stage | What came | Decisions |
|---|---|---|
| Previews 1–13 | modern look and toolbar, commander input, cloud drives through a bundled rclone, drive buttons, Multi-Rename, Quick View, copy windows and Undo, one Settings window, a Windows build | D-008…D-022 |
| 0.1.x | Linux releases, combined Activity | D-023…D-033 |
| 0.2.0 / 0.3.0 | the image viewer redesigned, then the editor (tone model in linear light, crop and straighten, resize, sharpen, noise reduction) | D-034…D-044 |
| 0.4.0 public beta | first start, wording, delete safety, phones, Activity flyout, default file manager, AppImage, Wayland window | D-045…D-050 |
| 0.5.0 (in test) | Print… and Photo Sheet… in the viewer, Panero's Save popup | D-051…D-054 |

Size today: about 127,000 lines of C++, of which about 46,000 are Panero's
own (`panero*` files and the ImageViewer, QuickView, Print, Cloud
modules). The rest is Krusader's engine: panels, KIO file system layer,
jobs, archives, search, synchroniser, the F3/F4 viewer and its settings
pages.

What was redesigned and why (the lessons the next tools inherit):

- **The image viewer** was first built by another model and rejected
  (D-035). The redesign split it into a controller, a session without
  widgets, an edit session and a render engine (`dev/REVIEW-2026-12.md`
  §7), then went through six owner test rounds. That structure, with the
  data in libraries that are tested without a display, is the model.
- **Print Photos** was first a separate window with a system file dialog
  (0.5.0~dev.1). The owner rejected it as "not integrated" (D-052). It
  became a mode of the viewer with photos chosen in the strip, Edit's own
  crop and Panero's own Save popup (D-053, D-054).
- **Pop-up windows:** the delete question and the Activity flyout were
  praised as modern (D-049); older Krusader questions (rename on
  conflict, New Folder) were not (`dev/IMPROVEMENTS.md`).

## 3. What works, and the rules it gives

These rules come from the owner's decisions and corrections. They are
**Established**; the decision page shows them so the owner can correct the
reading. After round 1 they move into `dev/STYLE.md` as the rules for
every tool.

1. **Build into what exists.** A new function is a mode or panel of an
   existing view (Edit, Print, Photo Sheet), never a separate window
   opened from a menu (D-052; owner note in memory).
2. **Choose files inside Panero**: the strip, marks, a drop. No system
   file dialog to add content; the system's folder chooser only behind
   "Other folder…" (D-052, D-054).
3. **One header bar per tool**, grouped by what the user is doing
   (navigate · act on the file · view · change · details), labels
   optional, the primary action in the accent colour, groups separated by
   space (D-037, D-039, `dev/STYLE.md`).
4. **Modes with Cancel and Done.** Edit, the crop step, Print: Esc steps
   back one level at a time; Cancel sits next to Save (D-038, D-040,
   D-053).
5. **Notices over the content** with an action (Show, Undo) instead of
   message boxes (D-037, `dev/STYLE.md`).
6. **Panero's own pop-ups** in one design (delete question, Save popup,
   closing question) instead of the system's (D-048, D-054).
7. **Nothing is lost and nothing is faked.** Safe write sequence, the
   original to the Trash, one Undo for every change, success reported only
   after it happened, closing unsaved work asks (D-035, D-038, D-054).
8. **Real standards first.** Lab print sizes, Lightroom-like sliders and
   histogram, Windows and Files wording for Activity; researched before
   presets are chosen (D-042, D-050, D-052).
9. **Speed is measured.** Tone step 16 ms at 4K, 24 MP export 0.4 s,
   start to window about 325 ms; no file access on slow paths in the GUI
   thread (D-018); one photo fetched ahead.
10. **Sensible first choice, then remember the last one** (save choice,
    keep file date, strip in full screen) (D-036 Q5, D-040 S2, D-039).
11. **Same keys everywhere**, chosen to work on every keyboard layout
    (Ctrl+L/R, not Ctrl+[ ]): ←/→ previous/next, F/F11 full screen,
    middle click full screen, Esc steps back, Ctrl+Enter Show in Panero,
    Ctrl+P print, Ctrl+S save, Del to the Trash (D-038, D-039).
12. **Few controls, depth behind "Advanced" or a menu**: Save's Advanced,
    Settings' Advanced pages, the Print button's menu (D-038, D-054).
13. **State is visible**: hollow and filled strip badges, cloud shapes and
    colours, the cursor row, red marks (D-047, D-053).
14. **Plain words**: "Copying 3 items from Downloads to Documents", not
    technical paths; Title Case commands; US English (D-050, D-045).
15. **The wheel never changes a value by accident**: only a clicked
    slider or field takes it (D-042).

Rejected along the way (the owner's "no" list): separate feature windows;
system file dialogs for content; hidden margins or silent resizing;
checkerboards; double-click surprises; hover-wheel changes; literal
technical wording; Krusader-looking dialogs; an updater inside Panero;
Flatpak/Snap for now (D-045 B26).

**Assumptions** the agent made from the history (please correct on the
page): the owner uses Panero daily for photos (phone X300, HP Smart Tank
7300) and documents; values the Total Commander way of working (F-keys,
two panels, Multi-Rename); wants Panero to be the one place to open files
without switching programs; prefers a few complete functions to many
partial ones.

## 4. Product identity

**Proposal.** *Panero is a fast file manager with a family of practical
tools for the files you work with every day: photos, documents, video,
audio and text. Each tool finishes the everyday job and hands bigger
projects to specialist applications.*

Who it is for:

- **The owner first** (D-035): photos from the phone to the printer,
  documents, everyday file work, Total Commander habits.
- **Beginners coming from Windows or macOS**: Photos, PDF and Player
  behave like the Photos app, Preview and a media player, inside one
  file manager.
- **Experienced users**: the commander model, F-keys, marks,
  Multi-Rename, archives, remote and cloud drives; tools that open
  instantly from a panel and never leave the keyboard.

How it differs from what exists (research, section 12):

| Application | Strong at | What Panero takes, or does differently |
|---|---|---|
| Dolphin, Nautilus | integrated desktop file managers | Panero adds the twin-panel model and tools that open in place, on any desktop |
| Total Commander, Double Commander | F3 Lister, plugins, power features | the Lister idea becomes real tools with editing, not plugins with old dialogs |
| Directory Opus (Windows) | viewer pane, image converter, duplicate finder, metadata editing | duplicates, conversion presets and metadata columns, without the configuration depth |
| macOS Finder + Preview | Quick Actions (Convert Image, Create PDF, Trim) at the bottom of the preview; Preview for PDFs and images (pages, forms, signatures) | the closest model: actions for the file type in Quick View and the menus, one tool per kind of file |
| GNOME Papers, Showtime, Decibels; KDE Okular, Gwenview, Haruna | single-purpose viewers | Panero's tools share one window design, one Undo and the file manager's marks and folders |

What makes Panero different is the connection between the panels and the
tools: marks travel into the tools, results come back into the panels,
every long task appears in Activity, every change can be undone.

## 5. Workflows

Today's photo workflow is the model: browse → Quick View → mark → Photos
→ Edit → Print or Photo Sheet → PDF, JPEG or printer, without leaving
Panero. The tables show where the other workflows break today and what
would connect them. **Proposal** column items carry the IDs of section 6.

### 5.1 Photos

| Step | Today | Gap | Proposal |
|---|---|---|---|
| Get photos from the phone | phone as a drive (gvfs/KIO), copy by hand | which photos are new? folders by date? | PH-2 Import (new only, folders by date taken, Activity) |
| Cull | viewer: mark, Trash, Undo | videos of the same folder are skipped | PH-1 videos in Photos |
| Edit | Edit mode | one photo at a time | PH-9 apply an edit to many (option) |
| Rename | Multi-Rename | no date-taken token | PH-4 |
| Share | Save a Copy one by one | resizing and converting many photos (HEIC from iPhones) | PH-3 Convert & Resize |
| Print | Print…, Photo Sheet… | none | (done) |

### 5.2 Documents

| Step | Today | Gap | Proposal |
|---|---|---|---|
| Scan receipts with the phone | photos land in a folder | turning photos into one PDF | DOC-4 Create PDF from photos |
| Read | Quick View shows pages; F3 opens Krusader's viewer (KParts) or another program | no Panero window for documents | DOC-1 Panero PDF |
| Combine, reorder, extract | — | needs another program | DOC-3 page tools |
| Fill a form, sign | — | needs another program | DOC-5, DOC-6 |
| Print | system print through another program | Panero's print knows the printer and paper already | DOC-2 |

### 5.3 Video and audio

| Step | Today | Gap | Proposal |
|---|---|---|---|
| Watch | Quick View plays (Qt Multimedia, GStreamer); Enter opens another program | no full window, no subtitles, no resume | MED-1 Panero Player |
| Phone videos | skipped by the viewer | the camera folder mixes photos and videos | PH-1 |
| Keep a part | — | needs another program | MED-3 trim without re-encoding |
| A frame as a photo | — | — | MED-1 screenshot into Photos |

### 5.4 Text, Markdown, code

| Step | Today | Gap | Proposal |
|---|---|---|---|
| Look | Quick View with highlighting | Markdown shown as source | TXT-1 formatted Markdown |
| Edit | F4: Krusader's editor window with Kate's component | old window design, no Markdown preview | TXT-2 Panero Text |

### 5.5 Organize

| Step | Today | Gap | Proposal |
|---|---|---|---|
| Find | Krusader's search dialog (results can go to a panel) | complex for beginners (UX-18) | FM-2 search bar with type and date chips |
| Clean up | — | duplicates | FM-3 duplicate finder |
| Act on a type | context menu with generic actions | convert, create PDF, trim are elsewhere | FM-1 actions for the file type |
| Questions | delete question modern; rename conflict, New Folder old | inconsistency | FM-11 modern pop-ups |

### 5.6 Connections across all workflows

- **Quick View continues in the tool** at the same page or time (Enter or
  an "Open in …" button), and both use the same engine, so a file that
  plays in Quick View plays in Player.
- **Actions follow the file type** and appear in the same three places:
  the context menu, Quick View's footer and the tool's header (Finder's
  Quick Actions are the reference).
- **Marks travel**: marked photos start in Print, Photo Sheet, Convert &
  Resize and Create PDF; marked PDFs start in Combine.
- **Results come back**: a saved copy joins the strip or the panel and is
  selected, with Show in the notice (D-039 pattern).
- **Every long task is an Activity row** with Show and Undo: imports,
  batch conversions, merges, trims.

## 6. Candidate functions, evaluated

Effort: S = within one implementation session, M = one or two, L = three
to five, XL = more. Recommendation: **Plan** (into the master plan),
**Option** (the owner decides in round 2), **Future** (kept in
`dev/IMPROVEMENTS.md`), **No** (rejected, with the external application
that does it).

### 6.1 Photos (PH)

| ID | Function | Value | Effort | New dependency | Rec. |
|---|---|---|---|---|---|
| PH-1 | Videos in Photos: phone videos in the strip, played in place with simple controls; Open in Player | high | M (after MED-1) | — (Player's engine) | Plan |
| PH-2 | Import from phone, camera or card: only new photos and videos, folders by date taken, duplicates skipped, removal from the device only on request | high | M–L | — | Plan |
| PH-3 | Convert & Resize marked photos: format (JPEG, PNG, WebP; HEIC/RAW as input), long edge presets (e-mail, web, original), quality, remove location, names; output through the Save popup | high | M | — | Plan |
| PH-4 | Date taken in Multi-Rename (`2026-12-06 14.30.12`) | medium-high | S | — | Plan |
| PH-5 | Markup: arrows, boxes, text, highlighter, blur or pixelate an area, saved as a copy; shared with PDF notes | medium | M–L | — | Option |
| PH-6 | Slideshow in full screen (interval, order, videos included) | medium | S | — | Plan |
| PH-7 | Ratings or favourites (XMP Rating, readable by other programs), filter in the strip and a panel column | medium | M | — | Option |
| PH-8 | Similar photos (bursts) grouped to keep the best | medium | M–L | — | Future |
| PH-9 | Apply an edit to all marked photos (Paste exists for one) | medium | S–M | — | Option |
| PH-10 | Histogram like Lightroom's (IMPROVEMENTS) | low-medium | S–M | — | Option |
| PH-11 | Layers, brushes, healing, masks, background removal, panorama, HDR, faces, maps | — | XL | large | No → GIMP, darktable, digiKam |

### 6.2 Documents (DOC)

| ID | Function | Value | Effort | New dependency | Rec. |
|---|---|---|---|---|---|
| DOC-1 | Panero PDF: continuous pages, page strip, outline, search, zoom, rotate the view, remember the page, copy text, links, presentation in full screen | high | L | — (Poppler) | Plan |
| DOC-2 | Print a PDF with Panero's print (printer, paper, pages, copies, actual size or fit) | high | M | — | Plan |
| DOC-3 | Pages: rotate, delete, reorder by dragging, extract, insert from another PDF or photos, combine marked PDFs, split; saved safely with Undo | high | L | qpdf program | Plan |
| DOC-4 | Create PDF from marked photos (order, A4/Letter or photo size, margins, quality) | high | S–M | — (Print writes PDFs) | Plan |
| DOC-5 | Fill forms (AcroForm fields) and save | medium-high | M | — (Poppler) | Plan |
| DOC-6 | Sign: a signature drawn once or taken from a photo, placed on the page, flattened on save (a picture of a signature, not a certificate) | medium-high | M | — | Plan |
| DOC-7 | Highlights and notes | medium | M | — (Poppler) | Option |
| DOC-8 | Make a PDF smaller for e-mail (downscale its images) | medium | M–L | Ghostscript or own | Future |
| DOC-9 | Text recognition (OCR) for scans | medium | L | Tesseract | Future → OCRmyPDF |
| DOC-10 | EPUB, DjVu, comic archives, XPS | low-medium | M each | various | Future → Okular, Foliate |
| DOC-11 | Editing a PDF's text or layout, certified redaction, PDF/A, office documents | — | XL | — | No → LibreOffice, Okular, Xournal++ |

### 6.3 Video and audio (MED)

| ID | Function | Value | Effort | New dependency | Rec. |
|---|---|---|---|---|---|
| MED-1 | Panero Player: video and audio files, the folder as the playlist, resume where left, subtitles (same-name files found, tracks, size), audio tracks, speed, frame steps, chapters, full screen with the viewer's floating controls, screenshots into Photos, hardware decoding | high | L | libmpv | Plan |
| MED-2 | Quick View on the same engine; continue in Player at the same time | medium-high | M | — | Plan |
| MED-3 | Trim without re-encoding ("Save Clip…" as a copy, cut at the nearest key frame, shown before saving) | medium-high | M | — (FFmpeg comes with libmpv) | Plan |
| MED-4 | Audio: cover, tags, the folder in order without gaps | medium | S–M | — | Plan |
| MED-5 | Edit music tags, also many files from their names | low-medium | M | TagLib | Future |
| MED-6 | Convert or shrink video and audio (re-encoding) | medium | L | FFmpeg encoders | Future → HandBrake |
| MED-7 | Music library, streaming, podcasts, video editing | — | XL | — | No → Elisa, Rhythmbox, Kdenlive |

### 6.4 Text (TXT)

| ID | Function | Value | Effort | New dependency | Rec. |
|---|---|---|---|---|---|
| TXT-1 | Formatted Markdown in Quick View (Qt's own Markdown support) | medium-high | S | — | Plan |
| TXT-2 | Panero Text: Kate's editor component in Panero's tool window; highlighting, find and replace, encodings, line endings, Markdown preview beside the text, safe save with Undo, saving files that need administrator rights | medium | M–L | — (katepart is already required) | Plan (late) |
| TXT-3 | F3 and F4 open the matching Panero tool; Krusader's viewer window only for "View as text" and hex | medium | M | — | Round 2 |
| TXT-4 | Projects, Git, language servers, rich text | — | XL | — | No → Kate, VS Code |

### 6.5 File management (FM)

| ID | Function | Value | Effort | New dependency | Rec. |
|---|---|---|---|---|---|
| FM-1 | Actions for the file type in the context menu, Quick View's footer and the tool header (Rotate, Convert & Resize, Create PDF, Combine PDFs, Trim, Print, Extract) | high | M (grows with each tool) | — | Plan |
| FM-2 | Search bar: name or content, chips for type (Photos, Documents, Music, Videos), date (today, this week, this year) and size; results as a panel (mark, act, Undo); the old dialog stays under Advanced | high | L | — | Plan |
| FM-3 | Duplicate finder: size, then content; groups in a panel; "keep the newest / oldest / in this folder" marks the rest; Trash with Undo | high | M | — | Plan |
| FM-4 | Recent files and folders in the sidebar | medium | S | — | Option |
| FM-5 | Metadata columns and Info: duration, dimensions, pages, artist, album, camera; read in workers, never on slow paths | medium | M | KFileMetaData (KF5, in Ubuntu) | Option |
| FM-6 | "What takes space": Krusader's disk usage view redesigned | medium | M | — | Future |
| FM-7 | Tags and colour labels (the `user.xdg.tags` attribute Dolphin uses) | low-medium | M | — | Future |
| FM-8 | Panero as other applications' Open and Save dialog (desktop portal backend; IMPROVEMENTS step 2) | medium | L–XL | — | Future (risky: a fault breaks every application's dialog) |
| FM-9 | Copy a share link for files on OneDrive, Google Drive, Dropbox (rclone) | medium | S–M | — | Option |
| FM-10 | Send by e-mail with attachments, photos made smaller first (PH-3) | medium | S | — | Option |
| FM-11 | Modern pop-ups for the remaining questions (rename on conflict, New Folder, …) | medium (consistency) | M | — | Plan |
| FM-12 | Verify a download's checksum (paste the expected value) | low-medium | S | — | Future |

### 6.6 Shared (X)

| ID | Function | Rec. |
|---|---|---|
| X-1 | Tool kit (section 8.2) | Plan, first |
| X-2 | Tool service: open any tool on its own or from a panel, launcher entries, opt-in default switches | Plan |
| X-3 | Settings: one page per tool in the one Settings window | Plan |
| X-4 | Long tool tasks as Activity rows with Show and Undo | Plan |
| X-5 | Performance budgets checked by scripts (section 10) | Plan |
| X-6 | Windows: tools keep compiling (libmpv, Poppler, qpdf exist in MSYS2); a Windows round only on request | Established (2026-11-28) |

## 7. Boundaries per tool

| Tool | Does | Stops at | Hands off to (Open in …) |
|---|---|---|---|
| Panero Photos | view, cull, rotate, global light and colour, crop and straighten, resize, sharpen, noise, print, sheets, import, convert, (markup) | layers, local brushes, retouching, masks, catalogues with a database | GIMP, darktable, digiKam |
| Panero PDF | read, search, print, pages, combine, split, photos to PDF, forms, signature picture, (highlights) | changing text or layout, certificates, OCR, office formats | LibreOffice, Okular, OCRmyPDF |
| Panero Player | play files and folders, subtitles and tracks, speed, resume, screenshots, lossless trim | re-encoding, timelines, effects, libraries, streaming | HandBrake, Kdenlive, Elisa |
| Panero Text | open, edit and save text safely, highlighting, find and replace, Markdown preview | projects, version control, language servers, rich text | Kate, VS Code, LibreOffice |

Rule of thumb (**Proposal**): Panero does a job if most people do it with
that kind of file in a normal week, it finishes in one sitting, and it
needs no new concepts beyond the tool's own. Otherwise it offers "Open in"
the application the user already has (the desktop's choice for that type).

## 8. The tool family

### 8.1 What every tool shares

| Area | Shared | Today's source |
|---|---|---|
| Window | header bar with groups, labels optional; status line at the bottom; full screen with floating controls that hide after 2 s | `PaneroViewerToolbar`, `PaneroViewerChrome`, `PaneroImageViewer` |
| Files | the folder's files of the tool's kind with the panel's marks; previous/next; mark; Trash with Undo; Show in Panero; double-click back to Panero | `PaneroViewerSession`, `PaneroUndo` |
| Strip | thumbnails of the folder's files (pages for PDF, files for Player) with badges | `PaneroThumbStrip`, `PaneroThumbnailCache` |
| Feedback | notices over the content; Panero's pop-ups (questions, Save popup, closing unsaved work) | `paneroprintsavedialog`, `panerodeletequestion` |
| Writing | the safe write sequence, original to the Trash, Undo | `PaneroImageSave::commit()` |
| Long tasks | Activity rows | `PaneroActivity` |
| Desktop | own launcher entry, icon and app ID per tool, activation token forwarded, single instance through D-Bus | `paneroimageviewerservice`, `PaneroImageViewer::showViewer()` |
| Settings | a page per tool in the one Settings window, `Panero <Tool>` groups | `panerosettings` |
| Keys | the shared list in section 3, rule 11 | — |
| Tests | fixture generator, window-test helpers, screenshot script per tool | `harness/`, `dev/scripts/gui-*` |

### 8.2 Standalone tools

- Each tool has a launcher entry (`io.github.norbcraft.panero.<tool>`),
  its own icon and the file types it opens (so it appears in Open With).
- Started with a file: the tool opens it; started without one: Panero
  opens in the matching folder (Pictures, Documents, Videos or Music),
  as the image viewer does since D-037 N8.
- A running Panero takes the request (no second start, about instant); a
  tool started alone runs without the file manager until "Show in Panero".
- **Proposal:** making Panero's tools the defaults for their file types is
  a switch per tool in Settings › Desktop Integration (like the default
  file manager, D-048), offered once on the What's New page; nothing
  changes without the user's choice.

### 8.3 Quick View and the tools

- Quick View shows (fast, follows the cursor, read only); the tools work
  (edit, organize, print, save).
- Both use the same engine per kind of file, so formats and behaviour
  match.
- Quick View's footer shows the file's actions (FM-1) and "Open in …",
  which continues at the same page or time.

### 8.4 Names and icons

**Proposal:** short names that say what the tool is for: *Panero Photos*
(the image viewer, renamed: it now also edits, prints and will import),
*Panero PDF*, *Panero Player*, *Panero Text*. Icons: the Panero folder
shape without the gap, in a colour per tool, with the tool's symbol on
top, drawn like the image viewer's icon (teal). Proposed colours: PDF
crimson and coral, Player indigo and violet, Text amber and yellow.
Drafts: `dev/mockups/tool-icons/` (plain paths only, as D-041 requires).

## 9. Architecture and technology

### 9.1 Assessment

Strong and worth keeping:

- Krusader's engine (KIO file system, jobs, archives, search, synchroniser):
  mature and reliable; rewriting it would cost months and gain nothing.
- Panero's module pattern: a data library without widgets (unit-tested
  offscreen) and a widget library (`app/QuickView/`, `app/ImageViewer/`,
  `app/Print/`).
- The rules in `dev/ARCHITECTURE.md` §4: no GUI-thread I/O on slow paths,
  generation counters, KIO jobs with Undo, atomic verified writes.
- One process that hosts several windows with their own app IDs (the
  viewer sets its desktop ID per window), so tools open instantly from a
  panel and share Undo and Activity.
- 25 window-test scripts and a benchmark harness.

Weak for what comes next:

- **Everything loads at every start.** `panero` links Poppler, Qt
  Multimedia, Exiv2 and KSyntaxHighlighting (162 libraries), even when
  only a folder is shown. Adding libmpv the same way would make every
  start pay for the player.
- **The viewer's shell is tied to photos.** Header, strip, full screen and
  the D-Bus service are written for images; `paneroimageviewer.cpp` (1,640
  lines) and `paneroprintmode.cpp` (2,522 lines) are large.
- **`main.cpp` knows the image viewer by name** (its D-Bus object, its
  start path); a second tool would copy that code.
- **Krusader's F3/F4 window** (KParts) and several old dialogs do not
  match the design.
- **Qt 5 Multimedia** (GStreamer) plays less than users expect and is
  rewritten in Qt 6.

### 9.2 Proposals

- **A1 Tool kit (`app/ToolKit/`, before the first new tool).** Moves the
  shared parts of section 8.1 out of `ImageViewer` without visible change:
  `PaneroToolWindow` (header, status line, full screen, notices, closing
  question), `PaneroFileSession` (files of a kind, marks, Trash, Undo,
  Show in Panero), the strip, the Save popup, the safe writer, the
  identity and activation code. The image viewer is rebuilt on it first;
  its window tests prove nothing changed.
- **A2 Tool service.** One D-Bus object (`/Tools`, method
  `open(tool, urls, position, activationToken)`) replaces the viewer's own
  service; `panero --tool photos|pdf|player|text FILE…` replaces
  `--image-viewer` (kept as an alias). One registry of tools: name, file
  types, launcher entry, settings page.
- **A3 Engines as plugins loaded on first use.** Each tool's widget
  library and engine becomes a Qt plugin (`panero_pdf.so`,
  `panero_player.so`, …) loaded when the tool or its Quick View page first
  opens. The file manager's start and memory stay as today; a missing
  engine disables only its tool with a clear notice. Poppler and Qt
  Multimedia move out of the main program the same way.
- **A4 Engines.**
  - PDF: **Poppler** (already used by Quick View; reading, text, links,
    forms, annotations; exists for Qt 5 and Qt 6) for showing and filling.
    Page operations (combine, split, reorder, rotate, extract) through
    the **qpdf program** as a helper process, like rclone: content-
    preserving, Apache-2.0, in Ubuntu since long, no linking (so no
    licence mixing and a crash cannot take Panero down), bundled in the
    AppImage. Rejected: QtPdf (Qt 6 only, cannot save), MuPDF (AGPL).
  - Playback: **libmpv** (mpv's library; GPL-2.0-or-later as Ubuntu builds
    it; plays practically everything, subtitles, hardware decoding; used
    by KDE's Haruna and GNOME's Celluloid), drawn through its render API
    into a Qt OpenGL widget. Independent of the Qt version, so the Qt 6
    port does not touch it. Ubuntu 24.04: `libmpv2` 0.37 (universe).
    Rejected: Qt 5 Multimedia (limited, replaced in Qt 6), GStreamer
    directly (more code for less).
  - Text: **KTextEditor** (Kate's component), already required for F4.
  - Metadata (option FM-5): **KFileMetaData** (KF5 and KF6).
- **A5 Port-ready code.** New code avoids APIs Qt 6 removed (QRegExp,
  QTextCodec, QDesktopWidget, Qt 5 Multimedia, KRun) and builds with
  `QT_DISABLE_DEPRECATED_BEFORE=0x050F00` in its own targets.
- **A6 Tests and measurements per tool.** A fixture generator (PDFs with
  forms and outlines, short videos and audio with subtitles, made at test
  time from scripts, no binaries in Git), a window-test helper shared by
  the `gui-*` scripts, a screenshot script per tool, and a budget script
  (section 10).
- **Not recommended:** rewriting Krusader's engine; QML/Qt Quick for the
  tools (a second UI technology next to Widgets); separate programs per
  tool (slower opening from a panel, Undo and Activity across processes);
  web technology.

### 9.3 Qt 6 and KDE Frameworks 6

Facts (December 2026; sources in section 12):

- KF5 ended with 5.116 (2024); Qt 5.15's open-source line gets fixes only
  from distributions. Krusader upstream moved to Qt 6/KF6 with 2.9.0.
- **Ubuntu 24.04** (Zorin OS 18, Mint 22) has Qt 6.4 and **no KF6**.
- **Ubuntu 26.04 LTS** (April 2026) ships Qt 6.10 and KF6 6.24 and still
  keeps Qt 5.15 and KF5 5.116 as legacy packages, so Panero's .deb keeps
  working on systems built on it (Mint's next release, a later Zorin).
- Zorin OS 19 is not announced; community estimates put it in 2027 on
  Ubuntu 26.04. Debian plans to remove KF5 during the cycle after Debian
  13; Arch moved parts of Qt 5/KF5 to the AUR.
- MSYS2 ships current KF6 (6.28), while Panero's Windows build pins the
  last KF5 packages by checksum (D-015): Qt 6 would make Windows easier.
- Recent Qt 6 brings its own GNOME-style title bar for Wayland windows,
  which is the root of the title-bar and grab-edge work of D-052/D-053.

Effort: Krusader's half was ported upstream (v2.8.1..v2.9.0: 451 commits,
335 files under `app/`); Panero changed many of those files, so the port
is a careful merge plus Panero's own ~46,000 lines (mostly mechanical; the
Quick View player and Poppler-Qt5 are the larger spots, and both change
anyway with A3/A4). Estimate: one dedicated phase of several sessions with
a full test round.

Options:

| | Option | For | Against |
|---|---|---|---|
| a | **Stay on Qt 5/KF5, port-ready code, port in one phase when triggered** (the primary system moves to a KF6 base, or a target distribution drops KF5, or a needed feature exists only in Qt 6) | no packaging change for Zorin 18; tools built now on Qt-independent engines; the port happens once on a stable base | Qt 5 longer; the title-bar fix stays Panero's own |
| b | Port first, before the tools | new tools written once on Qt 6; maintained libraries | Zorin 18 has no KF6: the .deb would carry its own Qt 6 and KF6 (or AppImage only); weeks before any visible progress |
| c | Port at a fixed point, after the tools and before 1.0 | predictable | may come before the target systems are ready |

**Recommendation: a.** Triggers are checked at each phase end and recorded
in `dev/PLAN.md`.

### 9.4 The base, measured: Qt 6 and a newer Krusader (round 1b, 2026-12-07)

The owner reopened A4 in round 1 (D-055): port first, before the new
tools? Or start again from a newer Krusader (2.9, 2.10) that already runs
on Qt 6, reusing Panero's work where possible? This section answers with
measurements made on 2026-12-07. The questions are on a separate page
(round 1b), and the answers will become D-056.

**What exists upstream.** Krusader 2.9.0 (30 December 2024) is the only
Qt 6/KF6 release, and there is no 2.10 or release date yet. Upstream
`master` has 140 changes since 2.9.0. About 40 of them fix bugs that
Panero still has: crashes and use-after-free in bookmarks, gz/xz/bz2/tar,
deb, rpm and jar archives that do not open or cannot be searched, ISO
images that do not open, the descending sort comparator, and
middle-click closing two tabs. `master` requires Qt ≥ 6.5 and KF6 ≥ 6.7.
KF6 itself has required Qt 6.8 since Frameworks 6.20 (November 2025).

**Krusader's half of the port is small.** From v2.8.1 to v2.9.0, upstream
changed about 5,000 lines of code for Qt 6. On top of that came one
commit that reformatted every file with clang-format (25,000 lines,
listed in upstream's `.git-blame-ignore-revs`).

**Trial merge into Panero** (in a scratch worktree; no branch was changed):

| Merge | Conflicting files | Conflict points |
|---|---|---|
| v2.9.0, plain `git merge` | 227 (128 code, 99 translations) | — |
| v2.9.0, after formatting Panero's side the same way (clang-format 18 reproduces upstream's reformat for 56 of 60 sampled files) | 67 | 119 |
| upstream `master` today, same method | 77 | 198 |

The conflicts are in Krusader files that Panero changed: 158 files, with
6,800 lines added or changed. The largest are `panelfunc.cpp`,
`synchronizer.cpp`, `kractions.cpp`, `krfiletreeview.cpp` and
`krusader.cpp`. Panero's own modules (186 files, about 48,000 lines)
produce no merge conflicts. They need about 50 Qt 5-only spots changed:
text encodings (`QTextCodec`, 7), the Quick View player (Qt 5
Multimedia, 19, replaced by libmpv under A3 anyway), Poppler-Qt5 (8, a
renamed header and namespace), and a few input-event names. Panero has
392 commits since v2.8.1.

**Fresh start versus merge.** Starting again from Krusader 2.9 or
`master` gives the same Qt 6 Krusader that the merge gives. After that,
all of Panero's work would have to be applied again by hand: the 6,800
changed lines in Krusader files, the 48,000 lines of modules, the
packaging and the tests, without git's three-way help and without the
history. "Taking a newer Krusader" therefore means merging it. A fresh
start would cost many times more and gain nothing.

**What the primary system can run.** Zorin OS 18.1 (Ubuntu 24.04), as
checked on the build host with `apt-cache`, has Qt 6.4.2 and no KF6
packages at all. A Qt 6 Panero there would have to carry its own Qt
(6.8 or later) and about 25 KDE Frameworks. It would also need the KF6
versions of everything it uses through KIO and KParts: phones (MTP),
network folders (SFTP, SMB), thumbnails, the terminal panel (Konsole
part) and the text editor part (katepart). That is an estimated
100–200 MB more, and Panero would have to rebuild it for every Qt and
KDE security fix. Flatpak is not an option for a file manager: the
terminal panel would run inside the sandbox, packers and user actions
could not reach the system's programs, and root mode would be impossible.
Adding KDE neon's repository would replace parts of the system. Ubuntu
26.04 has Qt 6.10 and KF6 6.24 and still keeps Qt 5/KF5. It is also the
first Ubuntu LTS without an X11 session, and Qt 6 handles Wayland
clearly better than Qt 5. Zorin OS 19 has no date. Zorin 16, 17 and 18
came 16 to 20 months after their Ubuntu LTS, so Zorin 19 on 26.04 is
estimated for the second half of 2027.

**What staying on Qt 5 costs meanwhile.** Upstream fixes reach Panero
only by hand: about 40 in two years, each small. The port grows only
where new work touches Krusader files or uses Qt 5-only APIs; the rules
below keep both near zero. The work to port is therefore about the
same whether it is done now or in 2027.

**Rules until the switch** (proposal, part of the foundation phase):

1. New tools and features live in Panero's own modules. A Krusader file
   changes only where it has to, and every such change is listed in the
   phase record.
2. The code uses Qt 6-compatible APIs only. It builds with
   `QT_DISABLE_DEPRECATED_BEFORE=0x050F00`, and with KF5 deprecations off
   where KF6 removed the API. The 50 spots above are replaced in the
   foundation phase.
3. Engines do not depend on the Qt version: libmpv, the qpdf program,
   and Poppler, which has the same API under Qt 6.
4. Upstream's bug fixes that apply are taken over (cherry-picked and
   adapted) in the foundation phase, and then once per phase.
5. At each phase end, the triggers are checked and recorded in
   `dev/PLAN.md`:
   - the primary system offers KF6 (a Zorin OS 19 beta counts);
   - a distribution Panero targets drops KF5;
   - a needed function exists only in Qt 6;
   - a Wayland problem can only be solved with Qt 6.

**The port phase itself** (when triggered) has these steps:
1. Format Panero's Krusader files the way upstream does, then merge the
   newest upstream release or `master`.
2. Resolve 120–200 conflict points.
3. Change the build to Qt 6/KF6.
4. Fix Panero's remaining spots.
5. Change the packaging to depend on Ubuntu 26.04's KF6 packages, and
   switch the Windows build to MSYS2's current KF6.
6. Run every unit and window test, then do a full owner test build.

Estimate: one phase of three to five implementation sessions.

Options for round 1b:

| | Option | For | Against |
|---|---|---|---|
| B1a | **Merge upstream into Panero** (when the port happens) | keeps all of Panero's work, history and tests; only 119–198 points need a decision | — |
| B1b | Fresh start from Krusader 2.9/`master`, Panero's work applied again | none beyond the merge's result | Panero's work redone by hand |
| B2a | **Switch when the primary system has KF6 (expected Zorin OS 19, 2027) or a trigger fires; rules 1–5 until then** | native packages on every target, no own copy of Qt/KF6, port size stays as measured | Qt 5 on Zorin 18 until then; upstream fixes by hand |
| B2b | Port now, before the tools; Panero carries its own Qt 6 and KF6 on Zorin 18 | Qt 6 at once, upstream merges directly | +100–200 MB; Panero maintains a Qt/KDE stack; phone, network, terminal and editor parts must be bundled and tested; weeks before visible progress; the bundle is dropped again when Zorin moves to 26.04 |
| B2c | Port now on a side branch built and tested in an Ubuntu 26.04 container; ship when Zorin moves | proves the port early | two lines of development until 2027; every change merged twice |
| B3a | **Take upstream's applicable fixes now** (foundation phase), then each phase | crash and archive fixes reach the owner now | one small session now |
| B3b | Leave them for the port | no work now | known crashes stay until 2027 |

**Recommendation: B1a, B2a, B3a.**

## 10. Way of working for the implementation (preview of round 3)

- **One test build per phase** (a tool or a workflow), with one owner page
  of checks and ready-to-paste commands (D-048, memory). Inside a phase
  the agent builds, tests, takes screenshots, measures and fixes on its
  own.
- **The agent stops and asks only when:** an approved decision would have
  to change; an architectural conflict has no clear answer; a safety or
  reliability risk appears (data loss, a security question, a new
  dependency or licence); a product or UX question is not covered by the
  spec or the rules of section 3; a check needs the owner's hardware,
  files or taste (printing, phones, real documents).
- **Budgets** checked by a script on every phase end: start to window
  (today about 325 ms) and idle memory of the file manager unchanged
  within a small margin; a tool opens its first file within a target set
  in round 2; no GUI-thread file access on slow paths (the cloud-freeze
  test).
- Releases stay local until the owner says "release" (D-038).

## 11. Round 1 questions

Asked on the decision page (db doc `decisions/direction-round1`); the IDs
match the page.

- **G1** What Panero becomes: a file manager with a family of tools (a,
  recommended), everything inside the file manager window (b), photos
  only plus a better Quick View (c).
- **G2** How far tools go: everyday finish (a), viewers only (b), deeper
  (c).
- **G3** Names: Photos, PDF, Player, Text (a); generic names such as
  Image Viewer, PDF Viewer, Media Player, Text Editor (b).
- **G4** Icon family as drawn (a), other colours (b, note).
- **T1** Panero PDF scope: reading, print, pages, photos to PDF, then
  forms and signature (a); without forms and signature (b); reading and
  print only (c); no PDF tool (d).
- **T2** Panero Player: video and audio with trim (a), video only (b),
  not now (c).
- **T3** Videos in Photos: play in place (a), skip as now (b).
- **T4** Panero Text: Kate's component in Panero's window, late (a);
  formatted Markdown in Quick View only (b).
- **T5** Photos additions (several): PH-2, PH-3, PH-4, PH-6 recommended;
  PH-5, PH-7, PH-9, PH-8 optional.
- **T6** File-management additions (several): FM-1, FM-2, FM-3, FM-11
  recommended; FM-4, FM-5, FM-9, FM-10, FM-6, FM-7, FM-8 optional.
- **F1** Quick View and tools: same engines, actions, continue in place
  (a); as now (b).
- **F2** Defaults: opt-in switches (a), set on install (b), Open With
  only (c).
- **A1** One process with plugins loaded on first use (a), separate
  programs (b).
- **A2** Tool kit first (a), extract while building the PDF tool (b).
- **A3** Engines: Poppler + qpdf program, libmpv (a); Poppler and Qt
  Multimedia only, no page operations (b).
- **A4** Qt 6: section 9.3 options a, b, c.
- **O1** Order: foundation → PDF → Player → photo work → forms and trim →
  file management → Text (a); photo work first (b); Player before PDF (c).
- **O2** Owner tests: one build per phase with the stop rules of section
  10 (a); a build after each step (b); one build per two phases (c).

Round 2 then covers, per approved tool: the window and its modes, the
header's commands, the panel, the strip, the keys, F3/F4 (TXT-3), the
Quick View pages, the defaults, the file types, the settings, and
mockups made in the real build where the design is new.

## 12. Sources

- Ubuntu 26.04 / Kubuntu release notes (Qt 6.10.2, KF6 6.24, Qt 5.15.18
  and KF5 5.116 kept as legacy): https://kubuntu.org/news/kubuntu-26-04-release-notes/
- Zorin OS 19 status (not announced; community estimates):
  https://forum.zorin.com/t/zorin-os-19-and-future-plans/61665,
  https://betawiki.net/wiki/Zorin_OS
- Debian plan to remove KF5: http://www.mail-archive.com/debian-devel@lists.debian.org/msg390140.html
- Linux Mint on Ubuntu 26.04, release planned for Christmas 2026:
  https://linuxiac.com/linux-mint-targets-christmas-2026-for-next-major-release/
- Krusader 2.9.0 (Qt 6/KF6), D-007; upstream tags in this repository.
- MSYS2 KF6 packages: https://packages.msys2.org/package/mingw-w64-ucrt-x86_64-kio
- Qt's Adwaita decorations for Wayland: https://codebrowser.dev/qt6/qtwayland/src/plugins/decorations/adwaita/qwaylandadwaitadecoration.cpp.html
- libmpv render API and Qt examples: mpv `DOCS/client_api_examples`;
  KDE's mpvqt: https://lxr.kde.org/source/libraries/mpvqt/src/mpvrenderer.cpp;
  Haruna: https://apps.kde.org/haruna
- qpdf (Apache-2.0, page operations): https://qpdf.readthedocs.io/en/11.7/library.html,
  https://github.com/qpdf/qpdf
- Poppler Qt 6 API (forms, annotations): https://poppler.freedesktop.org/api/qt6/
- macOS Quick Actions (Convert Image, Create PDF, Trim in the preview
  pane): https://support.apple.com/guide/mac-help/mchl97ff9142/
- Directory Opus 13 (viewer pane, image converter presets, duplicate
  finder, metadata editing): https://betanews.com/2024/01/24/directory-opus-13-finally-released-unveils-facelift-and-dozens-of-further-improvements
- GNOME Papers, Showtime, Decibels: https://blogs.gnome.org/mcatanzaro/?p=10621
- Krusader 2.9.0 announcement: https://mail.kde.org/pipermail/kde-announce-apps/2025-January/005841.html
- KF6's Qt minimum (6.8 since Frameworks 6.20): https://kde.org/announcements/frameworks/6/6.20.0
- Zorin's release rhythm: https://help.zorin.com/docs/system-software/when-will-the-next-version-be-released/
- Section 9.4 measurements: `git fetch upstream` on 2026-12-07, trial merges
  with `git merge-tree` and in a scratch worktree, `git merge-file` with a
  clang-format 18 base (ECM's `clang-format.in`), `apt-cache policy` on
  Zorin OS 18.1.
- Ubuntu 24.04 packages checked on the build host with `apt-cache`:
  `libmpv2` 0.37.0 (universe), `libqpdf-dev` 11.9.0, `libpoppler-qt5-dev`
  24.02, `libkf5filemetadata3` 5.115, `libtag1v5` 1.13.
