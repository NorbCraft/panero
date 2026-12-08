# Improvements and ideas

Things to improve later and new ideas, kept so they are not lost. Not
scheduled: when one is picked up, it moves into `dev/PLAN.md` as a phase
or fix round, and its decision goes into `dev/DECISIONS.md`. Add new items
at the end of their section with the date and where they came from.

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
  is in 0.4.0 (`app/panerodefaultfilemanager.*`).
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

## To test

These wait for the owner's own files (PLAN, "Checks waiting for sample
files"):

- **Large camera photos** (T12, 24–100 MP): open quickly, 100% stays
  sharp, rotation saves within about a second, editing and saving work.
- **Own RAW photos** (T4, and HEIC, lossy WebP): rotating opens Edit; the
  edit is kept in the XMP file; Save a Copy writes a JPEG.

## Ideas

- **Prepare for print** (owner, 2026-12-03, D-043): get a photo ready for
  printing at common sizes (for example 10×15 cm, 13×18 cm, A4), with the
  crop ratio, the print resolution and the output size set together.
  Resize already has cm, mm and inches.
- **Clarity, Texture, Dehaze** (D-042, D-043 D3 = d): not wanted for now;
  kept here in case editing grows later.

- **Long term:** the tool family, formatted Markdown in Quick View and the
  Qt 6 switch are now approved and planned (D-055, D-056, `dev/PLAN.md`).
  A Windows round is still open.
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

Rejected in the product direction (D-055, D-056):

- Tags and colour labels (FM-7): "never needed, not in the future".
- Layers, brushes, healing, masks, panoramas, HDR, faces and maps in
  Photos (PH-11), editing the text of PDFs, and re-encoding videos (G2):
  these hand over to GIMP, darktable, digiKam, LibreOffice and Kdenlive.
- A fresh start from a newer Krusader: Panero merges upstream instead.
