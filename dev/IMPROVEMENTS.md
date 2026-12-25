# Improvements and ideas

Things to improve later and new ideas, kept so they are not lost. Not
scheduled: when one is picked up, it moves into `dev/PLAN.md` as a phase
or fix round, and its decision goes into `dev/DECISIONS.md`. Add new items
at the end of their section with the date and where they came from.

## Still open after the tool family (owner's request, 2026-12-22)

Phase 31 (Panero Text) was the last phase of the master plan; fixes come
next, then these, in roughly this order. Each points to where it is
described.

1. **After the fixes of the full review** (all in 0.12.0~dev.3, D-071,
   D-072): a short second review of the fixed places, then the next public
   release from `main` (only the .deb).
2. **Qt 6 / KF6** (D-056, the owner: later): when Zorin ships KF6 (Zorin
   19, expected 2027) or a trigger fires; the steps are in `dev/PLAN.md`,
   "Qt 6 phase".
3. **Upstream Krusader fixes** still waiting: about 40 after 2.9.0
   (`dev/BACKPORTS.md`), and cfae74772 (F4 with an external editor on
   remote files), which D-060 put into Phase 30 and is not done.
4. **Other distributions and Windows:** Stage E (Fedora, Debian,
   openSUSE, Arch, from the beta plan) and a Windows round (the Windows
   build is behind since preview 13).
5. **Settings and first steps** (UX-7, UX-12–18 below): Krusader's
   Advanced pages folded into Panero's, "Coming from Krusader".
6. **Translations and accessibility:** a `.pot` file (German first if
   wanted) and a screen-reader round (Orca).
7. **Photos:** a Lightroom-like histogram (PH-10), wide-gamut editing
   (IV-3), Photo view in a panel (image-viewer plan M10), Create PDF at
   the photo's own size (D-061), noise reduction (D-036 Q9).
8. **File manager:** a download's checksum (FM-12), Find's time estimate
   before a long scan, copies in a background process (C1 b), phone
   copies through GIO if FUSE copies prove too slow (D-067).
9. **PDF and Player, future:** make a PDF smaller for e-mail (DOC-8), OCR
   (DOC-9), music tags (MED-5); EPUB/DjVu (DOC-10) and re-encoding (MED-6)
   stay with other programs.
10. **Panero Text, later:** a page in Panero's Settings if the editor's own
    settings prove hard to find, sessions (the files open at the last
    close), one Find field (Panero's and the editor's own bar are both
    there).
11. **1.0.0:** the user guide complete (the DocBook handbook still
    describes Krusader, its viewer and editor too, which are gone since
    D-069), the known problems in `dev/PLAN.md` closed. The owner asked on
    2026-12-25 when 1.0.0 comes; **the proposal, not decided:** no date but
    conditions. Other people have used a 0.5.x for a while and their reports
    are answered (0.4.0 had 3 downloads of its .deb); no known fault that
    loses files or crashes, and two releases in a row without a new one of
    that kind; the guide complete; the upstream fixes (item 3) taken over;
    from then on settings and files of an older version always work in a newer
    one. Windows and Qt 6 are no conditions.

## To improve

- **Histogram** (owner, 2026-12-03, D-043). It shows one brightness curve
  in 0.3.0. The red, green and blue version of `0.3.0~dev.5` was not good
  enough; a later version should look and read like the histograms in
  photo editors such as Lightroom and Photoshop. Start with screenshots of
  two or three options on an owner page. Code: `PaneroHistogram` in
  `app/ImageViewer/paneroeditorpanel.cpp`.

