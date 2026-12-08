# Print Photos — plan (Phase 23)

> Sections 1–7 describe the first version (0.5.0~dev.1, a separate
> window). The owner rejected that design; §8 (D-052) was built in
> 0.5.0~dev.2 and §9 (D-053) is the current one, built in 0.5.0~dev.3.
> The rules in §2 (exact sizes, nothing resized silently, resolution,
> non-destructive) and the outputs in §3 still hold, except the margins
> (none of Panero's own) and the papers and sizes.

Owner request (2026-12-05): prepare photos for printing at home or for a
photo service, for beginners, with accurate physical sizes; one photo at a
chosen size with its crop, or several photos of different sizes (and
copies) on one sheet; print, PDF, or images for a photo service;
non-destructive; from the image viewer and the file manager. Idea
recorded earlier as "Prepare for print" (D-043, `dev/IMPROVEMENTS.md`).
No release (local test build only).

Measured on the owner's machine (HP Smart Tank 7300, CUPS): listing the
printers takes ~140 ms (so it runs in a worker); the printer offers 47
paper sizes, each also as "Borderless"; normal sizes have ~3 mm minimum
margins (8.39 pt), the Borderless ones 0.

## 1. What the user sees

**Name.** "Print…" — the usual word (owner, D-050 AW: use the typical
wording). Window title "Print Photos".

**Where.**
- Image viewer: the photo menu and `Ctrl+P`. With marked photos it
  offers "Print 3 Marked Photos…" too; otherwise the current photo.
- File manager: the file menu (right click) shows "Print…" when the
  selection contains photos (non-photos are left out, the window says
  so). No default shortcut (Krusader's `Ctrl+P` is Split File); the
  action is in the shortcut editor.

**One window, three parts** (like the print windows of common photo
apps, not a desktop-publishing tool):

```
┌ Print Photos ──────────────────────────────────────────────────────────┐
│ Photos               │            sheet preview           │ Print to   │
│ ┌──┐ beach.jpg       │   ┌───────────── A4 ────────────┐  │ [HP Smart▾]│
│ └──┘ [10 × 15 cm ▾]  │   │┌──────┐ ┌────┐              │  │ Paper      │
│      Copies [1]      │   ││      │ │    │  ┌──┐        │  │ [A4      ▾]│
│ ┌──┐ cat.png  ⚠      │   │└──────┘ └────┘  └──┘        │  │ ○ Portrait │
│ └──┘ [5 × 5 cm  ▾]   │   │                             │  │ ○ Landscape│
│ …                    │   └─────────────────────────────┘  │ Margins    │
│ [Add Photos…]        │  ◀ Sheet 1 of 1 ▶   ⟲ Fill/Fit ✂  │ Spacing    │
│                      │                                    │ ☑ Cut guides│
│ 3 photos on 1 sheet · all fit at full size     [Close] [Print…]        │
└────────────────────────────────────────────────────────────────────────┘
```

- **Photos (left):** each photo with a thumbnail, its print size
  (list below, plus Custom…), copies (1–99), and a quality mark when its
  resolution is low. Selecting a row selects its frame on the sheet.
- **Sheet (centre):** the paper to scale, the area the printer cannot
  print shaded, the photos in their frames, cut guides. More sheets when
  needed ("Sheet 1 of 2"). Click selects; dragging moves a photo
  (snapping to margins and neighbours); double-click (or the crop button)
  adjusts the crop: drag moves the photo inside its frame, the wheel or
  a slider zooms, Esc or Done ends. Bar under the sheet for the selected
  photo: turn the frame (portrait/landscape), Fill or Fit, Adjust Crop.
- **Output (right):** Print to (printers, PDF File, Images for a Photo
  Service), paper and orientation, Borderless (when the printer offers
  it), margins, spacing, cut guides, Arrange Again.
- **Status line and the main button** (Print… / Save PDF… / Save
  Images…): "3 photos on 1 sheet · all at full size"; problems in words
  with a way out (below).

**Sizes** (cm, shown in the frame's orientation, which follows the photo):
passport 3.5 × 4.5, 5 × 5, 9 × 13, 10 × 10, 10 × 15, 13 × 18, 15 × 20,
15 × 21, 20 × 25, 20 × 30, A6, A5, A4, "Fill the page", then 4 × 6 in,
5 × 7 in, 8 × 10 in, and Custom… (width × height in cm, mm or in, the
units already used by Resize).

**Papers:** with a printer, its own list (normal and Borderless), A4
first when it has it; for PDF and images: A4, A5, A6, A3, 10 × 15 cm,
13 × 18 cm, Letter, Legal, 4 × 6 in, 5 × 7 in, Custom….

## 2. Rules

- **Exact size.** A photo set to 10 × 15 cm is drawn as 100 × 150 mm on
  the page, never scaled to fit. The page of the PDF or print job is the
  paper size; positions are in millimetres from the paper's corner.
  For printers, CUPS is told not to scale (`print-scaling=none`); a
  test sheet with 10 cm rulers checks the printer.
- **Printable area.** Photos must lie inside the paper minus the
  printer's minimum margins (or the user's larger margins). Borderless
  paper has none.
- **Nothing is resized silently.** When a photo does not fit:
  - more photos than one sheet holds: more sheets (shown);
  - one photo larger than the printable area: the status says so and
    offers "Use Borderless" (if the printer has it), "Shrink to fit
    (19.8 × 28.5 cm)" (explicit; the size then reads "Custom") or a
    larger paper; Print stays disabled until it fits;
  - a photo moved partly outside the printable area or onto another:
    red outline, the status names it, "Arrange Again" fixes it.
- **Resolution.** Effective ppi = the crop's pixels ÷ the print size.
  Output at 300 ppi; photos with more pixels are reduced to 300 ppi, with
  fewer they are used as they are (no upscaling; the size stays exact).
  Under 150 ppi: "May look soft (120 ppi)"; under 100 ppi: "Will look
  blurry (80 ppi) — print it smaller". Shown on the photo and in its row.
- **Non-destructive.** Originals are only read. A saved edit (XMP
  recipe of the editor) is used: the photo prints as it is shown. The
  print crop is separate and kept only in the window. Settings (output,
  paper, margins, spacing, guides, last sizes) are remembered in
  `panerorc` group `Panero Print`.
- **Responsive.** Decoding, edits, scaling and writing run in workers
  (`PaneroRenderEngine` pool); painting on `QPrinter`/`QPdfWriter` in a
  worker is allowed by Qt. Previews use small decodes; full resolution
  only at output. The window shows progress and can be closed.
- **Colour.** sRGB (the decoder converts); JPEG exports carry the sRGB
  profile and the DPI of the print size.

## 3. Outputs

- **Printer:** the window chooses printer, paper and Borderless; Print…
  opens the system print dialog for quality, paper type and sheet
  copies. If the paper is changed there, the layout is rebuilt for it
  and the user is asked to check it and print again.
- **PDF:** one page per sheet at the paper size; default margins 5 mm
  (home printers cannot print to the edge). A note: print it at "Actual
  size" / 100 %.
- **Images for a photo service:** default "each photo as its own file":
  JPEG (quality 95), exact ratio and crop, 300 ppi (or the photo's own
  pixels if fewer, DPI set so the size is right), named
  `beach_10x15cm.jpg`; copies are ordered at the service, so one file
  per photo. Alternative "whole sheets as images" (one JPEG per sheet at
  300 ppi).

## 4. Arranging

Automatic by default: frames (rotated 90° when that packs better) are
placed with a MaxRects best-short-side-fit packer, largest first, with
the spacing between them, onto as many sheets as needed; the group is
centred in the printable area. Once the user drags a photo, the layout
is manual: later changes keep positions and mark conflicts;
"Arrange Again" packs everything again.

## 5. Code

New module `app/Print/` (rules of `dev/ARCHITECTURE.md` §6):
- `PrintData` (no widgets, unit-tested offscreen): `PaneroPrintSizes`
  (photo and paper presets), `PaneroPrintLayout` (items, sheets, packing,
  conflicts, ppi), `PaneroPrintRender` (prepare a photo: decode, recipe,
  crop, scale; paint a sheet on any QPainter in mm; write PDF, images,
  print job).
- `Print` (widgets): `PaneroPrintWindow`, `PaneroPrintSheetView`,
  the photo list.
- Links Qt5::PrintSupport, already a build dependency (KViewer). No new
  dependency.
- Hooks: viewer photo menu and Ctrl+P; panel context menu; a
  `print photos` action.

Tests: unit tests (sizes, packing, conflicts, ppi, mm mapping, PDF page
size); window test `gui-print-test.sh` (open from the panel and the
viewer, sizes, arrange, crop drag, PDF written; the PDF is measured with
`pdftoppm`: a 10 × 15 cm photo is 10 × 15 cm ± 0.3 mm; exported JPEG
pixel size and DPI); panel and viewer suites after the hooks.

## 6. Steps

1. [x] Data: sizes, layout and packing, unit tests.
2. [x] Render: prepare photo, paint sheet, PDF and images; accuracy test.
3. [x] Window: list, sheet view (select, move, crop), output panel,
       status and problems; printers in a worker; printing.
4. [x] Hooks in the viewer and file manager; remembered settings.
5. [x] Test sheet with rulers; user guide section; What's New.
6. [ ] Window test, full suites, local test build `0.5.0~dev.1`, owner
       page (checks with ready commands, open choices).

## 7. Choices for the owner (on the test page, recommendation built)

- C1 default crop: Fill the frame (recommended) or Fit with white bands.
- C2 position of the group: centred (recommended) or top-left (saves the
  rest of the sheet for later).
- C3 images for a photo service: each photo separately (recommended) or
  whole sheets.
- C4 a Print button in the viewer's header too, or menu and Ctrl+P only
  (recommended).
- C5 saving a layout to open again later: not now (recommended) or yes.

## 8. Redesign after the owner's feedback (2026-12-05, proposal)

The owner did not test 0.5.0~dev.1 in depth and asked for a redesign:
- printing belongs into the image viewer, fully integrated, not a hidden
  right-click entry and a separate window;
- adding photos must not open the system file dialog;
- after choosing a size, crop with zoom on a large photo (the crop on
  the small sheet shows too little);
- no margin around the photos (seen mostly with A4);
- real standard sizes: there is no 10.0 × 15.0 cm paper; presets only
  9 × 13, 10 × 15, 13 × 18, 15 × 20 at their real sizes, perhaps A4 and
  passport, plus a custom size.

Research:
- Metric photo names are inch sizes: 9 × 13 = 8.9 × 12.7 cm (3.5 × 5 in),
  10 × 15 = 10.2 × 15.2 (4 × 6), 13 × 18 = 12.7 × 17.8 (5 × 7), 15 × 20 =
  15.2 × 20.3 (6 × 8). Labs cut with ~1 mm tolerance. Sources:
  de.wikipedia "Bildformat", en.wikipedia "Photo print sizes", lab
  tables (Nennformat/Realformat).
- The margin came from Panero's own 5 mm default plus centring, on top of
  the printer's hardware edge (2.96 mm on the HP Smart Tank 7300).
- Borderless (Canon, Epson manuals): the image is enlarged slightly past
  the paper edges (overspray), so a sliver is cut off; photo paper is
  recommended. The HP offers a Borderless variant of every paper.
- Two 10 × 15 prints side by side need 203.2 mm; A4 minus the HP's edges
  leaves 204.1 mm, so they fit only without a gap.

Proposal (page https://claude.ai/artifact/NdZyzckNddyAeZVxGvkzh5):
- Print is a mode of the viewer like Edit: a header button next to Edit
  and Ctrl+P; the file manager's Print… opens the viewer in this mode.
  Header: Cancel, tabs Crop | Sheet, main button Print… (Save PDF… /
  Export… after the target).
- Crop tab: the current photo large behind a fixed frame of the print
  size; drag and zoom (slider, wheel); Fill the frame / Whole photo;
  size chips 9 × 13, 10 × 15, 13 × 18, 15 × 20, A4 page, Passport,
  Custom with the real size shown; orientation; copies; sharpness
  ("410 ppi, sharp"); "Use this size for all photos".
- Sheet tab: the paper large; printer edge shaded; Print to (printers,
  Save as PDF, Files for a photo lab); paper chips A4, 10 × 15, 13 × 18,
  A5, Letter, More…; Borderless automatic; spacing 0 mm with cut guides;
  test sheet.
- Photo strip: ✓ in the print, + to add, copies badge; marked photos
  start in the print; other folders through Panero (mark and Print…, or
  drop from a panel). No file dialog.
- No own margin; Borderless automatically only when a photo should fill
  the paper and the printer can.
- Kept from 0.5.0~dev.1: PrintData (packing, problems, ppi, output,
  CUPS options, test sheet) with new presets; the window and the sheet
  view are replaced.

Questions R1–R7 on the page; the answers become D-052.

**Decided (D-052, 2026-12-05):** all as proposed; the gap between photos
is 0 mm by default and can be changed.

**Built in 0.5.0~dev.2:**
- `ImageViewer/paneroprintmode.*` (`PaneroPrintMode`): the header bar
  (Close, Crop | Sheet, the main button), the panel (Crop: size chips,
  custom size, orientation, Fill/Whole photo, Zoom, copies, quality, Use
  This Size for All, Remove; Sheet: Print to, Each photo/Whole sheets,
  paper chips A4, 10 × 15, 13 × 18, A5, Letter, More…, orientation,
  Borderless when a photo fills the paper, gap, cut guides, Arrange Again,
  test sheet), the notice and status under both, printers and their
  papers in workers, previews (720 px for the sheet, 2560 px for the crop,
  the last 3 kept), PDF, images and printing. Settings `Panero Print`:
  Target, Paper, Landscape Paper, Gap, Cut Guides, Images As Sheets, Auto
  Borderless, Size (the last chosen size, for photos added later).
- `Print/paneroprintcropview.*`: the Crop tab (frame fixed, photo moved
  and zoomed behind it, at the pointer; only the visible part is scaled).
- `Print/paneroprintsheetview.*`: the in-sheet crop is gone; a
  double-click opens the Crop tab.
- The viewer: a `print` header command (Ctrl+P; in Print mode Ctrl+P is
  the main button), its own page next to the photo pages, the strip in
  print mode (`PaneroThumbStrip::setPrintMode`: ✓/+ badges top right,
  "2×", photos not in the print faded; Insert toggles), drops of local
  photos in Print mode, Esc leaves. Edit, Rotate, Trash and Full Screen
  are off while printing.
- The file manager's Print… opens the viewer on the first chosen photo
  and starts Print mode (`ListPanelFunc::openImageViewer(name, true)`);
  the panel's marks become the print.
- Presets: 9 × 13, 10 × 15, 13 × 18, 15 × 20 (inch sizes), A4 page,
  Passport; papers for PDF and files: A4, 10 × 15, 13 × 18 photo paper
  (inch sizes), A5, Letter, A6, A3, 15 × 20, Legal. Margin and gap 0.
  Lab-size files are named `photo_10x15.jpg`.
- Not built: a printer's Borderless cannot be tested without the owner's
  printer (the test runs without printers); the sheet is shown even when
  "Each photo" files are exported.

## 9. Print and Photo Sheet (D-053, built in 0.5.0~dev.3)

What the user sees:
- Two commands: **Print…** (Ctrl+P) and **Photo Sheet…** (Ctrl+Shift+P),
  in the viewer's header button (main part Print…, arrow menu both), its
  photo menu and the panel's right-click menu. Both are modes of the
  viewer: a header (Close, title, the accent button Print… / Save PDF… /
  Save JPEG…), the sheets in the middle, a panel on the right, the strip
  below.
- **Print…**: the photo shown, or each marked photo on its own paper
  (`PaneroPrintLayout::separatePhotos`; copies of a small size share one).
  One size, frame and number of copies for all (default "Fill the paper",
  key `page`). The paper turns with the first photo; photos stay upright
  (MaxRects turns them only where they do not fit upright). With one
  photo and nothing added by hand the print follows the photo shown.
  Targets: printers, PDF, JPEG files for a lab (each photo at its size).
  A link leads to Photo Sheet with the same photos.
- **Photo Sheet…**: targets "Sheets as JPEG Files" (first; one JPEG per
  sheet at 300 ppi, no edge, D-053 S5), printers, PDF. Sheet chips 10 × 15,
  13 × 18, 15 × 20, A4, More…; orientation; gap, cut guides, Arrange Again
  (a button, enabled after a move). The photo section edits the selected
  photo (size chips with "Whole sheet", fit, Crop…, copies, Remove). Every
  change of photos, sizes, copies or paper arranges the sheets again.
- **Crop step** (D-053 S3): Crop…, C, or a double-click on the sheet opens
  the photo on its own `PaneroImageCanvas` in crop mode (the level photo,
  the canvas straightens it and draws the frame, as Edit › Crop) with the
  shared `PaneroCropTools` (angle, rotate, flip, grid). The frame keeps the
  size's shape ("Whole photo": free). Header: Cancel, the title, zoom
  − Fit +, Done. Enter or a double-click in the frame is Done, Esc Cancel.
  Cropping adds the photo; another photo chosen in the strip keeps this
  crop and opens the next one.
- Strip badges (D-053 S4): + not in the print, hollow ✓ added, filled
  green ✓ cropped by the user. A photo taken out keeps its crop and (on a
  sheet) its size for the viewer's life (`m_memory`).
- Sheets (`PaneroPrintSheetView`): one under the other; the wheel scrolls,
  Ctrl+wheel zooms at the pointer; a "‹ Sheet N of M ›" bar; the selected
  photo has a frame only. "Print a test sheet" is gone.

Data: `PaneroPrintItem` has the print's own turns, flips, straighten and
`userCrop` (units of the turned photo, as `PaneroEditRecipe::crop`);
`crop()` adapts the user's frame to the size's shape keeping centre and
area; `recipe()` feeds `PaneroImageOps::geometry`, used by the output and
the sheet previews (cut again only when the crop changes).

Settings (`[Panero Print]`): Print: Target, Paper, Size, Fit, Custom
Width/Height, Auto Borderless; Photo Sheet: Sheet Target, Sheet Paper,
Sheet Landscape, Sheet Size, Gap, Cut Guides.

Tests: `paneroprinttest` (sizes, crops with turns, separate photos, JPEG
sheet without an edge); `gui-print-test.sh` (56 checks: both commands
from the viewer and the file menu, PDF measured at 300 dpi, the crop
step, JPEG files, the kiosk sheet, wheel and sheet bar, moving, Arrange
Again, sizes, Remove, settings, the window's grab band).

## 10. Fixes after the 0.5.0~dev.3 test (D-054, built in 0.5.0~dev.4)

- **Save popup** (`PaneroPrintSaveDialog`): Save PDF… and Save JPEG… ask
  for a name (suggested: "Photo sheet 10x15 2026-12-06" for sheets, the
  photo's name and size, or "Photos 10x15" for several, in Print) and a
  folder (the photos' folder or Pictures for slow drives, Pictures,
  Desktop, the last used, Other folder…). `PaneroPrintRender::plannedNames`
  gives "name.jpg" or "name 1.jpg", "name 2.jpg"…; `writeImages` writes
  exactly those names. Existing files: the popup asks before replacing
  them; on slow drives (no file access in the GUI thread, D-018) the
  worker keeps them and uses a free name instead.
- **Closing with unsaved work:** `PaneroPrintMode::unsaved()` is true for
  a Photo Sheet with photos, and in Print after a change by the user
  (size, fit, copies, crop, paper, photos added or removed); a save or a
  print clears it. Leaving the mode (Close, Esc) keeps the work for the
  viewer's session as before, so the question comes when the viewer
  closes: the mode is shown again (`resume()`), then Save… (the panel's
  own output, the window closes after it succeeded), Close Without Saving
  or Cancel.
- **Sizes in the crop step:** the chips, their detail and Custom's fields
  are one box that the crop panel borrows while it is open; a size chosen
  there reshapes the frame at once, and Cancel restores the sizes of all
  photos. Custom's fields are always shown, disabled until Custom is
  chosen; a click on them chooses Custom. Enter in a field applies it:
  the viewer's Enter shortcut (load a remote photo) is on only while a
  photo waits to be loaded.
- **Print button:** a click anywhere opens the menu (InstantPopup), the
  chevron measured as for a split button. Passport size reads "3.5 × 4.5".


## 11. Calibration before the merge (owner, 2026-12-06)

The owner's 0.5.0~dev.4 test passed (all 11 checks); before the merge into
`main` the printed sizes are measured.

- **Charts:** `dev/scripts/make-print-charts.py FOLDER` writes one PNG per
  size (9 × 13, 10 × 15, 13 × 18, 15 × 20 at 300 ppi; 3.5 × 4.5 at 20 px
  per mm; Custom 5 × 6 at 12 px per mm), each exactly the shape of its
  frame so nothing is cut. Printed at its size every mark is a real mm:
  a 0.5 mm black edge line, mm rulers from the top-left corner, a circle
  (must be round) and two bars of round lengths.
- **Measurements (owner, plain A4 on the HP, scale 100 %):** Print… at
  10 × 15, 3.5 × 4.5, Custom 5 × 6, 13 × 18, 15 × 20; a Photo Sheet with
  9 × 13, two 3.5 × 4.5 and 5 × 6; the chain 5 × 6 on a 10 × 15 sheet
  saved as JPEG, that JPEG printed at 10 × 15 on A4 (still 50 × 60 mm);
  the saved 10 × 15 JPEG in Photoshop (1200 × 1800 px, 300 ppi). Within
  ±1 mm counts as right. The same share off on every print points at
  printer scaling (Panero sets `print-scaling=none`).
- **Automatic:** `paneroprinttest calibrationChain` follows the chain in
  pixels (the 5 × 6 is 591 × 709 px in the 1200 × 1800 JPEG and 50 × 60 mm
  on A4); the window test measures a 10 × 15 in a saved PDF (±0.3 mm).
- **Lab size:** labs sell 10 × 15 on 4 × 6 in paper (CEWE's 10 series is
  10.2 × 15.2 cm, Epson's 4 × 6 paper 102 × 152 mm): the same as Panero's
  101.6 × 152.4 mm, 2:3, so a lab prints the file without cutting it to
  shape. Borderless lab prints are trimmed slightly at the edges.

## 12. Fixes after the calibration prints (D-058, built in 0.5.0~dev.5)

- **Landscape on printers:** `setUpPrinter()` always sets an upright
  `QPageLayout`; `print()` passes the portrait page width to `paintAll()`,
  which turns each landscape sheet (translate by the width, rotate 90°):
  sheet (x, y) lands at page (width − y, x). Unit test
  `landscapeOnUprightPage` prints to a PDF through `QPrinter` and checks
  the page is upright and the photo lies where the turn puts it.
- **Printer edge:** `paperFor()` raises the right and bottom minimum
  margins to `printerEdgeMm` (6 mm) unless borderless; `marginsMm()` turns
  them with a landscape sheet. Unit test `printerEdge`. The paper note
  reads "cannot print near the edges of the paper (shaded, up to … mm)".
- **Print's JPEG targets:** Print… lists JPEG Files for a Photo Lab and
  Sheets as JPEG Files. For lab files the Paper section shows only the
  note "No paper: …" with the file's pixel size; the chips are hidden.
  Window test: the note, the sheets target, the name "Photos 10x15 on
  A4", A4 JPEGs at 300 ppi. The geometry trace for the window test is now
  written after the panel's layout pass (a queued call), so positions are
  current after sections are shown or hidden.