- **After the public beta (D-045 B26, review `dev/BETA-REVIEW-2026-12.md`
  section 12, P3):** Settings: fold the useful Advanced (Krusader) options
  into Panero's pages (UX-7); a "Coming from Krusader" key table in the
  guide (UX-12); a summary after the Krusader import (UX-14); teach the
  second panel in one-panel mode (UX-15); a notice when a folder is
  pinned (UX-17); a simpler search for beginners (UX-18); explain cloud
  states (local copy, uploading, confirmed) where they are shown (UXR-6);
  wide-gamut photos (Display P3, Adobe RGB) edited without clipping
  (IV-3, REVIEW-2026-12 M15); separate thread pools for I/O and image work
  and event-driven cloud polling (PF-2, M14, L5); translations: a `.pot`
  file and translators, German first if the owner wishes; an accessibility
  round with a screen reader (Orca).

- **Panero's own Open/Save dialog** (owner, 2026-12-04, D-048 F1 step 2):
  after the beta. Other applications' file dialogs come from the desktop
  portal (`org.freedesktop.impl.portal.FileChooser`); a Panero backend
  would show its panels there. Step 1, Panero as the default file manager,
  is in 0.4.0 (`app/panerodefaultfilemanager.*`). **Done** in Phase 30
  (FM-8) and D-069 (the look of Panero itself). Thumbnails, the
  list and a preview: D-070, 0.12.0~dev.3. Later, if wanted: VS Code
  and other Electron programs come by themselves when the distribution has
  version 4 of the portal (xdg-desktop-portal 1.19 or later: look again
  with Zorin 19).
- **Panero started twice** (2026-12-22, D-069): each has its own tabs, Undo
  and Activity, and the one closed last writes the settings. A cloud drive
  the first one has connected opens in the second too and stays with the
  first (it used to be taken away from it). If the owner wants several
  windows, one process with several windows is the way, not two processes.
- **Toolbar with text** (2026-12-04, D-048 T1): with "Text Beside Icons"
  every button shows its text (no mixing), so a 1260 px window hides the
  last buttons (Activity, Quick Settings, the menu) in the overflow. Keep
  those three in view, or shorten the texts.
- **Modern pop-up windows** (owner, 2026-12-04, dev.4 test): the Activity
  flyout and window and the delete question look modern; the other
  questions and small windows do not yet, for example the rename question
  when a copy meets a file of the same name and New Folder. Give them the
  same design (`app/Dialogs/panerodeletequestion.cpp` is the model).
- **"Show the other panel" easier to hit** (owner, 2026-12-04, dev.4
  test): the buttons for the second panel in one-panel mode are small and
  not easy to click, but they must not become large buttons that distract
  people who do not use them.

- **Left out of 0.12.0~dev.3 on purpose** (D-070, D-072, 2026-12-24):
  - **Large animations** (5-9): a GIF or WebP that is too large for memory is
    shown as a picture. It could be played from the disk, frame by frame.
  - **The open folder in Photos** (5-13): photos that another program adds or
    deletes are noticed when they are opened, not at once. A watch on the
    folder costs one of the computer's 128 file watchers.
  - **Folders without a file watcher** (1-9): when none of the 128 is free, KDE's
    library looks at the folder twice a second on the window's own thread.
  - **Names that are not UTF-8** (4-12, 8-17): Qt cannot find such files. Panero
    says so; opening, copying or renaming them needs file access without Qt.
  - **The user guide without a network** (10-18): the guide is a page on GitHub;
    it could come with the package and open in a window of Panero's.
  - **←/→ on a slider in Photos' Edit** (10-16): the keys show the next photo
    there too; a slider that has the keyboard could take them.
  - **rar, arj and ace** (1-16) get their password on the command line, where
    other users of the computer can read it while the packer runs.
  - A text file with a name of more than 245 bytes asks at its first save each
    time (3-24): there is no room for the hidden name beside it.

## To test

These wait for the owner's own files (PLAN, "Checks waiting for sample
files"):

- **Large camera photos** (T12, 24–100 MP): open quickly, 100% stays
  sharp, rotation saves within about a second, editing and saving work.
- **Own RAW photos** (T4, and HEIC, lossy WebP): rotating opens Edit; the
  edit is kept in the XMP file; Save a Copy writes a JPEG.

## Ideas

- **A cloud icon in the system tray** (owner, 2026-12-23, D-070): one
  Panero in the right part of Zorin's bar with the activity of all
  connected clouds, like OneDrive's icon in Windows, and a setting whether
  it starts with the computer. **Propose first (a page with options), do
  not build.** After 0.12.0~dev.3. What a first look at the code and the
  owner's computer says (nothing tried):
  - Zorin shows such icons through its own extension
    (`zorin-appindicator@zorinos.com`), Ubuntu and KDE have the same;
    plain GNOME (Fedora, Debian) shows none without an extension, so the
    Cloud button in the window has to stay.
  - Panero has a class for it already (`KStatusNotifierItem`, for
    "Minimize to tray", `app/krusader.cpp`). On GNOME a click can only open
    a menu there or a window of Panero's own, not a flyout at the icon on
    Wayland (a window cannot choose its place).
  - Panero already starts minimised for the dialogs' cloud service (D-069).
    To settle: a small process of its own that holds the connections and
    the uploads (they would then go on when the window is closed, which
    also answers 2-4), or the whole Panero hidden. The first is the better
    design and the larger work; it touches one Panero (Q1) and quitting
    with uploads (2-4).
  - Starting with the computer: a file in `~/.config/autostart`, off until
    the owner's setting says otherwise.
  - The owner's wish in more detail (2026-12-24): the icon stands for the
    clouds and the drives are "more or less always connected", with an option
    to have them connected or not. It only has to serve Panero, the owner's
    only file manager; no other file manager needs support. For the page: a
    switch for each drive (kept connected: at the start, after sleep and when
    the network is back; or only when opened, as today).
  - What exists: "Show and close to tray" (Settings, General) keeps Panero and
    its connected drives running when the window is closed. The icon there is
    Panero's, says nothing about the clouds, and after a start each drive
    still waits to be opened.
- **AppImage** (D-070 Q6: not in the next release): what has to be repaired
  before one is offered again is in the review, 9-3.
- **Prepare for print** (owner, 2026-12-03, D-043): get a photo ready for
  printing at common sizes (for example 10×15 cm, 13×18 cm, A4), with the
  crop ratio, the print resolution and the output size set together.
  Resize already has cm, mm and inches.
- **Clarity, Texture, Dehaze** (D-042, D-043 D3 = d): not wanted for now;
  kept here in case editing grows later.
- **Phone copies through GIO** (D-067, 2026-12-22): copying from a phone
  through `gio copy` instead of the FUSE path. Measured on the owner's
  phone (10 photos): FUSE 2.3 s, `gio copy` 1.3 s, KIO in a worker process
  3.0 s. Not built: with KIO's worker processes the window never waits,
  and a second copy engine (progress, Cancel, conflicts, Undo) is a large
  change for that gain. Pick it up if the owner finds large phone copies
  too slow.

- **Long term:** the tool family, formatted Markdown in Quick View and the
  Qt 6 switch are now approved and planned (D-055, D-056, `dev/PLAN.md`).
  A Windows round is still open.
- **What a Windows round needs** (2026-12-25; the decisions are asked on the page
  `win-decisions`, `dev/pages/win-decisions.json`; nothing is decided before the owner
  submits it):
  - **It compiles and starts.** Everything, with PDF, Player and Text, compiles and
    links (`dev/windows/cross-check.sh`), and in Wine the main window and the four
    tools open (`dev/windows/wine-check.sh`). The last build on a real Windows is from
    2026-11-28, the last Windows release is preview 13.
  - **To repair first, seen in Wine:**
    - **Saving:** replacing a file that is still open fails with error 32 (a sharing
      violation). It stops rotating, rating and editing photos, `PaneroSafeWriter`,
      the settings export and probably more. Close the staged file before
      `MoveFileEx`, everywhere.
    - "Replace Original is not available on Windows yet" in Photos: `PaneroSafeWriter`
      has a Windows part now, so the refusal can go.
    - **Paths:** `PaneroPaths::display` gives `\\C:\users\…` instead of `~`; F5 offers
      "~" as a new folder; the path bar shows "(C:) › /C › C: › Data".
    - The list of the Trash (duplicates, What Takes Space) knows only the Trash of
      Linux, not the Recycle Bin.
    - Files that only their owner may read (journal, resume list): Windows keeps the
      profile private itself; the tests must not ask for the rights of Linux.
  - **To write anew:** one Panero (`paneroinstance.cpp` uses D-Bus; a named pipe or
    `QLocalServer`), offering the tools under "Open with" and the button to Windows'
    settings, the Trim helper (`prctl`; a job object), printing without CUPS' options,
    unsaved work at a log-out (`WM_QUERYENDSESSION`).
  - **The package:** `package.sh` has to take the tools, `qpdf`, and the libraries they
    load. Measured: Panero 105 MiB of libraries, PDF 13, Text 4, Player 163 more. Switch
    the options `PANERO_QUICKVIEW_PDF`, `PANERO_PLAYER`, `PANERO_TEXT` on in
    `windows.yml`. `ktexteditor-qt5` and `kfilemetadata-qt5` 5.116 exist only as old
    files, like the 32 pinned ones: add them to `kf5-packages.sha256`. A copy of all of
    them is in `build/windows-check/packages/` on the owner's computer; move it to a
    safe place, because MSYS2 can remove them any day.
  - Clouds as D-020 decided (the providers' own folders). Not possible there: Panero's
    Open and Save dialog in other programs (the desktop portal).
  - CI and `dev/windows/vm.sh` build what is pushed, so the push comes first. The VM's
    access (`~/.config/panero-dev/vm.env`) is not on this computer.
- **From the product direction (D-055), not planned:** PH-10, a histogram
  like Lightroom's in Photos (option); FM-12, verifying a download's
  checksum (future). Their descriptions are in `dev/DIRECTION-2026-12.md`
  section 6. The DOC-, MED- and TXT- options are settled in round 2
  (D-057).

## Not planned

Rejected in the public beta review (D-045 B26), with the reason:

- F5 as Reload (Dolphin): F5/F6 copy and move are the commander
  convention; Ctrl+R reloads.
- Automatic previews of remote or cloud files in panels: D-018 and the
  cloud rule (read only what the user opens).
- A toolbar button per file type, a separate beginner settings system, a
  "Krusader compatible" preset: clutter, duplicated settings, hidden
  differences.
- Flatpak, Snap, a PPA or AUR for now: the KDE 5 Flatpak runtime is end of
  life; extra maintenance without a clear gain.
- Rewriting Krusader's DocBook handbook: the user guide replaces it.
- An updater inside Panero that downloads and installs: security and
  maintenance cost; the package and AppImage tools do this.
- Removing the Ext column or the function-key bar: proven commander
  features.

Not taken from the full review (D-070 E1; numbers in
`dev/REVIEW-2026-12-0.12-dev2.md`):

- 2-16 (cloud functions with two Paneros at once), 2-17 (a failed check of
  one's own Google client ID), 3-21 (an extra question when undoing an open
  text), 3-23 (hard links and the group are not kept by a save): rare, and
  more work than gain. For 3-23 one line in the specification says what is
  not kept.

Rejected in the product direction (D-055, D-056):

- Tags and colour labels (FM-7): "never needed, not in the future".
- Layers, brushes, healing, masks, panoramas, HDR, faces and maps in
  Photos (PH-11), editing the text of PDFs, and re-encoding videos (G2):
  these hand over to GIMP, darktable, digiKam, LibreOffice and Kdenlive.
- A fresh start from a newer Krusader: Panero merges upstream instead.
