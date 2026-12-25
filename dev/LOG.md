# Work log

Append newest entries at the bottom. Each entry: date, who/what agent, what was
done, outcome, next step.

Entries before the 2026-12-01 review (preview 1 to the 0.3.0 development
build) are in `dev/archive/LOG-history.md`.

## 2026-12-01 — Review since Preview 13 and viewer redesign plan (Claude Opus)

- Owner asked for a review of 0.1.1, 0.1.2 and the viewer/editor branches,
  a repository/documentation cleanup and a viewer redesign plan, and set
  seven development principles (recorded in `AGENTS.md`, D-035).
- Read the whole viewer/editor code and reviewed the file-manager changes
  for GUI-thread I/O, threading, file safety and desktop specifics. No
  GUI-thread blocking calls were added since Preview 13.
- Measured with the project's own `libImageViewerData.a` (RelWithDebInfo,
  16 threads): a straighten step takes 376 ms with a 1000 px preview base
  and 2,116 ms with the 2048 px base a maximized window gets on the
  owner's 3840×1600 display; a tone step 27 ms / 713 ms; a 24 MP export
  with straighten 14.2 s. Decoding a 24 MP JPEG: 46–120 ms (not the
  bottleneck).
- Confirmed that photos above 33.5 MP (45.4 MP, 48.8 MP tested) do not
  open (`MaxSourcePixels` in the decoder). The pinned viewer launcher
  exits with status 2 because it passes no file.
- Wrote `dev/REVIEW-2026-12.md` (findings by priority, retain/replace
  table, documentation structure, viewer architecture, UI proposal,
  phases, test strategy, questions Q1–Q13) and Phase 21 in `PLAN.md`.
  No product code changed. Next: owner decisions, then R1/V0.

## 2026-12-01 — Owner answers; R1 documentation restructure (Claude Opus)

- The owner approved the review plan with the answers recorded as D-036
  (Q7: background follows the theme; Q12: documentation only). The notes
  on Q5 ("keep the last time option") and Q8 ("opens panero") are
  interpreted in D-036 and listed in `dev/OPEN-QUESTIONS.md` for
  confirmation at the prototype stage (V2).
- Branch `feature/viewer-redesign` created from `feature/0.3.0-image-editor`.
- R1: completed plans, the original brief and handoff material moved to
  `dev/archive/` with `git mv` (licence and provenance paths updated). New
  `CONTRIBUTING.md`, `dev/ARCHITECTURE.md` and a short `dev/PLAN.md`
  (state, priorities, Phase 21, known problems, backlog). Decision status
  index in `dev/DECISIONS.md`. `AGENTS.md` now gives a reading order;
  `dev/ENVIRONMENT.md` describes only the machine and one-time setup.
- One dependency list: README and `bootstrap-host.sh` now read
  `dev/build-deps.txt` like CI (bootstrap had its own list without Exiv2,
  Poppler, syntax highlighting and Qt Multimedia).
- Deviations from REVIEW 6.3: `dev/TEST-REPORT.md` stays active (it is the
  living report and receives the V0 measurements); `dev/mockups/` stays
  because `dev/scripts/make-mockups.sh` reads its configurations. No local
  cleanup (Q12).
- Verified: `bash -n` on `bootstrap-host.sh`; `git grep` finds no active
  reference to the moved paths. Next: V0.

## 2026-12-01 — V0: large photos, prefetch reuse, HiDPI previews (Claude Opus)

- Decoder (C1): the 33.5 MP source limit is replaced by a 1 GiB budget for
  the decoded image. JPEG and SVG decode at reduced size, so their
  previews always fit; a full-resolution request that would exceed the
  budget gets the largest size that fits. Other codecs (PNG, TIFF, HEIC,
  …) decode every pixel even when asked for a scaled size, so their full
  size counts; Qt's PNG handler advertises ScaledSize but decodes fully,
  which is why `supportsOption()` is not used.
- Decoder (H5): a decode that is still running for a photo in the new
  selection is kept and its result used, instead of being discarded and
  queued again.
- Previews follow the photo area in device pixels (×devicePixelRatio),
  capped at 4096 px instead of 2048 px; after a resize the viewer fetches
  a sharper frame (200 ms debounce). The zoom check for loading full
  resolution includes the device pixel ratio. The editor keeps its former
  2048 px base until V4, so editing does not get slower.
- Harness: `--generate-large` (24/45/100 MP, orientation 6, Display P3,
  12-photo series) and `--bench`. Before/after numbers in
  `dev/TEST-REPORT.md`: 45 and 100 MP photos open; fast browsing needs one
  decode per photo (was 1.92) and waits 139 ms (was 257 ms).
- Two viewer window tests used `rg` (ripgrep), which is not installed on
  the development host; they now use `grep -E`.
- Verified: ctest 20/20 (decoder tests: camera-sized photo, budget,
  preview size, prefetch reuse); window tests gui-imageviewer, -panel,
  -open-with, -editor, gui-panel (63), gui-quickview (40), gui-date-taken.

## 2026-12-02 — V1 structure and V2 View mode prototypes (Claude Opus)

- V1 (no visible change): `PaneroViewerController` (app/) opens every
  viewer window for the panel and for Open With and owns deletion, marks,
  return to the panel, Show in Panero and Undo; the two copies in
  `panelfunc.cpp` and `paneroimageviewerservice.cpp` are gone.
  `PaneroViewerSession` (photo list, current, marks, pending delete,
  closest-photo order) and `PaneroEditSession` (recipe, undo history,
  dirty state) have no widgets and unit tests
  (`paneroviewersessiontest`). Edit previews run on
  `PaneroRenderEngine`'s own pool; the application-wide event filter is
  installed only while editing. Verified: ctest 21/21, all four viewer
  window tests unchanged, gui-panel 63, gui-quickview 40, gui-jobs 18,
  gui-date-taken; CI green on the pushed branch.
- V2 View mode prototypes in the real build. Settled parts in every
  layout: Fit ⇄ 100% zoom button with a menu (100% = one photo pixel per
  device pixel; Fit never enlarges beyond it), title `photo.jpg — Panero`,
  canvas on the theme's window colour, square rounded thumbnails without
  names, chevron above the strip, F/F11 full screen, toolbar options in
  the right-click menu, Crop inside Edit. A fitted photo no longer shows
  a one-pixel scroll bar. `PANERO_VIEWER_PROTOTYPE=labels|header|floating`
  selects a layout for the comparison only.
- Icons: Qt 5 does not recolour `-symbolic` icons, and Zorin's symbolic
  icons are dark grey in its dark variant too, so the viewer uses regular
  freedesktop names. Rotate, zoom, full screen, crop and chevron icons
  were added to the Panero Line set from lucide-static 0.460.0
  (`dev/scripts/make-line-icons.sh`, reproduces the existing icons byte
  for byte).
- Window tests: the viewer's X11 WM_NAME is the bare file name while
  _NET_WM_NAME carries "— Panero"; the patterns accept both. The toolbar
  options test right-clicks the toolbar.
- Screenshots: `dev/scripts/make-viewer-prototypes.sh` (Zorin's bundled
  wallpapers as photos, not committed). Decision page:
  https://claude.ai/artifact/PPr2tS6f8mMbMVfne1M4NS.
- Blocked: lossless JPEG rotation needs `libturbojpeg0-dev` (owner,
  sudo). Waiting for the owner's layout choice before V3.

## 2026-12-02 — V3 View mode, direct rotation, launcher and activation (Claude Opus)

- Owner answered the layout page (D-037): header bar; the save button
  remembers the last choice; the launcher without a photo opens Panero in
  Pictures; icons follow Panero's setting; buttons in a meaningful order;
  users must not have to download extra libraries. Sudo needs a password,
  so development packages come from `dev/scripts/local-sdk.sh` (unpacked
  into `build/sdk`, nothing installed); TurboJPEG is linked statically
  with hidden symbols, so the package gains no runtime dependency.
- Data layer: `PaneroImageSave::commit()` (fsync, unchanged check,
  permissions, `user.*` xattrs and ACL, one rename, folder fsync); Replace
  original copies the original to the Trash first (M5). `PaneroImageRotate`
  (TurboJPEG perfect transforms, Orientation-tag fallback, pixel-exact
  re-encode for PNG/BMP/TIFF/lossless WebP, Edit for the rest).
  `PaneroThumbnailCache` (freedesktop large thumbnails; QImageReader::text()
  cannot read keys with a colon, so the texts come from the decoded image).
- View mode: the header bar is the only layout (prototype code removed);
  groups Folder | Sorting | Title | Viewing | Changing | Details; settings
  in the new group `Image Viewer Header`; Edit is the accent button and
  reads Done while editing; notices over the photo replace the status bar;
  photo context menu with KFileItemActions Open With; full screen black
  with floating controls that hide after 2 s; strip keyed by path, shared
  cache, HiDPI pixmaps, off-screen requests skipped (M6). Rotation shows
  the turn at once, queues quick turns, waits before closing, and records
  each turn in `PaneroUndo` (new own-command entries); Undo is offered in
  panel windows too. The zoom button is text-only (the theme's zoom and
  full screen icons looked alike) and labels get no accelerators.
- N8/H3: `panero --image-viewer` without photos starts the file manager in
  Pictures. H8: the forwarding process reads DESKTOP_STARTUP_ID /
  XDG_ACTIVATION_TOKEN before QApplication (Qt's xcb plugin removes it)
  and calls `openImagesActivated`; the running instance applies it.
- Tests: ctest 22/22 (new `paneroimagerotatetest`); all viewer window
  tests incl. the new view and activation tests; numbers in
  `dev/TEST-REPORT.md`. The activation test runs `gnome-shell --x11` on a
  private Xvfb: a headless Wayland shell needs systemd user units for
  Xwayland, and it starts in the Activities overview (Escape leaves it).
  Running gnome-shell with the inherited environment loads Zorin's
  extensions; the test clears the environment. The document portal of
  such a session mounts `run/doc`, which the test unmounts.
- Version `0.2.0-dev.2` (below the installed `0.3.0~dev.1`, so installing
  the test package is a downgrade).
- Regression suites after V3: gui-panel 63/63, gui-quickview 40/40,
  gui-jobs 18/18. Two test-infrastructure problems found on the way:
  the Jobs and Quick View tests killed only the dbus-run-session wrapper,
  so every run left a session dbus-daemon (and fake-notifyd) behind, and
  the 12000-file copy finished before the Jobs test could pause it once
  the cache was warm (KIO also waits up to 25 s for the missing
  org.kde.kuiserver in the test session). Both scripts now stop their
  process tree by PID; the copy has 40000 files. Leftover `/tmp/panero-*`
  test folders from the stray daemons were removed.
- Bumping the version while window tests ran made dev-seed-config.sh
  seed a newer "Last Version Seen" than the staged binary, so What's New
  covered the windows: re-stage after changing the version.

## 2026-12-02 — V3.1: fixes from the owner's V3 test (0.2.0~dev.3)

- The owner tested 0.2.0~dev.2 and pasted the page summary (D-038). Built:
  Ctrl+L/Ctrl+R rotation (brackets need AltGr on German layouts);
  double-click and middle click switch full screen instead of closing the
  viewer (middle click: Settings › Mouse & keys, `Image Viewer/Middle
  Click Full Screen`); full screen in Edit (`setImmersive()` separates the
  window state from the black, chrome-less viewing layout); a status line
  with the name and details instead of the header title, and a movable
  `space` item in the header (saved `title` entries are mapped to it);
  labels Previous, Next, Trash; one save window (`askSave()`) replacing
  the Unsaved Edits prompt and the old save dialog, with a file dialog for
  copies, 100% quality, metadata kept, Advanced, the last choice as the
  default (`Image Viewer/Save Choice`, N5) and `Source::replaceReason`.
  The output resize left the save path; resizing moves into Edit (V4).
- `release.yml` no longer runs on tag pushes: test builds get tags
  (`vX.Y.Z-dev.N`) and nothing is published until the owner runs the
  workflow with *publish* (D-038, CONTRIBUTING §6). Earlier commits still
  carry the old trigger, so tags must only go on commits from 2aefc9950 on
  (tagging 0.2.0~dev.2 afterwards would publish it).
- Window tests: view 10/10 (double-click enters full screen, middle click
  leaves, Edit stays in full screen), editor 10/10 with the CR2/HEIC
  fixtures (save window, Save a Copy through the GTK file dialog, Replace,
  remembered default); imageviewer, panel and open-with tests pass;
  ctest 22/22. `make-viewer-screenshots.sh` also shoots the save window.
- Package `0.2.0~dev.3` built from 2aefc9950: 21/21 tests in the build,
  lintian clean, test-deb 118/0/1. Owner page:
  https://claude.ai/artifact/N2gSZNniBxUwF8qQrEovcy (db doc
  `decisions/viewer-v3-1-test`). The tag `v0.2.0-dev.3` waits for the
  owner's D3 answer (tags are never removed once pushed).

## 2026-12-02 — V3.2 fixes from the owner's V3.1 test (Claude Opus)

- Owner results for `0.2.0~dev.3` in D-039. Tagged `v0.2.0-dev.3` on
  2aefc9950 (D3 = a) and pushed the tag; it publishes nothing.
- Code (763105143): double-click goes back to Panero (canvas signals
  `photoDoubleClicked`/`middleClicked`, `returnToPanero()`; the panel's
  `returnToPanel` raises the main window); saved copies join the session
  (`PaneroViewerSession::insertAfter`, unit test) and the strip with a
  *Show* notice; `PaneroHeaderButton` (Edit accent, Zoom with an inner
  chevron, own pencil/magnifier symbols, follows the bar's text position),
  `PaneroFlatButton` for floating controls, `paneroUniformIcon` for equal
  label positions; full screen strip state and chevron, expandable bar
  built from `PaneroViewerToolbar::visibleCommands()`.
- A crash at close (a `destroyed` lambda touching members during
  `~QWidget`) was caught by the view test and fixed before the commit.
- Tests: view 10/10, open-with 6/6 (new: double-click back to Panero),
  editor 11/11 with CR2/HEIC fixtures (new: saved copy in the strip),
  panel 16/16, gui-imageviewer-test, viewer unit tests 5/5.
- Usage (owner question): `dev/LOG.md` before the review moved to
  `dev/archive/LOG-history.md` (1461 → ~220 lines); `AGENTS.md` asks for
  the decision index and the latest log entries only.
- Next: package `0.2.0~dev.4`, then the V4 editor prototypes; one page
  for the owner with both.

## 2026-12-02 — V4 editor core, first part (Claude Opus)

- Package `0.2.0~dev.4` built from f13cf56e7 (lintian clean); the first
  test-deb run failed only on a DNS outage in the remove scenario
  (archive.ubuntu.com unresolvable), rerun separately.
- 4fa447a53: tone model v2 in linear light (`PaneroImageOps::applyTone`:
  LUTs for sRGB↔linear and the light curve, white balance as linear gains,
  hue-preserving gamut handling, exposure shoulder that reaches white,
  monotonic Highlights/Shadows bumps x(1−x)³ / x³(1−x)); recipe v2 with
  `resizeWidth` instead of a fixed size, XMP recipe version 2 (v1 read and
  migrated); `PaneroImageOps::geometry()` + cached geometry in
  `PaneroEditPreview`; parallel orient/resample/tone (raw row pointers,
  `QImage::scanLine` is not thread-safe); 64 MP editor limit.
- New `paneroeditwidgets.{h,cpp}` (PaneroSlider, PaneroChip,
  PaneroSegmented, section titles) and a rewritten `PaneroEditorPanel`
  (Adjust/Crop/Resize, dock on the right); edit header layouts A/B/C via
  `PANERO_EDIT_LAYOUT`; Edit stays open on the next photo (the resume flag
  is set before `openPhoto`, which can show a prefetched photo at once).
- Tests: unit 22/22 (new `toneModel`, v1 sidecar migration), editor
  window test 12/12 (new: Edit on the next photo), view 10/10. Bench
  numbers in PLAN.
- Next: prototype screenshots and one page for the owner (dev.4 checks,
  editor layout choice, Advanced save options); then the crop tool rework.

## 2026-12-02 — Owner page for 0.3.0~dev.2 (Claude Opus)

- Version 0.3.0-dev.2 (3b81bbf7e; What's New order fixed in c1ab91abe
  after the package build's `PaneroWhatsNewTest` caught it). Tagged
  `v0.2.0-dev.4` on f13cf56e7.
- Window tests on the final code: view 10, open-with 6, editor 12, panel
  19, settings 17 (64 checks), gui-imageviewer-test (its cleanup now
  retries once: Xvfb can still write Mesa's shader cache into the
  profile while it exits, which failed `rm -rf` under load).
- Owner page https://claude.ai/artifact/2dUjm8c1eabvNtfoNB4Mo7 (db doc
  `decisions/viewer-v3-2-editor`), made from the new template
  `dev/pages/owner-test-page.html` (CONTRIBUTING §7).
- Package `0.3.0~dev.2` rebuilt from e12489ad1 after test-deb flagged the
  metainfo release order (appstreamcli: releases-not-in-order); now
  test-deb 118/0/1, lintian without E/W; tagged `v0.3.0-dev.2`. CI green
  on e12489ad1.
- Next session: the owner's answers on the page, then the crop tool rework
  (H2) in the chosen layout; remove the other two layouts.

## 2026-12-02 — File manager product review

- Added [the five-profile usability review](UX-REVIEW-2026-12.md) and two
  cropped screenshots from the staged 0.3.0-dev.2 file manager.
- Private Xvfb sessions and disposable profiles verified one-panel clipboard
  copy, marked F5 copy, batch rename and Undo, search, folder comparison and
  grouped bookmark migration. Panel suite 63/63. Local text previews reached
  the text page in a median of 152 ms across ten cursor moves.
- P1 candidates cover first start, selection targets, search result names
  and failure handling. Live providers, SFTP write-back and desktop
  accessibility still need direct checks. Recommendations await planning.

## 2026-12-02 — 0.2.0, crop tool, the owner's 0.3.0~dev.2 findings (Claude Opus)

- Owner results for `0.3.0~dev.2` read from the page's db doc
  `decisions/viewer-v3-2-editor`; recorded as D-040 (L1 = B, S1 = a, S2
  per the owner's note: keep-file-date option, remembered; V1 = a).
- 0.2.0: branch `release/0.2.0` from `v0.2.0-dev.4`, commit f81bd1563
  (version, one What's New section, metainfo with `~dev` spelling so
  AppStream sorts 0.2.0 after its test builds, changelog, release notes,
  README), tag `v0.2.0`, package `dist/panero_0.2.0-1_amd64.deb` built
  from the tag (tests in the build pass, lintian 0 E/W), test-deb 118/0/1
  with the 0.1.2 upgrade. Merged into `feature/viewer-redesign`. Not
  published; tags not pushed yet.
- d318a08c5 crop tool (H2): `PaneroEditRecipe::crop` is now in units of
  the turned photo (was: of the largest level frame); new
  `PaneroImageOps::orientedSize/canvasArea/cropInside/fitInside/
  largestCrop/limitCrop/cropArea`; `geometrySize` is gone. The crop
  canvas renders the whole straightened photo with transparent corners;
  `PaneroCropFrame` drives the canvas (handles, cursors, limits by
  bisection along the drag, size label, `ui: crop frame` trace).
  `PaneroEditSession::revertTo` lets Esc forget the tool's steps.
  Pasting an uncropped edit onto another shape stays uncropped (caught
  by the editor window test).
- Same commit: layout B only, Cancel next to Save, Compare (hold or
  click, label on the photo), folding histogram, Percent with one Scale
  field, copies in other folders stay out of the strip, the full screen
  strip is placed in the layout below the photo (`placeStrip()`),
  Advanced: remove GPS (EXIF GPS IFD, `Xmp.exif.GPS*`), keep file date
  (set on the staged file before the rename). a417ec308: flat icons.
- Tests: unit 12/12 (new `cropStaysOnTurnedPhoto`, GPS and file date in
  `keepsMetadataAndOriginal`); window tests on the staged build: editor
  11/11 (new crop step), view 10/10 (strip stays below the photo when the
  controls hide), open-with 6/6, panel 19/19, gui-imageviewer-test (499
  decoded, 0 unexpected errors). Remember to re-stage
  (`DESTDIR=$PWD/build/stage cmake --install build`) before window tests.
- `make-viewer-screenshots.sh` now also shoots Edit, Compare, the crop
  tool (straightened, frame dragged), Resize in percent, the save window
  with Advanced and the full screen strip; `ANGLE_AT`, `RESIZE_AT` and
  `ADVANCED_AT` give the control positions at 1440×900.
- A parallel session (file manager usability review) edits PLAN and LOG
  in the same working tree; only this session's lines were committed.
- Package `0.3.0~dev.3` from ffbe1af7f (tests in the build pass, lintian
  0 E/W, test-deb 118/0/1), tag `v0.3.0-dev.3`. ctest locally: all pass
  except `appstreamtest`, which validates the system's installed
  `/usr/share/metainfo` copy (from the owner's 0.3.0~dev.2 package), not
  the build; the staged file validates.
- Owner page https://claude.ai/artifact/P2fjLRukH9tVoStufVvwfo (db doc
  `decisions/viewer-v4-crop`); the template's summary heading is now the
  data constant `SUMMARY_TITLE`.
- Next session: read the owner's answers, record them, then V5 (Auto,
  adjusting under the histogram as chosen in H1, Vibrance, Sharpen).

## 2026-12-02 — V5 and the owner's 0.3.0~dev.3 findings (Claude Opus)

- Owner results from db doc `decisions/viewer-v4-crop` recorded as D-041
  (H1 = a handles, A1 = b two Auto buttons, I2 = b no split).
- 1a51e8cce: in the crop tool the preview renders the level turned photo
  (`previewRecipe(crop)`: no straighten, full crop, no resize) and the
  canvas rotates it in `paintEvent`; `startPreview` skips a render when
  the shown recipe, crop flag, limit and base are unchanged, and
  `updateCropFrame()` waits for the level photo before showing the frame.
  The editor window test checks that dragging the frame renders nothing
  (`ui: edit preview shown` trace).
- `PaneroImageOps::autoLight/autoColour` (bisection on the real tone
  model over a 256 px copy; grey world inverted from `applyTone`'s
  gains) run in a `QFutureWatcher` in the panel; `applySharpen` (3×3
  unsharp mask, parallel rows) in export and preview; recipe v4 (22
  values). `PaneroHistogram` draws and drags the three handles.
- Rotation and Replace with "keep file date" set the original time + 1 s
  on the staged file before the commit (thumbnail caches compare
  modification times; rsync compares time and size).
- Taskbar icon: Qt's SVG renderer ignores `clip-path`/`mask` (checked
  with a small QImageReader program); icons are plain paths now, and the
  viewer installs PNG sizes (`render-icons.sh`, CMake loop).
- Tests: unit 21/21 suites (new `autoAndSharpen`; rotation keeps the
  date; sidecar v4 round trip); editor 11/11 and view 10/10 window tests.
  Also open-with 6/6, panel 19/19, gui-imageviewer-test (0 unexpected
  errors).
- Package `0.3.0~dev.4` from e46aa22ee (lintian 0 E/W, test-deb 118/0/1),
  tag `v0.3.0-dev.4`. Owner page
  https://claude.ai/artifact/XisHNcxvjJTwF4LECQG3TG (db doc
  `decisions/viewer-v5-auto`).
- Not pushed: the push of branches and tags was refused by the session's
  permission check; `feature/viewer-redesign`, `release/0.2.0` and the
  tags `v0.2.0`, `v0.3.0-dev.3`, `v0.3.0-dev.4` are local only.
- Next session: the owner's answers (R2 date, N1 next step), then per N1
  the tiled export above 64 MP and V6, or more editing.

## 2026-12-02 — V5.1: the owner's 0.3.0~dev.4 findings, saves above 64 MP (Claude Opus)

- Owner results from db doc `decisions/viewer-v5-auto` recorded as D-042
  (R2 = a, N1 = a: finish 0.3.0).
- 7c3fa027c: `PaneroImageOps::render()` saves above 64 MP in bands of 512
  rows (18-row overlap for the colour blur, bilateral and sharpen); the
  `SourceView` in `orient()` reads RGB32/ARGB32(premultiplied)/RGBA64
  directly, so `geometry()` no longer copies the whole photo to 16 bits.
  Unit test `bandsMatchWholePhoto` (7-row bands, ≤1 level). Bench on
  `build/fixtures-large/photo-100mp.jpg`: export 2.1 s, process peak RSS
  0.87 GB (`/usr/bin/time -v`, decode included).
- `applyNoise` (5×5 bilateral on Rec. 709 luminance with a range LUT,
  two box blurs of the colour differences) in the cached pre-tone stage
  (`sameGeometry` includes it); recipe v5 (24 values).
- RGB histogram (additive on a dark field); `paneroStyleField()`; panel
  event filter sends the wheel of unfocused fields and lists to the
  scroll area; `PaneroSlider::wheelEvent` needs focus. Canvas `zoomAt()`
  for Ctrl+wheel in every mode, `zoomBy()` around the view's middle;
  edit header zoom (−, `createZoomButton`, +); the edit preview limit is
  6144 px when not fitted (`zoomChanged` re-renders once per limit).
- Tests: unit 21/21 suites (15 edit test functions); editor 11/11, view
  10/10 window tests. Screenshot script: `CUSTOM_AT`, Resize at x 926.
- Draft release notes `dev/release-notes/v0.3.0.md` for V6.
- Window tests on the final code: open-with 6/6, panel 19/19,
  gui-imageviewer-test (0 unexpected errors).
- Package `0.3.0~dev.5` from 2bc307ff7 (lintian 0 E/W, test-deb 118/0/1),
  tag `v0.3.0-dev.5`. Owner page
  https://claude.ai/artifact/Ri1aNjNo5StoujNtCjftL9 (db doc
  `decisions/viewer-v5-1-candidate`).
- Still not pushed (the session's permission check refused the push):
  branches `feature/viewer-redesign`, `release/0.2.0`; tags `v0.2.0`,
  `v0.3.0-dev.3` to `v0.3.0-dev.5`.
- Next session: the owner's answers; if V2 = a, make 0.3.0 from
  `v0.3.0-dev.5` like 0.2.0 (D-040): branch `release/0.3.0`, version,
  one What's New section, metainfo, changelog, final notes from the
  draft, tag `v0.3.0`, package, test-deb; local only.

## 2026-12-03 — V5.2: the owner's 0.3.0~dev.5 findings, merge into main (Claude Opus)

- Owner results from db doc `decisions/viewer-v5-1-candidate` recorded
  as D-043: H1 (RGB histogram) removed, D3 = d, V2 = a with "fix, approve
  without my test, merge the image viewer into main, then give me a test
  build before releasing".
- Histogram: one brightness curve (256 levels of `qGray`, theme
  colours), the D-042 scale and smoothing kept. Checked on edit
  screenshots in both themes.
- New `dev/IMPROVEMENTS.md`: histogram, tests waiting for large and RAW
  photos, print sizes idea, Clarity/Dehaze (not wanted now).
- Version `0.3.0~dev.6` (What's New, metainfo, changelog); release note
  draft no longer mentions the RGB histogram.
- Tests: unit 21/21 suites (`ctest -E appstream`), editor window test
  11/11.
- Local `main` was behind `origin/main` (0.1.2 release work, already in
  the feature branch): fast-forwarded, then `feature/viewer-redesign`
  merged with `--no-ff` (dab7ae79f; same tree as the branch). This
  checkout is on `main` now; later work starts from `main`.
- Package `0.3.0~dev.6` from dab7ae79f (21/21 tests in the build, lintian
  0 E/W, test-deb 118/0/1), tag `v0.3.0-dev.6`. Owner page
  https://claude.ai/artifact/S7QnWSuwCaZBqLEPU9uiDu (db doc
  `decisions/viewer-v6-release`).
- The owner's note: `dev/UX-REVIEW-2026-12.md` (another agent's file
  manager review) is not to be implemented; at most a plan from it, in
  its own planning session.
- Not pushed: `main`, `feature/viewer-redesign`, `release/0.2.0`; tags
  `v0.2.0`, `v0.3.0-dev.3` to `v0.3.0-dev.6`.
- Next session: the owner's answers; if R1 = a or b, make 0.3.0 from
  `v0.3.0-dev.6` like 0.2.0 (D-040) on `release/0.3.0`, merge it back
  into `main`; local only unless R1 = b.

## 2026-12-03 — 0.3.0 made (Claude Opus)

- Owner results from db doc `decisions/viewer-v6-release` recorded as
  D-044: H1, E1, V1, F1, W1 work; R1 = a. Owner note: another review will
  follow with small fixes, probably 0.3.1, which is to be released.
- `release/0.3.0` from `v0.3.0-dev.6`: d03b7fde4 (version 0.3.0, one
  What's New section, metainfo entry, changelog, final notes, README).
  The first build's lintian found the 0.3.0 changelog date earlier than
  dev.6; fixed by amending the unpushed commit and moving the unpushed
  tag. Tag `v0.3.0`.
- Package `dist/panero_0.3.0-1_amd64.deb`: 21/21 tests in the build,
  lintian 0 E/W, test-deb 118/0/1 (upgrade from 0.1.2).
- `release/0.3.0` merged into `main` (98a90a7e8). Phase 21 is done.
- Not pushed: `main`, `feature/viewer-redesign`, `release/0.2.0`,
  `release/0.3.0`; tags `v0.2.0`, `v0.3.0-dev.3` to `v0.3.0-dev.6`,
  `v0.3.0`. Nothing published.
- Next: the owner's review for 0.3.1; a planning session for the file
  manager review if the owner wants one.

## 2026-12-03 — 0.3.0 published (Claude Opus)

- The owner pushed `main` and asked to release 0.3.0 as it is. The other
  branches and tags had not reached GitHub; pushed `feature/viewer-redesign`,
  `release/0.2.0`, `release/0.3.0` and the tags `v0.2.0`,
  `v0.3.0-dev.3` to `v0.3.0-dev.6`, `v0.3.0`.
- Release workflow run 47062689003 (tag `v0.3.0`, publish, no Windows):
  build and test of the .deb and publish succeeded. Release
  https://github.com/NorbCraft/panero/releases/tag/v0.3.0 (not a
  prerelease) with the .deb, source and licenses archives and SHA256SUMS.
- Next: the owner's review for 0.3.1.

## 2026-12-03 — Public beta readiness review (Claude Opus, planning session)

- Owner prompt `docs/prompt_public_beta_readiness.md`: review Panero for
  a first public beta, consolidate `dev/UX-REVIEW-2026-12.md` (kept
  unchanged), decision page, no implementation.
- Live review of 0.3.0 (`main` 093277821, stage build) on a private Xvfb
  display without a window manager, disposable profile
  `build/review-home`, private D-Bus session; German locale for the
  translation check. Measured: start to window 325–328 ms; 20,000-file
  folder listed in about 0.3 s; RSS 178 MB idle, 198 MB with that folder.
- Found two P0: on Linux the first start skips the default window size
  (`krusader.cpp:399-408`), the window opens at 840×600 and the Name
  column collapses (FS-1); F8 "Trash" deletes permanently with a generic
  question wherever `canMoveToTrash()` is false (remote, archives), and
  without any question when confirmations are off (RL-1). Also: Enter on
  "Start Panero" opened ".." in the right panel (FS-2, Xvfb only); a
  "page has been changed" question while only browsing Settings, twice
  after Advanced › Panel (UX-6, not reproduced later); ~1,040 Panero
  strings untranslated (45 in `po/de`); default toolbar icons mixed while
  Panero Line is consistent.
- Test-harness notes for later sessions: a review HOME under the
  scratchpad made KIO's socket path exceed 108 characters (no `file:`
  worker) — keep test homes under `build/`; `xdotool search --onlyvisible
  --name` stalled for ~30 s per call here, `xwininfo -root -children`
  is reliable; without a window manager, force focus before keys and
  finish dialogs with clicks.
- Wrote `dev/BETA-REVIEW-2026-12.md` (findings, priorities P0–P4,
  rejected list, quick wins, UX review mapping, AppImage plan, test
  matrix, version recommendation 0.4.0 "Public Beta", acceptance
  criteria, coverage), `dev/BETA-REVIEW-2026-12-wording.md` (W-01…W-90)
  and screenshots in `dev/screenshots/beta-review-2026-12/` (one concept
  SVG, the rest actual; no personal paths).
- Decision page https://claude.ai/artifact/5Ez5CVEfSAxRZG7FF9YnBw (db doc
  `decisions/beta-readiness`, B01–B27, X1–X6). The page template
  `dev/pages/owner-test-page.html` gained optional per-question `imgs`,
  `rows`, `need` and `refs` fields (old pages unaffected).
- Nothing committed in this session. Next: the owner's answers, then
  D-045 and the implementation plan (stages A–F).

## 2026-12-03 — Owner answers (D-045); 0.4.0~dev.1 (Claude Opus)

- Owner answers from db doc `decisions/beta-readiness`: all
  recommendations except B13; desktop checks X1, X2, X3, X5 work on Zorin
  (FS-2 and UX-6 were test-harness effects: no change), X4 Help ›
  Handbook does nothing, X6 the start is unclear for new users and the
  look outdated. Four follow-up answers in the chat (status bar "total,
  then marked"; cloud photos in the viewer like Windows, one ahead;
  phones with the drives and in a sidebar section; look prototypes first,
  in the beta). New owner requests: a better cloud badge, the badge on
  thumbnails, phones (MTP). Recorded as D-045; branch
  `feature/public-beta`.
- Stage A (ffbeb5901 records; 6b49bff65, eeeb70523 code): first start
  applies the default window size on Linux; Name keeps a 14-character
  minimum (a narrow panel scrolls sideways; a first version that shrank
  the other columns left them cut off after the window grew, fixed);
  `confirmDeletion` gets `trashUnavailable` (always asks, explicit text,
  Cancel default) and the key bar reads Delete there (`KFnKeys::
  setTrashAvailable` from `updateCurrentActivePath`); new "Confirm Trash"
  setting (off) for panels and the viewer; "Confirm Unempty Dir" only for
  permanent deletion; titles, tooltip, "No jobs", sidebar lists, temp
  folder; Help › User Guide and the Settings Help buttons open
  USER-GUIDE.md on GitHub (`app/Help/paneroguide.h`).
- Stage B: `PaneroFirstStart` is a one-page QDialog with
  `PaneroChoiceCard`s (no preselection, Start disabled until chosen; the
  Krusader import is a checkbox, `PaneroImport::canOfferOnWelcomePage`);
  Quick Settings "Work with:". Defaults: pins Documents/Downloads/
  Pictures, `_ShowHidden` false (imports keep Krusader's true), check
  badge on, rwx hidden, Panero Line ("system" is the explicit value;
  settings migration 8 drops the old empty value and the old badge
  "off"), toolbar layout 39. Wording catalogue applied (menus, dialogs,
  status bar, US spelling and "…" in Panero's strings); English UI by
  default (LANGUAGE=en_US only while Qt/KDE load their translations,
  restored before any child process; Settings › Appearance › Language).
  `dev/STYLE.md`.
- Stage C: new cloud badge (white disc; Lucide cloud, green ring, filled
  check), also on thumbnails (cached per pixmap and state); the viewer
  reads cloud and network photos when shown and prefetches the next one;
  phones: `PaneroDrive::Phone` from Solid PortableMediaPlayer (mtp/afc),
  `PaneroDrives::resolvePhone` (gvfs FUSE mount if present, else
  mtp:/<name> or afc:/) for drive buttons, the drive list and a sidebar
  Devices section (splitter state key "Splitter Sections 4"). Not tested
  with a real phone here.
- Also: F5/F6 tooltips name the destination, grouped bookmarks keep the
  group name ("Client A / Reports"), terminal default
  x-terminal-emulator, report masks /media/<user>, open-eye hidden-files
  icon. 0.4.0~dev.1 version, What's New, metainfo, changelog.
- Tests: unit 21/21 (new `thumbnailBadges`; theme default). Window
  suites on the final stage: panel 64/64, fileops 17/17, jobs 18/18,
  settings 17/17, help 34/34, dialog 4/4, quickview 40/40, cloud 10/10,
  imageviewer-panel 19/19, imageviewer-view and -editor pass, look pass.
  Test changes: no Trash question (fileops, jobs, panel), Shift+Delete
  check, welcome page, "Settings" title, fixed window geometry where the
  tests clicked at fixed offsets, `Confirm Trash` on in the viewer test.
- Package `dist/panero_0.4.0~dev.1-1_amd64.deb` from eeeb70523 (21/21
  tests in the build, lintian without E/W, test-deb 118/0/1 with the
  upgrade from 0.3.0 after its look checks accepted the Panero Line
  theme prefix), tag `v0.4.0-dev.1`. Owner page
  https://claude.ai/artifact/JME3X1niWs33q9mW7y6LWU (db doc
  `decisions/beta-dev1-test`). Not pushed.
- Next session: the owner's dev.1 results and N1/N2, then the look
  prototypes (B5: 2–3 looks of the main window in the real build, shot
  with `make-mockups.sh`/dev style sheets, on an owner page), then
  Stage D (AppImage).

## 2026-12-03 — Owner's 0.4.0~dev.1 results (D-046); fix round 0.4.0~dev.2 (Claude Opus)

- Owner results from db doc `decisions/beta-dev1-test` plus three chat
  answers, recorded as D-046 (classic selection blue without badge; L2
  icon size ignored until seen again; Activity redesign prototyped now
  and built for the beta). Screenshots from the owner: KIO opened
  mtp:/X300 for a phone udev calls "V2515" only after manual navigation;
  the toolbar's Icon Size menu used checkboxes, the drive buttons' menu
  bullets.
- Fixes: `PaneroTheme::classicSelection()` (mouse mode not 5 or 2) gives
  selected rows the accent background and white text and hides the badge;
  the colour cache refreshes when the way of working changes. Drive
  buttons on by default (settings migration 9 drops the old saved
  "false"); toolbar layout 40 with Compress/Extract (Extract already asks
  for the folder); exclusive action groups in the toolbar and viewer size
  menus, "Text Position" in the drive menu too.
- Phones: `PaneroDrives::gvfsPhones()` (not on KDE; `gio` present; gvfs's
  MTP volume monitor registered or activatable) → `gio mount -li` names
  the phones (activation_root mtp:// or afc://; retries while gvfs
  catches up), opening runs `gio mount <uri>` and opens
  /run/user/<uid>/gvfs/<scheme>:host=<host>; otherwise KIO: list mtp:/
  and pick the only phone or the one with the label. A message explains
  a phone that did not open (unlock, File transfer / Trust). Still needs
  the owner's phones.
- Viewer: `finishDelete` remembers trashed photos with their neighbour;
  `PaneroUndo::undone` → `restoreTrashed()` puts them back
  (`PaneroViewerSession::insertAt`) and shows the restored one; decoded
  frames give the strip a thumbnail when it has none
  (`PaneroThumbStrip::offerThumbnail`, cloud photos).
- Archives: deleting inside a zip with krarc write support off failed
  silently (KIO error never shown on Linux: `KrJob::connectStartedJob`
  reported errors on Windows only). Now Delete and Trash jobs show the
  error on Linux too; the krarc message says where to switch writing on.
  Reproduced and verified under Xvfb.
- Movable delete questions: GNOME attaches modal dialogs with a parent
  and `PaneroDialogPlacement` parents every dialog; moved to B5 with the
  dialogs' new design (non-modal transient window with input blocking).
- Version 0.4.0~dev.2 (What's New, metainfo, changelog); PLAN carries
  the B5 brief (top of the window, delete dialogs, two Activity designs).
- Window tests for dev.2: unit 21/21; panel 64/64, fileops 17/17, jobs
  18/18, settings 17/17, dialog 4/4, quickview 40/40, help 34/34,
  imageviewer-panel 19/19 (one earlier run failed at the F5 copy step,
  timing; the rerun passed), imageviewer-view and -editor pass. Test
  changes: viewer tests pin `Show Drive Buttons=false` (their click
  positions assume no drive bar; the view test writes it with printf,
  kwriteconfig5 needs a session bus there) and expect the error after a
  failed Trash; settings test expects drive buttons on. The drive-button
  migration first also ran on brand-new profiles and removed the tests'
  explicit "false": it now runs only for profiles with a settings
  version (from before). Strip thumbnails from decoded frames only for
  slow paths (local photos keep writing the shared thumbnail cache).
- Harness note: in the long-lived review Xvfb (:57) the Return key stayed
  down on the XTEST keyboard (`xinput query-state` showed key[36]=down,
  most likely from `xdotool key --window <id> Return` to a dialog that
  closed on the press). Auto-repeat then "pressed Enter" in every new
  Panero: files opened by themselves, and the first-start window landed
  in the parent folder. That was FS-2 in the review: a test artifact, as
  the owner's X2 check showed. Use clicks or `xdotool keyup Return` and
  check `xinput query-state "Virtual core XTEST keyboard"`.
- Package `dist/panero_0.4.0~dev.2-1_amd64.deb` (21/21 tests in the
  build, lintian without E/W, test-deb 118/0/1 with the upgrade from
  0.3.0), tag `v0.4.0-dev.2`. Owner page
  https://claude.ai/artifact/Awj2cGJ91zv9N4RMtL4CBN (db doc
  `decisions/beta-dev2-test`). Not pushed.
- Next session: the owner's dev.2 results, then B5 (brief in PLAN).

## 2026-12-03 — Owner's 0.4.0~dev.2 results (D-047); B5 prototypes; 0.4.0~dev.3 (Claude Opus)

- Owner results from db doc `decisions/beta-dev2-test` (T1, M1, V1, D1
  work; S1, P1, V2 problems; N1 = a) plus chat notes (no check badge on
  red marks; how to reach the phone; a question about Panero as the
  system's file dialogs). Recorded as D-047.
- S1: classic selection in the inactive panel is gray (blend of row
  background and text, `paneroColors()` keyed on `m_activePanel`). Quick
  Settings lists "One panel, commander" instead of "Custom"; the welcome
  page from Help keeps commander marking for one panel.
- Check badge off by default (`PaneroTheme::markIndicator()`, Settings
  checkbox default; settings migration 10 drops the saved "true").
- P1 found on the owner's machine: "V2515" is udev's/gvfs' name before the
  phone is opened; the phone's own name ("X300") comes from MTP. KDE's
  kmtpd (inside kiod5, started ~11 h earlier, not by this session) held the
  phone, so `gio mount` failed with "Unable to open MTP device". Now:
  `PaneroDriveFilter::parseGioPhones()` reads gvfs' mount name and USB
  device node; `PaneroDrives::kdeMtpPhones()` asks kmtpd over D-Bus
  (Introspect of /modules only, no auto-start, so it never loads kmtpd)
  for friendlyName by udi and device node; names are remembered in
  "Panero Phones"; a phone kmtpd holds opens as `mtp:/<name>/`, also as a
  fallback when `gio mount` fails. Verified with the owner's phone
  connected (listing only): drive button and Devices say X300, a click
  opens mtp:/X300 with "Internal shared storage". Unit test `gioPhones`.
- V2: the decoder emits `neighbourReady` for the prefetched photo (strip
  thumbnail); the strip reads cloud photos already complete in rclone's
  cache (`PaneroSlowPaths::isAvailableLocally`, checked on the GUI thread,
  it only stats the local cache). Others keep the placeholder.
- B5 prototypes in the real build, all switchable:
  - `PANERO_TOP=a|b|c` (`PaneroAppearance::topLook()`, main-window
    properties `paneroTop`/`paneroB5` set in the Krusader constructor so
    the style sheet rules in panero-modern.qss apply): A clean (path as a
    rounded field with `WA_StyledBackground`, drive chips, no MediaButton
    while drive buttons are on, soft toggles incl. the sidebar button),
    B labelled commands (LowPriority actions stay icons; the view-mode,
    jobs and sidebar widgets follow that rule), C per-panel Back/Forward/
    Up (layout `panero:nav`, toolbar without them).
  - `PaneroDeleteQuestion` (real, in use): Trash (when asked, "Do not ask
    again"), Delete Permanently, no Trash here, search results; icon on a
    tinted disc, title, consequence (red when permanent), item list with
    icons by name, verb button; permanent defaults to Cancel. Non-modal
    transient window with an application event filter that blocks input
    to Panero's other windows (GNOME attaches modal dialogs; Panero runs
    through XWayland on Zorin). Movability still to be confirmed on the
    owner's desktop (D2 on the page).
  - `PANERO_ACTIVITY=a|b` (`PaneroActivityView`): flyout under the
    Activity button or a window; sample data (`PaneroActivityData::
    sample()`); dev triggers `PANERO_DEV_ACTIVITY=<ms>` and
    `PANERO_DEV_ACTIVITY_GRAB=<png>`.
  - make-mockups.sh: per-shot environment, `keys …` and `wait N` steps;
    `PANERO_MOCKUP` hides the machine's phones (privacy).
  - Screenshots: `dev/screenshots/b5-prototypes/`.
- Tests: unit 22/22 locally (new `gioPhones`, theme default without the
  badge). Window suites: panel 64/64, fileops 17/17, jobs 18/18, settings
  18/18, dialog 5/5, quickview 41/41, help 35/35, imageviewer-panel 19/19
  (tests now wait for the titles "Move to Trash" and "Delete Permanently";
  two runs stopped at the known flaky F5 copy step with "Too many open
  files" from leftover test buses, the third and fourth passed it).
- Package `dist/panero_0.4.0~dev.3-1_amd64.deb` (21/21 tests in the
  build, lintian without E/W, test-deb 118/0/1 with the upgrade from
  0.4.0~dev.2), tag `v0.4.0-dev.3`. Owner page
  https://claude.ai/artifact/2cFL49SiqnDqvbQmmPgkag (db doc
  `decisions/beta-b5-prototypes`): checks S1, W1, B1, P1, V2, D2;
  choices T1 (top: B recommended), D3 (delete question), A1 (Activity:
  A flyout recommended), F1 (Panero as the system's file manager and
  Open/Save dialog through xdg-desktop-portal: after the beta), N1.
  Not pushed.
- Next session: the owner's answers, then build the chosen top and
  Activity for real (PLAN, after B5), test build, then Stage D (AppImage).

## 2026-12-04 — B5 choices built (D-048), `0.4.0~dev.4`

- Owner's answers on the B5 page recorded as D-048 (commit d426c7a28, with
  the phone order, cloud deletion question, non-empty folder question,
  drag & drop fix and removal of the top-of-window prototypes).
- Activity (A1 = flyout + window) with real data:
  - `app/JobMan/paneroactivity.*`: `PaneroActivity` collects file jobs
    (KrJob/KJob signals, `CopyJob::copyingDone` for folders and where an
    item went), renames (`DefaultFileSystem::rename`), deleted folders
    (`noteFolders`), cloud sources and transfers; history newest first in
    `~/.local/share/panero/activity.json` (0600, 30 days, 500 entries,
    saved 2 s after a change and on quit); `changed()` throttled to 150 ms.
  - `app/JobMan/paneroactivitywindow.*`: `PaneroActivityView` flyout (450
    px popup under the button: tabs All · Files · drives, status card, In
    progress rows, history by day with Show, Undo, "Open in a Window") and
    window (places with state badges, status, In progress, history table
    with search, Clear History). A click on a running file job opens its
    progress window; Ctrl+Tab / Ctrl+PgDown switch tabs; running rows show
    "n of m items" and the speed. Trace `ui: activity design=… source=…
    running=… files=… cloud=…` printed only when it changes.
  - `app/Cloud/panerocloudtransfers.*` rewritten: drive status (Connecting,
    Not connected, n uploads failed, Uploading/Downloading, Up to date ·
    Last upload), uploads from `vfs/queue`, downloads from `core/stats`
    (srcFs not the VFS cache, no dstFs), finished ones from
    `core/transferred` into the history (downloads of the same file within
    10 minutes once; failed uploads once per file), offline copies with
    Cancel; polled every 5 s, every second while the Activity is shown.
    It reports through a `Sink` of functions set in `kractions.cpp`, so the
    Cloud library (and its tests) does not link JobMan.
  - The jobs menu (filter, Recent, cards) is gone; the Activity button
    toggles the flyout, copy/move opens it; the button also shows cloud
    transfers (a quarter ring) and a red dot when a drive needs attention.
  - `PANERO_DEV_ACTIVITY=<ms>` opens the flyout,
    `PANERO_DEV_ACTIVITY_VIEW=window` the window.
- Panero as the default file manager (F1 step 1):
  `app/panerodefaultfilemanager.*` and Settings › Desktop Integration
  (Linux). On: `inode/directory` in the user's `~/.config/mimeapps.list`
  (the earlier entry remembered in "Panero Integration"), a marked D-Bus
  activation file `~/.local/share/dbus-1/services/
  org.freedesktop.FileManager1.service` (`/bin/sh -c` that starts Panero,
  or the system's file manager when Panero is gone), the bus name while
  Panero runs (queued behind a running Nautilus), `ShowFolders`/
  `ShowItems` (tab reused or new, the file current)/`ShowItemProperties`;
  a second `panero <folder>` hands the folder to the running window. Off:
  both mimeapps entries put back, the file removed. The desktop file now
  lists `MimeType=inode/directory;`. Only the user's own files are changed.
- Toolbar (T1): icons only by default; with "Text Beside Icons" every
  button shows text (checked); at 1260 px the last buttons go into the
  overflow (`dev/IMPROVEMENTS.md`).
- Tests: new `dev/scripts/gui-filemanager-test.sh` (private bus,
  activation, second start); gui-jobs (flyout, row opens the progress
  window, history file 0600), gui-cloud (All/Files/drive tabs, cloud Trash
  always asks), gui-panel (non-empty folder: Skip, Delete All),
  gui-settings (Desktop Integration on/off, other mimeapps entries kept).
- Results on the final build: ctest 22/22; window tests fileops 17/17,
  dialog 4/4, quickview 40/40, help 34/34, imageviewer-panel 19/19, jobs
  20/20, cloud 12/12, filemanager 15/15, panel 67/67, settings 24/24.

## 2026-12-04 — Stage D: the AppImage (stopped before the owner page)

- dev.4 committed (83818969a); all window suites green on the final build
  (see the entry above); ctest 22/22. First package test of the dev.4 .deb:
  118/0/1 (one earlier run failed on a DNS error).
- AppImage tooling: `dev/appimage/tools.sha256` (linuxdeploy
  1-alpha-20251107-1, plugin-qt 1-alpha-20250213-1, appimagetool 1.9.1,
  type2-runtime 20251108), `fetch-appimage-tools.sh`, `build-appimage.sh`
  (ubuntu:24.04, from the .deb; needs qt5-qmake, qtdeclarative5-dev-tools
  with QT_SELECT=qt5, libqt5multimedia5-plugins, libqt5sql5-sqlite, and
  empty plugin folders for modules without shipped plugins; GStreamer
  excluded; offscreen platform bundled; kioslave5 and kiod5 next to the
  program; `usr/share/doc/panero/third-party/SOURCES.txt` + copyright files,
  247 packages). Result: 126 MB, AppDir 556 MB.
- `test-appimage.sh` (clean ubuntu:24.04 without KDE): libraries left to the
  system are only desktop basics (EGL, ALSA, FriBidi, HarfBuzz, libusb,
  Wayland client); `--version` works; the bundled kiod5 starts, loads
  kpasswdserver and ends with Panero (`PaneroAppImage`, PR_SET_PDEATHSIG).
  Window tests in the container: filemanager green, imageviewer view/editor
  green; quickview/panel/jobs failed in a run that overlapped test-deb
  (one hour, timeouts) and first without shared-mime-info (now in the
  baseline) — rerun alone next session.
- Found and fixed: from an AppImage the default-file-manager switch pointed
  folders at the .deb's launcher id, which the desktop cannot see inside the
  mount. Now Panero writes a hidden `io.github.norbcraft.panero-appimage.desktop`
  (marked, Exec = the AppImage path, quoted per the Desktop Entry spec),
  refreshed at each start and removed with the switch. gui-filemanager-test
  section 5 (stand-in AppImage with a space in its path): 21/21 on the host.
- Settings › Desktop Integration: switch and note span the page (24/24).
- release.yml builds and tests the AppImage after the .deb and publishes it
  with `.zsync` and `panero-<version>-appimage-sources.txt`.
- README (AppImage install), LICENSING (AppImage section, runtime notice),
  CONTRIBUTING (scripts).
- Stopped at the owner's request (usage limit). Next steps: PLAN, Phase 22,
  "Resume here". Owner page draft: `build/owner-page-dev4/`.

## 2026-12-04 — dev.4 final packages and AppImage tests (continued)

- Rebuilt from 45a42fc3f and tagged `v0.4.0-dev.4` (local): .deb lintian
  without E/W, test-deb 118/0/1; AppImage 126 MB.
- Clean-container AppImage test, run alone: libraries beyond desktop basics
  none, `--version`, bundled kiod5 (loads kpasswdserver, ends with Panero),
  panel 66/66, jobs 20/20, quickview 40/40, imageviewer view and editor,
  filemanager 20/20. Earlier container failures came from the test setup:
  no MIME database, no python3-dbus/gi for the fake notification service,
  and Docker's bind mounts (/etc/hosts, /etc/hostname, /etc/resolv.conf,
  the apt cache) shown as drive buttons — a second drive row moved every
  fixed click (the first one sorted the list by Ext). The bind mounts are
  hidden now (`PaneroDriveFilter`: /etc and /var/cache; also toolbox and
  distrobox users would have seen them). Against the extracted AppImage on
  this PC: quickview 40/40, panel 67/67.
- Owner page published: https://claude.ai/artifact/Ckxy3u9hQpEfjrGZJwQp5T
  (source `build/owner-page-dev4/`, db doc `tests/beta-dev4-appimage`).
- Owner submitted the dev.4 page: A1–A4, D2, T1, AI1, AI2 work; problems in
  D3 (the question's title clipped), DD (no drop into Thunderbird/Firefox,
  the taskbar does not raise windows while dragging), F1 (folders still open
  in Files) and P1 (V2515 not working in GNOME Files either); F1 and P1 are
  re-checked after a restart. The Activity window draws two texts over each
  other in the In-progress rows. N1 = b: fixes, then the shorter guide (H1);
  other distributions later. Saved with the owner's two screenshots in
  `build/owner-feedback-dev4/` (not committed). Paused for the owner's
  restart.

## 2026-12-04 — fix round after dev.4 (D-049)

- Owner after a restart: the default file manager works (asked for a
  log-out note); a running Panero only showed "Panero is ready"; the phone
  still opens only in Files. Recorded with the page answers as D-049.
- Phone: QUrl lowercases the host, so the gvfs folder `mtp:host=vivo_v2515_…`
  was not found (gvfs keeps `V2515`), and mtp:/ cannot open a phone gvfs
  holds. `PaneroDriveFilter::gvfsFolderName/findGvfsFolder` + unit test.
- Window to the front: new `dev/scripts/gui-raise-test.sh` runs GNOME Shell
  46 (`--x11`) as the window manager of an Xvfb display; it reproduced
  "Panero is ready" with dev.4. Mutter ignores Qt's raise when the window's
  user time is older than the active window's and set demands-attention;
  task-bar activation alone was not enough. Fix: `KUserTimestamp` +
  `KWindowSystem::setUserTime` before raise, `forceActiveWindow` (X11). 6/6.
- Delete question: sized for its final width (heightForWidth), title
  aligned to the top; the panel test checks a trace ("title fits").
- Activity window: reproduced the doubled text with a running copy (a name
  label with fixed width but "Ignored" policy got a zero-width grid column).
  Rows now in two lines with from/to (`PaneroJobWindow::route`, each folder
  shortened in the middle), the speed under the amount; no focus frame in
  the history (delegate); paused copies in "All activity"; the flyout opened
  for a new job closes 2 s after everything is done unless used. Jobs test
  23/23 with three new checks.
- Drag & drop: new `dev/scripts/gui-dnd-flatpak-test.sh` runs the
  system-wide Flatpak Firefox under Xvfb with a temporary HOME, a new
  profile, no network and a private bus with its own document portal (the
  runtime folder is in the test HOME's Downloads so the portal's paths are
  valid in the sandbox). It reproduced "text only" until the portal paths
  were reachable; then Firefox read the dropped file: Panero's portal side
  works. The owner's desktop is Wayland with Panero on XWayland (D-031), so
  the X11-to-Wayland bridge is the suspect; native Wayland goes on the dev.5
  page as a choice.
- Later items noted in `dev/IMPROVEMENTS.md`: modern pop-up windows; easier
  buttons for the second panel in one-panel mode.
- H1, the shorter user guide: USER-GUIDE.md rewritten for users (2,630 words,
  was 5,585), US English, labels checked against the code (Compare by
  Content…, Synchronize Folders…, Run Copy and Move One at a Time in the
  flyout's More menu); the anchor `quick-settings-and-settings` kept for
  Settings' help link. "Synchronise" → "Synchronize" in three menus.
- Thunderbird's Flatpak has sockets `wayland;fallback-x11` (no X11 on a
  Wayland desktop), Firefox `x11;wayland`: both are Wayland windows on the
  owner's desktop, so every drop from Panero crosses the bridge.
- Version 0.4.0-dev.5 (CMake, metainfo, What's New, debian/changelog).
  Unit tests 22/22; window tests panel 68, jobs 23, filemanager 21, raise 6,
  dnd-flatpak 3, settings 24, fileops 17 (all passed).

## 2026-12-04 — test build 0.4.0~dev.5 and owner page

- Committed 1ba9c0d5b (fix round, guide, version), tagged `v0.4.0-dev.5`
  (local). Rerun on the final stage: ctest 22/22, help 34 (its one failure
  in the first run came from bumping CMakeLists' version during the run),
  settings 24, cloud 12, panel 68, imageviewer-panel 19.
- .deb: 21/21 tests in the build, lintian without E/W, test-deb 118/0/1
  (upgrade from dev.4). AppImage 126 MB; clean-container test run alone:
  no library missing beyond desktop basics, `--version`, bundled kiod5,
  panel 67, jobs 23, quickview 40, imageviewer view and editor,
  filemanager 20; 0 problems.
- Owner page: https://claude.ai/artifact/XyG3pYrvSEUncL2BtF8KeM (db doc
  `tests/beta-dev5`, source `build/owner-page-dev5/` with `guide.html`, the
  new guide rendered, since Help opens the published copy on GitHub).
  Checks P1, F1, D3, AW, AF, H1, DD1–DD3; questions W1 (window: Wayland if
  the drops work there, recommended) and N2 (next: Stage F and the release
  candidate, recommended).

## 2026-12-04 — dev.5 answers, fixes and the 0.4.0 release (D-050)

- Owner submitted dev.5: P1 (phone: X300 in Panero, V2515 in the system,
  both open), F1, D3, AF, H1, DD1, DD2 work; AW: use the usual wording; DD3:
  only the Wayland Panero can drop; W1 = a (Wayland window), N2 = a; note:
  the left panel's columns stay fixed when the window is resized; "after
  this we can release". Recorded as D-050 (supersedes D-031).
- Wayland: Qt 5 alone picks X11 on GNOME (it ignores Wayland there), so
  `main.cpp` sets `QT_QPA_PLATFORM=wayland;xcb` (Qt 5.15 accepts the
  fallback list; checked with a small program) when the Wayland plugin and
  the QGnomePlatform decoration exist, and unsets it after QApplication;
  `QT_WAYLAND_DECORATION` stays set (QtWayland reads it per window).
  .deb recommends qtwayland5. The AppImage has no GNOME decoration: X11.
- Activity: `PaneroJobWindow::activityTitle()` ("Copying many from L to R",
  folders in the tooltip) replaces the route line; the window's second line
  is state and items. Jobs test checks title and second line.
- Columns: Krusader's Dolphin rule switched "AutoResizeColumns" off for a
  tab after any column drag. Now dragged edges trade width with the columns
  to their right (cascading past columns at their minimum), the key is
  `Fit Columns` (old off states are dropped once), and a panel narrower
  than Name's minimum shrinks Name to the minimum (before: no change at
  all, which also kept the right panel's old widths). Trace `ui: columns
  view=… x= y= name= ext= sum= width=`; panel test section "columns"
  (5 checks; the first version passed by accident with empty values, now
  guarded).
- About and --version: "0.4.0 Beta" (`PANERO_RELEASE_LABEL` in CMake).
- Stage F: README for the beta (new screenshots: `make-screenshots-host.sh`
  now with demo photos, a wider window, English locale), issue templates
  (problem report, idea, links to Discussions, security and Krusader),
  SECURITY.md, `dev/release-notes/v0.4.0.md` with known limitations;
  release.yml takes the notes' first heading as the release title. What's
  New: one 0.4.0 section instead of the five dev sections. REUSE: SECURITY.md
  and dev/pages in dep5 (only the owner's untracked notes lack headers).
- Full run on 0.4.0: ctest 22/22; panel 73 (with the new columns section),
  jobs 24 (after the fix below), filemanager 21, raise 6, dnd-flatpak 3,
  settings 24, fileops 17, quickview 40, help 34, cloud 12, dialog 4, look 30,
  imageviewer-panel 19. Found on the way: the Activity update path still set
  the old summary (fixed: `activityTitle` there too); the look suite had
  four stale checks since dev.2 (the drive buttons row moved the path bar
  and the first row down by 34 px; the "first row" click hit the header and
  re-sorted) — same failures with the dev.5 package, so not a regression;
  coordinates corrected.
- Packages from e0aa0fbf2 (tag `v0.4.0`, local): .deb 21/21 in the build,
  lintian without E/W, test-deb 118/0/1 with the upgrade from 0.3.0;
  AppImage 126 MB, clean-container test 0 problems (panel 72, jobs 24,
  quickview 40, imageviewer view and editor, filemanager 20).
- Merged `feature/public-beta` into `main`; publishing per the owner's
  "release" (as for 0.3.0): push, Discussions, private vulnerability
  reporting, release.yml with publish.
- Published 2026-12-04: pushed `main`, `feature/public-beta`, tags
  `v0.4.0-dev.1`…`dev.5` and `v0.4.0`; Discussions and private vulnerability
  reporting enabled; release.yml run 47418398281 (tag `v0.4.0`, publish)
  passed including "Verify the published assets". Checked with `gh`: title
  "Panero 0.4.0 — Public Beta", not a pre-release, `releases/latest` is
  `v0.4.0`, assets .deb, AppImage, .zsync, appimage-sources, source and
  licences archives, SHA256SUMS.
  https://github.com/NorbCraft/panero/releases/tag/v0.4.0
- Owner on dev.5: the phone works (Panero shows the phone and its system
  storage, both open). Still to check: the case where the system's MTP
  access fails and only `mtp:/` works (P2 in PLAN).
- Open: beta feedback, P2, Stage E (other distributions).

## 2026-12-05 — GitHub releases cleaned up

- Owner's choice: only 0.4.0 stays as a release, plus preview 13 for
  Windows users. Deleted the release pages (and their downloads) of 0.3.0,
  0.1.2, 0.1.1 and preview 1–12 with `gh release delete` (no tag
  clean-up); all tags stay on GitHub. No user document linked to them.
- Noted for 0.4.1: README and release notes show only
  `sudo apt install ./panero_0.4.0-1_amd64.deb`; run from the wrong folder
  apt says "Unsupported file". Add `cd ~/Downloads` first.

## 2026-12-05 — Phase 23: Print Photos (D-051), test build 0.5.0~dev.1

- Owner request: prepare photos for print (D-043 idea), no release. Plan
  `dev/PRINT-PLAN.md`; decision D-051 (workflow chosen by the agent, five
  choices on the owner page). Branch `feature/print-photos` from `main`.
- Measured first: the owner's HP Smart Tank 7300 lists 47 papers, each
  also Borderless (0 margins); normal minimum margins 8.39 pt (2.96 mm);
  listing printers takes ~140 ms (done in a worker).
- New module `app/Print/`: `PrintData` (sizes, papers, layout with
  MaxRects packing, problems, ppi; photo loading with saved RAW edits,
  PDF, images, printer with `print-scaling=none`, test sheet) and `Print`
  (window, sheet view). Qt5::PrintSupport was already a dependency.
  Hooks: viewer Ctrl+P / photo menu (also marked photos), panel file menu.
- Found on the way: QAbstractButton::setText() resets a button's
  shortcut (Ctrl+P is a QShortcut now); KMessageWidget draws every type
  in the highlight colour under Panero's appearance (own notice bar);
  KI18n rejects i18np() whose plural form leaves out an argument.
- Tests: `paneroprinttest` 11/11 (the owner's 5 × 5, 10 × 15, 9 × 11 cm
  example on one A4; copies; too large; Borderless; Make It Fit; exact
  size on a 10 dots/mm sheet; PDF, images, unchanged original).
  `gui-print-test.sh` 31/31: viewer and file menu entry points, PDF photo
  measured at 300 dpi 1772 × 1182 px for 15 × 10 cm (±0.1 mm), move and
  overlap, crop, too large, images at exact sizes and 300 ppi (no
  enlarging), remembered settings.
- Fixes after the first screenshots: notice colours mixed with the
  previous tint (the notice's palette follows its style sheet); file
  access on slow paths removed from the window (D-018); size names use
  the locale's decimal sign.
- Suites before the package: ctest 23/23, print 31, panel 73, fileops 17,
  quickview 40, imageviewer-panel 19, imageviewer-view 10, help 34.
- Test build 0.5.0~dev.1 (tag `v0.5.0-dev.1` on ccbf6bfb2, local):
  `dist/panero_0.5.0~dev.1-1_amd64.deb`, 22/22 in the build, lintian
  without E/W, test-deb 118/0/1 (upgrade from 0.4.0). No AppImage.
- Owner page: https://claude.ai/artifact/HgzJnGzbn1BeNSBPfBex2r (db doc
  `tests/print-dev1`). Open: the owner's test, a real print measured on
  the HP printer, choices C1–C5, N1.

## 2026-12-05 — Print Photos: owner feedback and redesign proposal

- The owner rejected the 0.5.0~dev.1 design without testing it in depth:
  it belongs into the image viewer, no system file dialog, a large crop
  with zoom, no margins, real lab sizes and fewer presets (details in
  `dev/PRINT-PLAN.md` §8).
- Research: metric photo sizes are inch sizes (10 × 15 = 10.2 × 15.2 cm);
  the margin was Panero's own 5 mm default; Borderless works by
  overspray (Canon, Epson).
- Proposal page with mockups in the editor's style (Crop tab, Sheet tab,
  photo strip) and questions R1–R7:
  https://claude.ai/artifact/NdZyzckNddyAeZVxGvkzh5 (db doc
  `decisions/print-redesign`). Nothing implemented yet; next: the
  answers (D-052), then `0.5.0~dev.2`.

## 2026-12-05 — Print mode in the image viewer (D-052), test build 0.5.0~dev.2

- The owner answered the redesign page (R1–R7 all as recommended, the gap
  adjustable) and asked for the system title bar back; recorded as D-052.
- Built (`dev/PRINT-PLAN.md` §8): `PaneroPrintMode` in ImageViewer (header
  with Close, Crop | Sheet and the main button; panel; printers, papers,
  outputs), `PaneroPrintCropView` (photo behind a fixed frame, zoom at the
  pointer, drag, reset), the sheet view without its small crop, the strip's
  print badges (✓, +, "2×"), drops in Print mode, Print… in the file menu
  opening the viewer in Print mode. The separate window is removed.
  Presets are the real lab sizes; margin and gap 0; Borderless chosen when
  a photo fills the paper and the printer has it.
- Title bar: `main.cpp` makes Panero a Wayland window on GNOME only when
  Settings › Appearance › "Wayland window" is on (`Panero Appearance` /
  `Wayland Window`, default off); the test profile is now set before
  that setting is read.
- Found: mawk compares "0.065" as 0 under a German LC_NUMERIC; test
  scripts compare numbers with `LC_ALL=C awk`.
- Tests: ctest 23/23 (paneroprinttest 12), print 39, panel 73, fileops 17,
  quickview 40, imageviewer-panel 19, imageviewer-view 10, help 34.
- Test build 0.5.0~dev.2 (tag `v0.5.0-dev.2`, local): 22/22 in the build,
  lintian without E/W, test-deb 118/0/1 (upgrade from 0.4.0).
- Owner page: https://claude.ai/artifact/XV5NxFchua9uZcDKyodQcR (db doc
  `tests/print-dev2`). Not testable here: a real printer's Borderless.

## 2026-12-05 — Owner test of 0.5.0~dev.2 and the Print / Photo Sheet proposal

- Owner results (db doc `tests/print-dev2`): sizes, the strip, A4
  borderless, PDF and lab files and the Wayland switch work. Problems:
  - P1/P5: Print… should be the normal print of the photo shown (size,
    printer); mixing sizes on a sheet should be a separate command, also
    from the file manager.
  - P2: one crop in Panero: the print crop must behave like Edit › Crop;
    zoom in Edit › Crop like in Adjust; straighten, rotate, flip for print.
  - P7: the aim is a 10 × 15 sheet with several sizes, saved as an image
    for a dm/BIPA kiosk (also the owner's chat message: sheets as images,
    not only PDF).
  - Notes: + on a thumbnail placed the photo only after clicking it (the
    pixel size was read only when the photo was shown); show cropped vs
    only added in the strip, or add by cropping; bigger sheet arrows;
    wheel scrolls through sheets, Ctrl+wheel zooms; a removed photo keeps
    its crop for the session; selection on the sheet only a frame;
    remove "Print a test sheet"; Arrange Again as a button.
  - T1: both window variants looked the same, edges hard to grab, a
    different pointer. Wayland and drops must stay.
- Found for T1: Ubuntu's Qt 5.15.13 has no "ignore Wayland on GNOME" rule
  (no such string in libQt5Gui), so Qt picks Wayland itself; `main.cpp`
  only forced Wayland when the switch was on, never X11 when off, so the
  switch did nothing on the owner's system (the running Panero has
  `libqwayland-generic` loaded, no `Wayland Window` key). QGnomePlatform
  0.9.2's title bar has a 1 px resize border; on Wayland Qt reads
  `XCURSOR_THEME`/`XCURSOR_SIZE` only, so it shows the "default" theme
  (Adwaita, 32) instead of GNOME's Bibata-Modern-Ice 24. Also: on GNOME
  without QGnomePlatform Panero would get Qt's plain Wayland title bar.
- Proposal page https://claude.ai/artifact/WhSZ3vPQwFAQmk6gminwVg (db doc
  `decisions/print-sheet`): Print… (one photo per paper, Fill the paper
  first) and Photo Sheet… (sheets stacked, JPEG per sheet for labs), the
  crop as Edit's Crop step (ratio locked to the size, zoom also in Edit),
  strip badges filled/hollow ✓, a 2 mm edge on lab JPEG sheets, the window
  as Wayland with GNOME's pointer theme and an 8 px grab band using
  `QWindow::startSystemResize`. Nothing implemented yet.

## 2026-12-05 — Print… and Photo Sheet… (D-053), test build 0.5.0~dev.3

- The owner answered `decisions/print-sheet`: S1–S4, T1, N1 as
  recommended; S5 = b (JPEG sheets without an edge, "just at home for
  the limited printers"); notes: cropped badge filled green, and every
  added photo arranges the sheets again. Recorded as D-053.
- Built (`dev/PRINT-PLAN.md` §9): `PaneroPrintMode` rewritten for two
  kinds (Print, Sheet) with one panel whose sections are reordered per
  kind; the crop step on its own `PaneroImageCanvas` with
  `PaneroCropTools` (shared with Edit's crop; `PaneroImageOps::turned` and
  `flipped` moved out of the editor panel); crop zoom in the canvas (also
  in Edit); `PaneroPrintItem` keeps the print's turns, flips, angle and
  frame; the sheet view stacks the sheets (wheel, Ctrl+wheel, sheet bar);
  `separatePhotos` and upright packing for Print…; the old crop view and
  the test sheet are removed. Viewer: a Print header button with a menu,
  Ctrl+Shift+P; file menu: Print… and Photo Sheet….
- Fixed: + in the strip now arranges and shows the photo at once (the
  sheet previews are cut when the photo is read); the viewer's zoom keys
  went to the hidden photo in Print mode (now the sheets' or the crop's).
- Window (T1): on GNOME Wayland with Qt's Wayland plugin and
  QGnomePlatform Panero sets `QT_QPA_PLATFORM=wayland;xcb` (otherwise
  `xcb`), takes `XCURSOR_THEME`/`XCURSOR_SIZE` from
  `org.gnome.desktop.interface` (GIO loaded at run time, schema and keys
  checked first), and `PaneroResizeBand` adds the 8 px band (3 px over a
  scroll bar, 22 px corners) calling `startSystemResize`. The Settings
  switch "Wayland window" is gone.
- Tests: ctest 23/23 (paneroprinttest 13), print 56+, imageviewer-editor
  11, imageviewer-view 10, imageviewer-panel 19, panel 67, settings 24.
- Test build `dist/panero_0.5.0~dev.3-1_amd64.deb` from 17f3fb3b3, tagged
  `v0.5.0-dev.3` locally (no release): build tests 22/22, lintian without
  E/W, test-deb 118/0/1 (upgrade from 0.4.0; codec fixtures not supplied).
  Window tests on the final build: print 57, imageviewer-editor 11, -view
  10, -panel 19, panel 73, settings 24, help 34. Owner test page
  https://claude.ai/artifact/4yaBKDew6v5A4xZ47ZXwV7 (db doc
  `tests/print-dev3`).

## 2026-12-06 — Owner test of 0.5.0~dev.3; proposal for the fixes

- Owner results (db doc `tests/print-dev3`): P1, P2, P4, P5, S3, S4, E1
  work; P3 (10 × 15 on A4, measured) at the end; S5 not tried. Problems:
  S1 the Print button's menu arrow is too small (a click should open the
  menu); S2 Save JPEG names the files itself (wants a name and a folder,
  prefilled); T1/T2 wants the X11 title bar together with drops into the
  Flatpak apps, otherwise keep Wayland. Notes: the size chips also in the
  crop panel, Custom always shown with grayed fields, Enter applies the
  typed size, "3.5 × 4.5" instead of "Passport". Later message: closing
  the window during Photo Sheet loses everything; it should ask.
- Proposal page https://claude.ai/artifact/KFQeHVWGxYnnkrzr1sHSyn (db doc
  `decisions/print-dev3`): S2 Panero's Save popup (a) or the system dialog
  (b); C1 ask on close (a), only in Photo Sheet (b), or keep a draft (c);
  T1 keep Wayland (a), later Panero's own title bar (b), X11 back (c);
  N1 test build 0.5.0~dev.4 (a) or merge directly (b).
- Owner answers (db doc `decisions/print-dev3`): all as recommended →
  D-054. Built (`dev/PRINT-PLAN.md` §10): Panero's Save popup
  (`ImageViewer/paneroprintsavedialog.*`: name filled in and selected,
  folder choices with Other folder…, numbered files, replacing only after
  asking; `PaneroPrintRender::plannedNames`, `writeImages` takes the file
  names); closing the viewer with unsaved print work shows the mode again
  (`PaneroPrintMode::resume`) and asks Save… / Close Without Saving /
  Cancel (Close and Esc only leave the mode, the work stays for the
  session, so they do not ask); the Print button opens its menu on click
  (chevron measured as for a split button); the crop panel borrows the
  size box; Custom's fields always shown, disabled until chosen (a click
  chooses Custom); Enter applies a typed size (found: the viewer's Return
  shortcut for remote photos took the key; now enabled only while a
  photo waits); passport chip "3.5 × 4.5".
- Test build `dist/panero_0.5.0~dev.4-1_amd64.deb` from 50dc08af3, tagged
  `v0.5.0-dev.4` locally (no release): build tests 22/22, lintian without
  E/W, test-deb 118/0/1. Window tests: print 77 (new: Print menu, Save
  popup with typed names, numbering and replacing, Custom click and
  Enter, sizes in the crop step and Cancel, closing asks: Close Without
  Saving, Cancel, Save… then closing), imageviewer-editor 11, -view 10,
  -panel 19, panel 73, settings 24, help 34; ctest 23. Owner test page
  https://claude.ai/artifact/8wcsLJYU3qL5rysTpWGU1y (db doc
  `tests/print-dev4`).

## 2026-12-06 — Owner's 0.5.0~dev.4 test; calibration prepared

- Owner's test (db doc `tests/print-dev4`): B1, Z1–Z3, V1–V3, C1, C2 work;
  P3 and S5 not tried. N1 (a) merge into `main` (no release), but first
  calibrate: charts to print and measure on A4, a plan, and a check that
  10 × 15 is the lab's size.
- Calibration (`dev/PRINT-PLAN.md` §11): `dev/scripts/make-print-charts.py`
  (charts in `dist/calibration`, not committed); unit test
  `calibrationChain` (5 × 6 on a 10 × 15 sheet JPEG, then that JPEG at
  10 × 15 on A4: 50 × 60 mm; paneroprinttest 14/14). Lab size: 10 × 15 is
  4 × 6 in at labs (CEWE 10.2 × 15.2 cm, Epson 102 × 152 mm), as in Panero.
- Owner page https://claude.ai/artifact/5Pv5eCHepe5VB9cjNvkStX (db doc
  `tests/print-calibration`, M1–M8 with measured width and height).

## 2026-12-06 — Product direction, round 1 (Phase 24, planning)

- Owner's brief: research and plan Panero's future as a file manager with
  integrated everyday tools (PDF, video and audio, Markdown, more), the
  workflows between them, standalone tools with their own icons, the
  architecture and Qt 6/KF6; two decision rounds, then a master plan for
  an autonomous implementation agent. No implementation in this process.
- Read: AGENTS.md, PLAN, ARCHITECTURE, STYLE, IMPROVEMENTS, the decision
  index and D-033…D-054, the latest LOG, the owner's notes. Measured: the
  `panero` binary links Poppler, Qt Multimedia, Exiv2 and
  KSyntaxHighlighting at every start (162 libraries); Panero's own code is
  about 46,000 of 127,000 lines; upstream's KF6 port (v2.8.1..v2.9.0) is
  451 commits over 335 files under `app/`. Checked on the host: `libmpv2`
  0.37, `libqpdf-dev` 11.9, `libpoppler-qt5-dev` 24.02,
  `libkf5filemetadata3` 5.115 in Ubuntu 24.04.
- Research (web): Ubuntu 26.04 ships Qt 6.10/KF6 6.24 and keeps Qt 5.15
  and KF5 5.116 as legacy; Zorin OS 19 not announced; Debian plans to drop
  KF5 in its next cycle; MSYS2 has current KF6; macOS Quick Actions,
  Directory Opus, GNOME's new apps, Haruna/libmpv, qpdf, Poppler.
- Wrote `dev/DIRECTION-2026-12.md` (summary, history, 15 rules from the
  owner's decisions, identity, workflows, 45 evaluated functions,
  boundaries, the tool family, architecture A1–A6, Qt 6 options,
  autonomy rules, questions). Drew icon drafts for Panero PDF, Player and
  Text (`dev/mockups/tool-icons/`). Fresh viewer screenshots with the
  desktop's sample photos (`dev/scripts/make-viewer-screenshots.sh`).
- Decision page https://claude.ai/artifact/Cmfon5x947Eav5HGCcVorP (db doc
  `decisions/direction-round1`, 18 questions; the owner page template got
  multi-choice questions on this page only). Waiting for the owner.


## 2026-12-07 — Round 1 answered (D-055); the base measured, round 1b (Phase 24, planning)

- The owner submitted round 1 (db doc `decisions/direction-round1`).
  Everything was answered as recommended, with these additions:
  - more photo and file-management functions (PH-5/7/8/9, FM-4/5/6/8/9/10);
  - FM-7 rejected;
  - notes on content search, crash safety, FM-8, the first start and the
    viewer's polish.

  Recorded as D-055. The owner reopened A4: port to Qt 6 first, or
  start again from a newer Krusader?
- Measured (nothing changed on any branch):
  - `git fetch upstream`: 2.9.0 (2024-12-30) is the newest release;
    `master` has 140 changes since then (about 40 bug fixes Panero lacks)
    and needs Qt ≥ 6.5 and KF6 ≥ 6.7.
  - Upstream's port from 2.8.1 to 2.9.0 is about 5,000 changed lines plus
    one clang-format commit (25,000 lines).
  - Trial merges:
    - `git merge-tree` plain: 227 conflicting files.
    - In a scratch worktree, with `-X ignore-all-space`: 210 files.
    - With Panero's side formatted like upstream (clang-format 18 with
      ECM's `clang-format.in` reproduces 56 of 60 sampled files): 119
      conflict points in 67 files for v2.9.0, and 198 in 77 for `master`.
  - Panero's own modules (186 files, about 48,000 lines) conflict nowhere
    and have about 50 Qt 5-only spots.
  - Zorin OS 18.1 (`apt-cache`): Qt 6.4.2 and no KF6 packages. Current
    KF6 needs Qt 6.8.
- `dev/DIRECTION-2026-12.md` section 9.4 has these results, the options
  and the recommendation:
  - B1a: merge upstream rather than start fresh.
  - B2a: switch when Zorin has KF6 or a trigger fires, following five
    rules until then.
  - B3a: take upstream's fixes over now.
- The round 1b page https://claude.ai/artifact/D6xgjj5js5knN6Fvjrz3te (db
  doc `decisions/base-round1b`; source `build/owner-page-base-r1b/`, not
  committed) has a timeline and the three questions.
- Records updated:
  - `dev/PLAN.md`: Phase 24 and Known problems (the owner's two bugs,
    and the Print "Open" button that starts the system file manager);
  - `dev/OPEN-QUESTIONS.md`;
  - `AGENTS.md`.
- Next:
  - The owner answers round 1b, which becomes D-056.
  - Then the approved rules and architecture move into STYLE.md,
    ARCHITECTURE.md and IMPROVEMENTS.md.
  - Then round 2 in a fresh session, which becomes D-057.

## 2026-12-07 — Round 1b answered (D-056); direction moved into the records

- The owner answered round 1b as recommended. B1: merge upstream
  Krusader, no fresh start. B2: switch to Qt 6 when Zorin has KF6 or a
  trigger fires. B3: take upstream's fixes now. Recorded as D-056.
- The approved direction is now in the authoritative documents:
  - `dev/STYLE.md`, "Rules for every tool": the 15 rules, with the viewer
    as the starting point, not the model;
  - `dev/ARCHITECTURE.md` section 7: the tool family in one process, the
    tool kit, plugins loaded on first use, the engines, crash safety, and
    the Qt 5 rules until the switch;
  - `dev/IMPROVEMENTS.md`: PH-10 and FM-12 as ideas, and FM-7, PH-11 and
    a fresh start as rejected.
- Next: round 2 (specifications, workflows, real-build mockups) → D-057.

## 2026-12-07 — Round 2: specification, real-build mockups, decision page (Phase 24, planning)

- `dev/TOOLS-SPEC.md`: the functional specification of the approved
  direction. It covers the tool kit and the window anatomy; the polish of
  the viewer (K-1–K-7, found in today's screenshots); Quick View, F3 and
  Enter; Panero PDF (steps 1 and 2); Player and videos in Photos; photo
  work (PH-2 … PH-9); file management (FM-1 … FM-11); crash safety
  (operations journal); the first-start assistant; Markdown; and the
  budgets.
- Two facts checked on this machine shape the specification:
  - GNOME's LocalSearch/Tracker is running and indexes the text of
    documents, which gives the fast path for "search inside documents".
  - Ctrl+F is already Krusader's in-panel search bar, which FM-2 grows
    from.
- Mockups were shot from the real build, not drawn:
  - They live on the local branch `mockup/round2` (commit `fccd4032f`,
    never merged), where `PANERO_R2_MOCKUP` turns the viewer into the PDF
    layouts A/B, the Pages grid, the Player controls A/B and Trim, using
    the real header, buttons, segmented control and floating panel.
  - The sample PDF is fictional, made with LibreOffice in a throwaway
    profile. Shots were taken under Xvfb with a throwaway home, in light
    and dark.
  - Today's viewer screenshots carry numbered markers for the polish
    list.
- During the shoot the desktop session crashed: the USB dock
  disconnected at 09:08:14 and gnome-shell hit a mutter assertion
  (`meta_window_get_work_area_for_logical_monitor`). This was not caused
  by the mockup run (Xvfb, its own D-Bus); all 12 shots were already
  done.
- The round 2 page https://claude.ai/artifact/Hi4gvWN4sUf86hk3N8ynzB (db
  doc `decisions/round2`; source `build/owner-page-round2/`) has 16
  questions and the proposed phases 25–31.
- After switching back to `feature/print-photos`, the build was rebuilt
  and restaged; the staged binary has no mockup code.
- Next: the owner answers → D-057, then the master plan in `dev/PLAN.md`
  with the handoff and the starting prompt.

## 2026-12-07 — Round 2 answered (D-057); master plan and handoff (Phase 24 done)

- The owner answered round 2 (db doc `decisions/round2`) as recommended,
  except PH1: imports go to `Pictures/YYYY-MM`. Recorded as D-057, and
  `dev/TOOLS-SPEC.md` was updated to the answers and is now the approved
  specification.
- The master plan is in `dev/PLAN.md`, "Master plan: the tool family":
  - a handoff ("How to work": reading order, branches, working on its
    own, seven stop conditions, design checkpoints, test builds,
    recovery, end-of-phase duties, budgets);
  - phases 25A (base and robustness; it can start before Phase 23 merges
    because it does not touch the viewer), 25B (tool kit and the polished
    Photos, after Phase 23), 26 (PDF), 27 (Player and videos in Photos),
    28 (photo work), 29 (finishing touches), 30 (file manager) and 31
    (Text), plus the Qt 6 phase when triggered;
  - each phase has its checklist, acceptance and test build;
  - what is outside the plan.
- Checked on this machine:
  - `gst-launch-1.0` with `x264enc`, `vp8enc` and `webmmux` is there, so
    test media can be generated;
  - `qpdf` and `libmpv-dev` are not installed, so the owner installs them
    at the start of phases 26 and 27.
- Phase 24 (planning) is done. Starting prompt for the implementation
  session:

  > Implement Panero Phase 25A (Base and robustness). Read AGENTS.md,
  > then in dev/PLAN.md the master plan's "How to work" and Phase 25A,
  > dev/TOOLS-SPEC.md sections 5.6, 6, 8 and 9, and dev/ARCHITECTURE.md
  > sections 4 and 7. Create branch feature/p25a-base from
  > feature/print-photos (Phase 23 is not merged yet) and do not change
  > the image viewer. Work through the checklist on your own; stop only
  > for the listed stop conditions. Finish with test build 0.6.0~dev.1
  > and an owner test page. Do not publish a release.

## 2026-12-07 — Phase 25A started (branch `feature/p25a-base`)

The owner asked to start implementing right away in the same session.
Branch `feature/p25a-base` from `feature/print-photos` (42b7a4264); the
image viewer is not touched.

- **Upstream fixes** re-checked against `upstream/master` 3b4029cb8.
  Phase 1b (`dev/BACKPORTS.md`) had covered nearly all of them; a plain
  cherry-pick of the 38 fixes since 2.9.0 duplicated two of those
  backports and brought in three the table deliberately skips or leaves
  for the owner, so that attempt was dropped. Four were new:
  - taken: sort comparator strict weak ordering (b0c17fb41), gz names
    with spaces in krarc (89ad1c824, verified with kioclient5: "my
    notes.txt.gz" listed "my" before), middle-click closes two tabs
    (4b7f16ca6, Qt ≥ 6.11 only, taken for the Qt 6 port);
  - skipped: 14efc615b (re-adds a line Panero still has), 257c71c1b
    (refactoring).
  Five behaviour changes in the table's "Owner decision" part are still
  open; they go on the 0.6.0~dev.1 test page.
- **Activity flyout stayed open** (owner's bug): the pointer passing over
  it switched the automatic closing off for good; the close timer gave up
  when the pointer was over it; cloud transfers counted like file jobs.
  Now only a click, key or wheel keeps it; the pointer postpones; only
  file jobs count. `gui-jobs-test.sh` got a hover case that fails on the
  old code (27/27 pass now).
- **Cancelled ZIP left its partial file** (owner's bug): packing now
  writes into a hidden `.panero-pack-XXXXXX` folder next to the archive
  and moves the complete archive (or all volumes) into place; cancel or
  failure removes the folder (also Info-ZIP's own `zi*` temp file). An
  existing archive the packer adds to is copied there first and stays
  untouched until the end. New `paneropacktest` (3 cases fail on the old
  code).
- **Cancelled copy:** checked that KIO (KF5) already removes the `.part`
  file when a copy job is killed (killed at 60 and 120 ms of a 150 ms
  copy to tmpfs: nothing left). No change needed.
- **Operations journal** (`app/JobMan/paneroopjournal.*`): begin/end
  lines for copy, move, delete, pack and unpack in
  `~/.local/state/panero/operations.jsonl` (background thread, fsync,
  0600, no passwords); `checkAtStart()` finds operations that never
  ended and their partial files (`.part` files written after the start,
  the packer's work folder). New `paneroopjournaltest` and
  `dev/scripts/gui-crash-test.sh` (Panero killed by PID during a
  40000-file copy; the next start finds it; 8/8).
- ctest 25/25.

Next in 25A: the question for interrupted operations (Continue, Remove
Partial Files, Keep) needs the `PaneroPopup` family, so FM-11 (inventory,
then the family) comes next; then port-ready flags, plugins and the tool
service, Markdown in Quick View, test tools, test build 0.6.0~dev.1.

## 2026-12-07 — Phase 25A: pop-ups (FM-11) and interrupted operations

- **PaneroPopup / PaneroMessage** (`app/Dialogs/paneropopup.*`,
  `paneromessage.*`, library `PaneroPopups`): the delete question's
  design for every question and message. Non-modal and movable; blocks
  input to Panero's other windows itself; a pop-up asked while another
  waits or while a classic modal dialog is open sits on top of it.
  `PaneroMessage` has KMessageBox's calls with the same answers and
  "Do not ask again" store, and splits a message into a bold heading and
  the text. All 276 KMessageBox calls in `app/` (57 files, the viewer
  excluded) were switched mechanically; the delete question is rebuilt
  on PaneroPopup. The accent comes from the theme through
  `PaneroPopup::setAccentProvider()` in `main()`.
- **Interrupted operations**: a notice at start ("A copy to R was
  interrupted · Show") and the same line in the Activity until decided;
  Show asks per operation. Copy/move: Continue (removes the partial
  files in the background, then copies what is missing into the existing
  folders, skipping files already there), Remove Partial Files, Keep as
  It Is. Packing: Remove Partial Files, Keep. Delete/unpack: Keep only.
  **Agent decision:** no Continue for deleting (it would delete without
  its own question) and unpacking (what was extracted is not known).
- KIO detail: `CopyJob::setAutoSkip()` also skips existing folders as a
  whole; Panero answers only the file conflicts through its own
  `KIO::AskUserActionInterface` placed in front of KIO's handler
  (KF5 ≥ 5.78 asks that, not the JobUiDelegateExtension).
- Tests: `paneropopuptest` (14), `gui-crash-test.sh` 15/15,
  `gui-jobs-test.sh` 27/27, `gui-panel-test.sh` 73/73, ctest 26/26.

Next: FM-11 inventory of the remaining dialogs with screenshots, then
a design build page for the owner; meanwhile the parts that need no
design OK: port-ready flags, plugins and the tool service, Markdown in
Quick View, test tools.

## 2026-12-07 — Phase 25A: FM-11 inventory, port-ready code, tools as plugins, Markdown, test tools, 0.6.0~dev.1

- **FM-11 inventory and design page:** `dev/scripts/gui-dialog-inventory.sh`
  photographs 29 dialogs in light and dark (opened through KXmlGui's
  D-Bus `activateAction`, a fresh Panero for each). Prototypes of the
  pop-up versions (New Folder, File exists, Copy, Compress, Split,
  Properties, password) live only on the local branch `mockup/fm11`
  (`PANERO_FM11_MOCKUP=<name>`; never merge). Design page for the owner:
  https://claude.ai/artifact/NwGb3cuybiM8uivNsXJhUr, questions P1–P8,
  answers in its database doc `decisions/fm11-popups`. Found on the way:
  F5 with two panels still uses Krusader's `KUrlRequesterDlgForCopy`
  (Panero's destination dialog only in one-panel mode); wrong titles
  "Panero::Splitter", "Panero::Synchronize Folders", "ActionMan - …",
  "MountMan - …" and "Konfigurator" in the Locate message (fixed only
  after the owner's P8 answer). No dialog is converted yet.
- **Port-ready code:** `panero_port_ready(target)` (top `CMakeLists.txt`)
  sets `QT_DISABLE_DEPRECATED_BEFORE=0x050F00` and
  `KF_DISABLE_DEPRECATED_BEFORE_AND_AT=0x057300` on Panero's own files
  (68 of 70 outside the viewer). `app/compat/paneroqtcompat.h` wraps the
  event positions, `enterEvent` and the text codecs. `PaneroMessage::
  yesItem()/noItem()` replace `KStandardGuiItem::yes/no`;
  `KX11Extras::forceActiveWindow`; `QButtonGroup::idClicked`. Exempt
  until their phase: `paneroquickviewdata.cpp` (Poppler-Qt5, Phase 26),
  `panerodefaultfilemanager.cpp` (`KWindowSystem::setUserTime`, Qt 6
  phase); the image viewer was not touched (25B).
- **Tools as plugins** (`app/Tools/`): `PaneroTools` (D-Bus `/Tools`:
  `open`, `available`, `loaded`), `PaneroToolPlugin` (interface
  `io.github.norbcraft.panero.ToolPlugin/1`, `tools/panero_<tool>.so`),
  `PaneroToolIdentity` (desktop file name and WM_CLASS per tool), the dev
  plugin `panero_test` (installed only with
  `-DPANERO_INSTALL_TEST_TOOL=ON`). `panero --tool photos|pdf|player|text
  FILE [--position P]`; `--image-viewer` is the alias of `--tool photos`;
  a missing tool exits with 2 and a message. `.desktop` files and icons
  for pdf, player and text with `NoDisplay=true` and no MIME types yet.
  The only viewer-side change: `PaneroImageViewerService::isIdle()`.
- **Markdown in Quick View:** `QTextDocument::setMarkdown` (GitHub
  dialect) up to 512 KB, Formatted/Source switch kept for the session,
  pictures only from local, non-slow paths, links through the desktop.
- **Test tools:** `dev/scripts/lib/tool-window-test.sh` (shared helper),
  `dev/fixtures/` + `dev/scripts/make-fixtures.sh` (PDFs, H.264/VP8
  videos, five audio formats into `build/fixtures`),
  `dev/scripts/budget.sh`. Measured: start to window 281 ms (median of
  5) against 274 ms for the installed 0.5.0~dev.4 (+2.6 %, budget 5 %);
  idle RSS 172 MB against 171 MB; no plugin loaded at start.
- **Qt 6 triggers** checked: Zorin OS 18 offers no KF6 (no
  `libkf6kio-dev`); none fired.
- **Version 0.6.0-dev.1** (CMake, metainfo, What's New,
  debian/changelog).
- Tests: ctest 27/27; window tests panel 73, jobs 27, crash 15,
  quickview 43, tools 19, dialog 4, fileops 17, filemanager 21, raise 6,
  rename 2, settings 24, help 34, look 30, viewer harness (499 images),
  viewer activation and Open With, cloud freeze: all pass.
  `gui-followup-test.sh` stops at its stale click (Known problems; same
  on 0.5.0~dev.4).
- Quick View Markdown: a picture that is not shown (web, cloud drive,
  missing, too large, unreadable) is a small labelled box instead of
  Qt's broken-image icon.
- Test build `dist/panero_0.6.0~dev.1-1_amd64.deb` from 206229449
  (`build-deb.sh --ref HEAD`), tagged `v0.6.0-dev.1` locally (no
  release): build tests 26/26, lintian without E/W, test-deb 118/0/1;
  the package has the tool `.desktop` files and icons, not the test
  plugin. Owner test page
  https://claude.ai/artifact/VTXbk9oNWpUTnr7pXpKmzs (db doc
  `tests/p25a-dev1`): 12 checks, the five backport decisions of
  `dev/BACKPORTS.md` (B1–B5, with checks V1/V2 for B4/B5) and the next
  step.

Next: the owner's answers on both pages (FM-11 `decisions/fm11-popups`,
test `tests/p25a-dev1`); then convert the dialogs as decided, fix what
the test reports, apply the backport decisions, and close Phase 25A.

## 2026-12-08 — Owner's calibration prints; fix proposal

- Charts made white (no tints) at the owner's request (93db7e196).
- Owner's results (chat): portrait prints measure exactly; the saved
  10 × 15 JPEG has the right size. Landscape sheets print wrong on the HP
  (`setUpPrinter` sends a landscape `QPageLayout`); the HP's right edge
  cuts about 2.5 mm more than its reported minimum margin; Print's
  "JPEG Files for a Photo Lab" shows no paper and does not say so.
- Proposal https://claude.ai/artifact/GGAcud8N9bjrTiTGZKDMrr (db doc
  `decisions/print-calibration`): L1, E1, J1, N2.

## 2026-12-08 — D-058 built; test build 0.5.0~dev.5

- Owner's answers (db doc `decisions/print-calibration`): L1, E1, J1, N2
  all (a); E1 only at the right and bottom. Recorded as D-058. The HP
  reports 2.96 mm margins (IPP); 6 mm is used, as 5 mm would still cut.
- Built (`dev/PRINT-PLAN.md` §12) on `feature/print-photos` in the
  worktree `.claude/worktrees/print-photos`, because the main checkout is
  on `feature/p25a-base` (Phase 25A). Two earlier records commits
  (93db7e196, 8e7b02305) had landed on p25a-base; they are copied here
  (f4e05fba8, ff2457ff4), so merging print-photos into p25a later may
  show small LOG/PLAN conflicts.
- Unit tests `printerEdge`, `landscapeOnUprightPage` (prints through
  QPrinter to PDF, rasterised with pdftoppm). Window test 83/0 (Sheets
  as JPEG in Print, the No paper note); the geometry trace is now queued
  after the layout pass.
- Package `dist/panero_0.5.0~dev.5-1_amd64.deb`, tag `v0.5.0-dev.5`:
  build tests 22/22, lintian without E/W, test-deb 118/0/1. Owner page
  https://claude.ai/artifact/XR1ZfdecVveaTzSANVYEEE (db doc
  `tests/print-dev5`).

## 2026-12-08 — 0.5.0~dev.5 passed; Print merged into main

- Owner's test (db doc `tests/print-dev5`): L1, L2, E1, J1 work. Phase 23
  (Print Photos) merged into `main` without a release (N1, N2). The
  Phase 25A branch `feature/p25a-base` still has to take `main`.

## 2026-12-08 — Main merged into 25A; D-059 converted (FM-11)

- `main` (Print Photos, 0.5.0~dev.5) merged into `feature/p25a-base`
  (7d1d00854): only version and record files conflicted. The branch is
  now the one app with everything.
- The owner confirmed the FM-11 answers (D-059, 9e7d803a3): P1–P8 (a),
  P4 (b): Enter = Keep Both. All converted (gui-popups-test 34 checks,
  light and dark):
  - P8 titles and texts (147581684); the pop-up parts
    `paneropopupparts.*` (fields, chips, segments, form, More options,
    `PaneroFieldPopup`);
  - P1 one-field questions (d199326d6);
  - P2, P3/P4, P7 (81bfe5ca8, 839eb8eeb): `PaneroCopyPopup` replaces
    `PaneroDestinationDialog` and KUrlRequesterDlgForCopy;
    `PaneroAskUser` answers KIO's file-exists and cannot-read questions
    for every job (installed as the default job UI delegate factory);
  - P5 (774291554, 2dacd5825): Extract and Combine (folder question),
    Split, Folder Sizes, Mark by Pattern, Connect to Server, Compress,
    Checksums; PackGUI, SplitterGUI, KrCalcSpaceDialog, newFTPGUI and the
    checksum wizards are gone;
  - P6 (44950ce21): Properties of one item.
- Deviations from the design page, on purpose:
  - "Same for the others already there" has no number: KIO asks one file
    at a time and does not say how many are left;
  - Keep Both names "a (1).txt" (KDE's rule), not "a (2).txt";
  - Keep Both is the filled button (it is Enter); Replace is next to it;
  - the cannot-read question also has Stop;
  - the archive password is no longer written to KWallet ("Remember
    until Panero closes"); an existing KWallet entry is still read;
  - Connect to Server has no password field: the sign-in asks, so no
    password is remembered (D-016 R3);
  - Folder Sizes can go on "In the Background" (the Size column fills);
  - Compress shows an archive that is there in the pop-up (verb Replace
    or Add to It) instead of a second question;
  - Split's question about parts that are there has no Keep Both (parts
    keep their names); Enter = Stop.
- Found and fixed on the way:
  - an open Activity flyout (a Qt::Popup) took every key, so a question
    shown under it was deaf: a pop-up closes open popups first;
  - a path field's completion list (QCompleter, no parent) counted as
    "not the pop-up's", so typing stopped after the first "/";
  - Unpack, Pack, Test, the archive job's copy, the viewer's save and the
    mount jobs set a plain `KIO::JobUiDelegate`, bypassing Panero's
    questions; they use `KIO::createDefaultJobUiDelegate()` now;
  - one-panel F5 no longer suggests a pinned folder it guessed: only a
    folder used before.
- Print "Open" fix: the notice says "Show in Panero" (folder in a panel,
  files selected); `revealViewedPhoto` moved to
  `PaneroViewerController::reveal` and serves the viewer opened from a
  panel too. gui-print-test 85/85.
- A pop-up's window title is its heading (screen readers; tests find it).
- Found in the full run and fixed (1eb932a51): a typed path whose
  completion list was still open needed two Enters (the list ate the
  first); Enter with nothing chosen in the list now presses the pop-up's
  button (`PaneroPathField::eventFilter`); gui-fileops-test answers the
  Extract pop-up, gui-popups-test types a folder without "/" so the list
  is open. Checksums: one pop-up width (760 px) for every method, the box
  measured after layout, sideways scrolling only for longer lines (the
  pop-up fixes its size when it opens, so a wider box was clipped).

## 2026-12-08 — Test build 0.6.0~dev.2

- `dist/panero_0.6.0~dev.2-1_amd64.deb` from 1eb932a51 (local tag
  `v0.6.0-dev.2`, not pushed): 26/26 autotests in the container, lintian
  one info (the known unused override); test-deb 118 passed, 0 failed
  (1 skipped: no image fixtures), upgrade from 0.6.0~dev.1.
- Window tests on the final build: panel 75, pop-ups 34 in light and 34
  in dark, print 85, jobs 27, filemanager 21, fileops 17, crash 15,
  quickview 43, tools 19, raise 6, dialog 4, rename 2; ctest 27/27.
- Budget: start to window 291 ms (median of 5), idle RSS 170 MB; the
  installed 0.5.0~dev.5 measured 322 ms, 170 MB the same way.
- Owner page (same link as dev.1, now `tests/p25a-dev2`):
  https://claude.ai/artifact/VTXbk9oNWpUTnr7pXpKmzs — 26 checks (D1–D12
  pop-ups, P1–P2 Print, the dev.1 checks C, Q, O, V), the backport
  decisions B1–B5 and N1 (next step). Pictures from gui-popups-test.

## 2026-12-11 — Owner pages as local files

- Why: the owner may run Claude Code on another account than their own
  claude.ai account; an artifact and its answers belong to the account
  that published it, so a session on the other account can neither open
  the page nor read the answers.
- `dev/pages/template.html` (from the 0.6.0~dev.2 page) and
  `dev/scripts/owner-page.py`: a JSON spec (`dev/pages/<id>.json`) becomes
  one self-contained HTML file in `build/owner-pages/` with the pictures
  inside (the owner's Firefox is a Flatpak that only receives the one
  file, not a folder beside it). Opened from the disk the page keeps the
  answers in the browser, **Save results** writes `<id>-results.json`
  (answers and the readable summary) to the Downloads folder, **Load
  results…** fills it again; pictures enlarge on a click. On claude.ai the
  same page still saves to its database (Submit). The summary names the
  spec, so a session has the full questions with the answers.
- Fixed in the template: a long command pushed its Copy button out of the
  card (`.card > * { min-width: 0 }`).
- `dev/scripts/owner-page-test.py`: the page in WebKitGTK under Xvfb
  (private context, nothing kept on the disk): local mode, rows and
  cards, pictures, zoom, marks and count, Save results, the file's
  contents, a fresh page, Load results, a file of another page refused;
  14/14, three runs in a row.
- `dev/pages/p25a-dev2.json`: the 0.6.0~dev.2 page as a spec;
  `dev/pages/owner-test-page.html` (the old template) removed; README in
  `dev/pages/`, CONTRIBUTING §7 and the test table updated.

## 2026-12-11 — 0.6.0~dev.3 fix round (D-060)

The owner's results of 0.6.0~dev.2 and decisions are D-060. Done, each
with a window test:

- **C1** a continued copy ended with smaller files: KIO's local copy
  writes straight to the final name (no `.part`), so a kill leaves a
  shorter file under the real name, and Continue skipped it as "already
  there". `PaneroOperationJournal::isUnfinishedCopy` (size differs,
  modified since the copy began) finds such files; Continue overwrites
  them, Remove Partial Files removes them (never folders, never files
  older than the operation). Crash test: a cut-off file after the real
  kill is made whole.
- **C3** packing: the packer's open file and offset from `/proc` (Linux)
  every 250 ms give bytes and the current file; Activity and the copy
  window show them.
- **D4** "Add to Queue"; **D8** Split without Ctrl+P, Split / Combine in
  the file's right-click menu; **D11** the port is a plain field.
- **B2** (upstream 3ff36af32, Panero's way): KUrlNavigator rewrites a
  krarc: address into some archives (.deb, .war) to the archive's local
  path and reports it as new, also for a typed address; Panero maps a
  local address at or inside the archive file back to krarc:. The bar
  stays immediate. New `gui-archive-test.sh`. .rpm not tested (no rpm
  tool on this machine); it takes the same path.
- **B3** (upstream 6713c4132): a failed Trash/Delete shows Panero's
  error pop-up with the reason (KIO's text behind Details, it named a
  path inside the Trash); a Trash refusal (KF5: ERR_TRASH_FILE_TOO_LARGE;
  KF6 also ERR_TRASH_NOT_AVAILABLE) asks with the delete question first.
  Tested with a read-only folder and a Trash size limit in ktrashrc.
- **B4, B5** checked, nothing to fix: every entry of the viewer toolbar's
  right-click menu works; the window comes back in place under GNOME
  Shell (three restarts) and without a window manager.
- **Own checks** of what the owner did not try: C2 (Remove Partial Files,
  Keep as It Is: crash test), Q1 (a message is Panero's pop-up), O1
  (open-with test), O3 (new `gui-sort-test.sh`, 30,000 equal files).
  Found two bugs: Enter on a .gz went to KIO's gzip filter, which cannot
  list (the dev.2 krarc fix for spaces was never reached) — listing-less
  archive filters now give way to krarc; Shift+F4 left the cursor where
  it was — it goes to the new file.
- PaneroPopup traces its answers; owner pages: a check may carry its own
  picture, marked Accept / Reject / Skip (the owner's request in D-060).
- A test stopped from outside can leave its Panero saving settings into
  the test home while the next run starts (one false failure seen); stop
  test runs only through their own timeout.

### Test build 0.6.0~dev.3

- `dist/panero_0.6.0~dev.3-1_amd64.deb` from 937250224 (local tag
  `v0.6.0-dev.3`, not pushed): 26/26 autotests in the container; lintian
  without E/W, three infos: the known unused override, no `Keywords=` in
  the image viewer's .desktop (for the Photos rename in 25B), a spelling
  hint inside a linked library; test-deb 118 passed, 0 failed (1
  skipped), upgrade from 0.6.0~dev.2.
- Window tests: panel 75, fileops 17, jobs 27, crash 22, filemanager 21,
  rename 2, dialog 4, print 85, quickview 43, tools 19, raise 6, archive
  17, sort 8, pop-ups 51 in light and 51 in dark, open-with 6; ctest
  27/27. `gui-followup-test.sh` still stops at its stale click (Known
  problems).
- Budget: start to window 280 ms (median of 5), idle RSS 172 MB (dev.2:
  291 ms, 170 MB).
- Owner page `build/owner-pages/p25a-dev3.html` (spec
  `dev/pages/p25a-dev3.json`): 14 pictures from the window tests to
  accept or reject, two things to try, N1; owner-page-test 15/15 (the
  dev.2 page still 14/14).

## 2026-12-11 — Work in advance: Phase 25B on `feature/p25b-toolkit`

The owner asked to build the next phases ahead while the dev.3 test
waits ("continue to implement in advance … stop just if you have a
blocker"). Branches are stacked: `feature/p25b-toolkit` from
`feature/p25a-base`; later phases branch from the phase before; dev.3
fixes go on `feature/p25a-base` and are merged forward.

- **Kit (3c22ccc6b):** `app/ToolKit` with ToolKitData (file session,
  safe writer) and ToolKit (tool header, mode bar, strip, full screen,
  chrome); Photos moved onto it without changing behaviour; unit test
  `panerosafewritertest`; renamed to Panero Photos (`.desktop` with
  Keywords). Viewer window tests and ctest green before and after.
- **Design build K-1–K-7 (§1.3):** Panero Line icons in the header, mode
  bars and full screen (`PaneroToolIcons`, light/dark chosen at paint
  time; 15 more Lucide icons in `map.txt`); the strip's mark circle at a
  thumbnail's corner (outline on hover, filled when marked) and the row
  centred; a status line (`PaneroStatusLine`) with the strip toggle; one
  outlined zoom group (`PaneroZoomGroup`); thin scroll bars; flat text
  buttons for Reset and Original Size; space before a header button's
  menu arrow. Owner page `build/owner-pages/p25b-design.html` (spec
  `dev/pages/p25b-design.json`: 10 before/after pictures, D1, T1);
  owner-page-test 15/15. `owner-page-test.py` accepts a page with only
  picture checks.
- **Bug found by the suite:** the zoom group's `destroyed` hook edited the
  viewer's button list after it was destroyed (QWidget deletes children
  after the subclass's members): heap corruption and crashes on close in
  four window tests. The list now holds `QPointer`s.
- **FM-1 framework (§5.1):** `PaneroTypeActions` (ToolKitData) says which
  actions a type has in this build; the file menu has a section named
  after the type ("Photos": Open in Photos, Rotate Left/Right, Print…,
  Photo Sheet…, replacing the D-053 Print/Photo Sheet entries); Quick
  View's footer shows the same actions; `ListPanelFunc::typeAction()` runs
  them. Rotating from the panel (`app/panerophotorotation`) turns the
  photos on a worker with Photos' lossless rotation, lists refused photos
  in one pop-up, and records one Undo for all. Window test
  `dev/scripts/gui-type-actions-test.sh`.
- Test environment: leaked processes from earlier test sessions used up
  the inotify instances ("Too many open files"); 117 orphaned test
  processes (private session buses under /tmp) were stopped by PID.
- **Checks:** viewer window tests on the final 25B build: panel 19,
  view 10, editor 11, activation 2, open-with 6, print 85 (the menu's new
  section), Quick View 43; ctest 28/28; type actions 8/8 (screenshots in
  `build/type-actions-shots`).

## 2026-12-12 — Work in advance: Phase 26 (Panero PDF, reading) on `feature/p26-pdf`

Branch `feature/p26-pdf` from `feature/p25b-toolkit`.

- **The plugin** `panero_pdf` (`app/PdfTool/`): `PaneroPdfDocument` (the
  only Poppler file, a lock per document), `PaneroPdfView` (continuous
  pages rendered on workers, visible first, ±2 kept; zoom; the view
  turned; links; selection; hits), the page column with page pictures
  and the outline, search on a worker from the page being read,
  presentation (F5), the password pop-up (never saved), remembered pages
  (the last 50 files, keys hashed), a start page with recent files,
  Properties. Its `.desktop` entry is shown (MimeType application/pdf)
  when the plugin is built.
- **The file manager:** F3 on a PDF opens Panero PDF (D-057 F1); the file
  menu has a "PDF" section with Open in PDF; Quick View's footer too, at
  the page Quick View shows.
- **Bugs found on the way:** `QKeySequence::FindNext` holds Ctrl+G on
  Linux, which made Go to Page ambiguous (neither fired): F3 only. A
  pop-up button with the result 0 cannot be chosen with Esc (0 means no
  answer, as paneropopup.h says): the PDF pop-ups use 2 for Cancel. A
  widget's `destroyed()` comes before its QPointers are cleared, so the
  plugin counted a closing window as open and `panero --tool pdf` did
  not end: the window is dropped by address.
- **A test opened a real program:** the first runs of the new test
  answered the link question with Enter (the Esc above did not cancel),
  and xdg-open started the desktop's handler for https links inside the
  test's Xvfb with the temporary HOME. It ended with the test session;
  the owner's own instance was not touched. The test now puts stub
  openers (xdg-open, gio, kde-open …) first on PATH and checks that
  "Open Link" reaches the stub. Any test that can open a link must do
  the same.
- **Tests:** `dev/scripts/make-test-pdfs.py` writes the test PDFs (text,
  outline, links, a landscape page, a page with /Rotate, 300 pages, a
  damaged file) without a library; qpdf makes the protected copy.
  `gui-pdf-test.sh`: 34 checks (first page 33 ms for 20 pages, 22 ms for
  300 pages; budget 300 ms). `gui-tools-test.sh` uses Player as the
  missing tool now and checks that PDF is listed.
- Tooling: qpdf 11.9 unpacked without sudo into `build/sdk-qpdf`
  (`dev/ENVIRONMENT.md`); `bootstrap-host.sh` lists qpdf.

## 2026-12-12 — Work in advance: Phase 26, printing a PDF (P2) on `feature/p26-pdf`

- **Print mode** (`PaneroPdfPrintMode`): Ctrl+P, or "Print…" in a PDF's
  file menu section and Quick View's footer (`--position print`). Mode
  bar and panel as Photos' Print: printer, pages (All, This Page, a
  range), copies, both sides when the printer offers it, paper chips and
  More…, Fit to Paper or Actual Size; the pages not printed are faded in
  the view. The PDF itself goes to CUPS' `lp`; the arguments come from
  `PaneroPdfPrintJob` (unit test `paneropdfprintjobtest`). A protected
  PDF is opened by qpdf (`--password-file=-`, the password on stdin)
  into a private temporary folder and deleted when lp has it.
- **Moved into the tool kit:** Photos' panel notice (now
  `PaneroPanelNotice`; the kit already had a floating `PaneroNotice`),
  `paneroSectionTitle` and `paneroStyleField`.
- **Package:** Depends qpdf, Recommends cups-client (agent decision; the
  spec already names qpdf for the Pages mode).
- **Tests:** `gui-pdf-test.sh` 53 checks: lp and lpr are stubs (nothing
  is printed), test printers from `PANERO_PRINT_TEST_PRINTERS`,
  `TMPDIR` private to check that the opened copy is deleted and that the
  password is in no command line or trace. `panerotoolstest` uses Player
  as the missing tool (it loaded the real PDF plugin once that was
  built). A real printer is the owner's check.

## 2026-12-12 — Work in advance: Phase 26, the Pages mode on `feature/p26-pdf`

- **PaneroToolHost** (`app/Tools/panerotoolhost.h`): a plugin gets
  Panero's one Undo and the Activity list from the program
  (`app/paneroprogramtoolhost.cpp`, set in `main.cpp`); the plugin
  interface is now `ToolPlugin/2` with `setHost()`. A plugin linking
  the static libraries has its own copies of their singletons, so this
  is the way across. The Activity history has two new actions, Changed
  and Created.
- **Pages mode** (`PaneroPdfPagesMode`, `PaneroPdfPageEdit` with
  `paneropdfpageedittest`): the grid (a wrapping list, so dragging moves
  pages through the model), Rotate Left/Right, Delete, moving by
  dragging and with Alt+arrows, PDFs dropped on the grid inserted, the
  mode's Undo/Redo, Cancel asking. Save: qpdf (the open file as primary
  input, so the outline stays) writes next to the original, Poppler
  checks the page count, KIO copies the original to the Trash, the
  safe writer puts the new file in place. Panero's Undo restores it
  (the version it replaces goes to the Trash first).
- **Found:** KIO's copy into `trash:/` carries no `trashURL-` metadata
  (only moves do), so the copy is found by listing `trash:/` and taking
  the newest item with the file's original path.
- **Tests:** `gui-pdf-test.sh` 73 checks (Pages: 20, including a drag,
  Save, the Trash copy, Panero's Undo and the question when leaving).
  Full regression after the print step: tools 20, type actions 8,
  Quick View 43, Photos print 85, popups 51, viewer suites (panel 19,
  view 10, editor 11, activation 2, open-with 6), ctest all.

## 2026-12-12 — Work in advance: Phase 26, Panero's file chooser, Open… and Insert…

- **`PaneroFileChooser`** (`app/ToolKit/panerofilechooser.{h,cpp}`,
  TOOLS-SPEC §1.5): a tool asks with `choose(window, request, done)`.
  It lies over the window's content as a mode (the tool's bars are
  hidden, a mode bar Cancel · title · Open takes their place, they come
  back after). Places (the file's folder, Home, Documents, Downloads,
  Desktop, Pictures, the folders used last, drives under /media,
  /run/media, /mnt), a list of folders and only the wanted files
  (QFileSystemModel with name filters), Ctrl+L for a typed path or
  name, Backspace up, Esc nothing. While it is open the tool's own
  shortcuts wait (ShortcutOverride accepted for its widgets). It is a
  child of the window, not of the central widget: a stacked widget
  raises its current page and would cover it.
- **Panero PDF:** Open… on the start page (accent button), in the
  header (first command) and as Ctrl+O; the start page's Clear the
  List; the window is titled "Panero PDF" until a file is open.
  Pages: Insert… (Ctrl+I) after the selected pages.
- **Icons:** document-open, document-import, document-export,
  panero-split and panero-combine added to Panero Line from
  lucide-static 0.460.0 (the recorded checksum matched).
- **Tests:** `gui-pdf-test.sh` 87 checks (the chooser: a typed folder,
  only PDFs listed, Esc keeps the window, a typed path opens, the
  folder used last, Insert… and its pages, the chooser's keys are its
  own, the Pages bar back, Clear the List). ctest 30/30. The test's F3
  check now counts only "open 1 file" lines (the tool started without
  a file writes "open 0 file(s)").

## 2026-12-12 — Work in advance: Phase 26, the Save popup, Extract… and Split…

- **`PaneroSavePopup`** (`app/ToolKit/panerosavepopup.{h,cpp}`): the
  kit's Save popup, built on `PaneroFieldPopup` (name with its problem
  line and a hint "3 pages → name.pdf"), Save in (the file's folder,
  Documents, Desktop, the folder used last, Home, Other Folder…). Other
  Folder… ends the popup, opens Panero's file chooser (Folder) in the
  window and asks again with the typed name. Existing files: a Warning
  "Replace …?" (Cancel is the default) and back to the popup when not.
  Slow drives (`PaneroSlowPaths`, now position-independent so the kit
  can link it into plugins; `isSlowPath` keeps no state) are not looked
  at: files there stay and the new ones get a free name.
- **`PaneroPdfNewFiles`** (PdfTool): qpdf writes each new PDF under a
  hidden name next to its target, all on a worker (QProcess with
  waitForFinished, Stop through Activity), Poppler counts the pages,
  then a file of the same name goes to the Trash (KIO) and the new one
  is renamed into place. Activity "Created"; Panero's Undo step moves
  the new files to the Trash.
- **Pages:** Extract… (Ctrl+E) and Split… (a question first: at the
  selected pages, or every N pages, with the parts listed); the notice
  "Saved 3 pages as “…”." with Open (a window of its own, through an
  opener the plugin sets).
- **Found and fixed:** Shift+click in the grid selected a rectangle on
  the screen (QListView with wrapping), so "click 3, Shift+click 5"
  took pages 1–5 after Home. The grid (`PagesGrid`) now selects the run
  from the anchor in reading order (also Shift+arrows; Ctrl+Shift adds).
  The popup's primary button must keep its object name (its accent
  style is keyed to it).
- **Tests:** `gui-pdf-test.sh` 104 checks (Extract, the replace
  question and Esc back, Replace with the old file in the Trash, Split
  at the selected pages and every 6 pages, the 3 files' page counts,
  Panero's Undo moving them to the Trash).
- **Combine into One PDF…** (FM-1, DOC-3): in the file menu's PDF
  section for two or more marked PDFs. The file manager hands the local
  PDFs, in the panel's order, to the tool with position "combine";
  `PaneroPdfCombine` (PdfTool) opens each on a worker, names PDFs with a
  password or damaged ones in a Warning popup ("These PDFs cannot be
  combined", nothing written), else asks with the Save popup in
  Panero's window ("Combine 2 PDFs", name "pages combined") and writes
  through `PaneroPdfNewFiles` (qpdf `--pages a 1-z b 1-z --`). The tool
  counts a running Combine as a window, so the plugin stays loaded.
  Agent decision: no PDF window opens; the notice is the Activity and
  the new file appears in the panel.
- **Tests:** `gui-pdf-test.sh` 108 checks (Combine: the menu entry, the
  Save popup, 40 pages written; a protected PDF named, nothing
  written). The test counted the disabled "Marked: N items" heading as a
  menu row at first and chose Copy to Other Panel; it now leaves it out
  as the other suites do. Regression run before Combine: tools 20,
  type actions 8, pdf 104, Quick View 43, print 85, popups 51, ctest
  30, all passed.

## 2026-12-12 — Work in advance: Phase 26, the default-program switches (F2)

- **`PaneroDefaultPrograms`** (`app/panerodefaultprograms.{h,cpp}`,
  Linux): one switch per tool whose launcher is installed (Photos:
  `io.github.norbcraft.panero.imageviewer.desktop`, PDF:
  `io.github.norbcraft.panero.pdf.desktop`). On: each of the launcher's
  MIME types gets it under `[Default Applications]` and first under
  `[Added Associations]` in `~/.config/mimeapps.list`; the previous
  default is remembered per type. Off: the remembered one comes back (or
  the entry goes, so the desktop chooses again); a default the user set
  meanwhile is left alone.
- **Settings › Desktop Integration:** a group "Default programs" under
  the file manager's, a checkbox per tool, "Turn it off to give them
  back to X." with the program found, and a note on F3. The page's
  heading is now "Panero as the default file manager and programs".
- Agent decision: the file is written directly (as D-048) instead of
  `xdg-mime default` (TOOLS-SPEC §1.4), so the previous handler can be
  remembered and restored exactly.
- **Tests:** unit test `panerodefaultprogramstest` (on and off restores,
  no previous handler, another program chosen meanwhile stays); ctest
  31/31. `gui-settings-test.sh` 29 checks (PDFs on, stored, off gives
  Evince back, the other defaults kept); the new group checked on a
  screenshot.

## 2026-12-12 — Work in advance: Phase 26, Create PDF from photos (DOC-4)

- **Create PDF…** in the file menu's Photos section and Quick View's
  footer (`create-pdf`, after Rotate Right), and in the menu of Photos'
  Print button. The file manager opens Photos with the marked photos in
  Print mode (`ViewerStart::Pdf`, `beginPrint(sheet, resume, pdf)`).
- **Print mode** (`paneroprintmode`): `begin(..., pdf)` sets the
  target "pdf" for as long as Create PDF lasts; the title is "Create
  PDF" while the target is a PDF; a section "Quality" under the target
  (`PaneroSegmented` "printPdfQuality": Original / Smaller, remembered
  as "PDF Quality"); `PaneroPrintRender::writePdf(..., ppi)` cuts the
  photos at 300 or 150 ppi. `saveSettings` leaves Print's own Target.
- **Found and fixed while testing:** the printers, read on a worker,
  fill the target list again; Create PDF then went back to Print's last
  target (JPEG files). The remembered target is now "pdf" while Create
  PDF lasts, and Print's own target is read again afterwards.
- **Tests:** `gui-print-test.sh` 103 checks (Create PDF from the file
  menu with four photos: the target, the title, Quality shown, Original
  at 300 ppi, Smaller at 150 ppi and a smaller file (693 KB → 196 KB),
  the same pages, Print's target kept, Print… afterwards is Print);
  `gui-type-actions-test.sh` 8 (Create PDF in the menu and the footer);
  Quick View 43.
- Not yet (DOC-4): margins (none, small) and the photo's own size as the
  page.

## 2026-12-12 — Work in advance: Phase 26, photos inserted as pages

- **`PaneroPdfPhotoPage`** (PdfToolData): a photo as a one-page PDF
  (QImageReader with the camera's orientation, QPdfWriter at 300 ppi;
  the page size given, turned to the photo; the whole photo inside a
  10 mm margin, reduced to 300 ppi, never enlarged; transparency on
  white). Unit test `paneropdfphotopagetest` (landscape turns an A4
  page, a transparent PNG on Letter, A4 without a size, a non-photo
  refused and nothing written).
- **Pages:** Insert… offers PDFs and photos; dropping photos works too.
  Each photo is written on a worker into a private temporary folder
  (`panero-pdf-photos-XXXXXX`, removed when Pages starts again or the
  window closes), the size of the page before it, and then inserted as
  that PDF's page. Unreadable files are named in the Warning popup.
- **Tests:** `gui-pdf-test.sh` 111 checks (a 600 × 400 photo goes in
  after page 1 as a landscape A4 page, Undo takes it out; the folder
  used last is now the photo's); ctest 32/32.

## 2026-12-12 — Work in advance: Phase 26, Quick View on Panero PDF's engine

- **`PaneroPageRenderer`** (`app/Tools/paneropagerenderer.h`): what a tool
  plugin offers Quick View, a document's pages rendered on workers.
  `PaneroToolPlugin::pageRenderer()` (default none; the interface is
  now `ToolPlugin/3`); `PaneroTools::pageRenderer(tool)` loads the
  plugin on the GUI thread.
- **Panero PDF:** `PaneroPdfPreview` (PdfToolData, on
  `PaneroPdfDocument`; unit test `paneropdfpreviewtest`, moved from
  the Quick View test) is the plugin's renderer.
- **Quick View:** `pdfSupported()` is now "Panero PDF is installed"
  (set from `PaneroTools::available()`, no loading); the engine is
  loaded before a file named .pdf is read, and a PDF found without that
  name is read again once it is loaded. `QuickViewData` no longer links
  Poppler (and is no longer a port-ready exception); neither does the
  program (`readelf -d`: only `panero_pdf.so` needs libpoppler-qt5).
- **Measured** (`budget.sh`, 5 runs): start to window 258 ms (was 285
  ms), idle RSS 167 MB (was 172), no plugin loaded at start. The PDF
  plugin now loads in 7 ms (Poppler with it); the first page in 37 ms
  (300 pages: 30 ms), budget 300 ms.
- **Tests:** ctest 33/33; `gui-quickview-test.sh` 45 (the program links
  no Poppler; Panero PDF's engine loaded for the PDF; its pages as
  before); `gui-pdf-test.sh` 111; `gui-tools-test.sh` 20.

## 2026-12-12 — Work in advance: Phase 28 on `feature/p28-photos` (from `feature/p26-pdf`)

Phase 27 waits for `libmpv-dev` (not installed; the owner installs it
with sudo), so Phase 28 is built first.

- **PH-4, the date taken in Multi-Rename:** the token `[d]` (default
  "YYYY-MM-DD HH.mm.ss") and `[d:FORMAT]` with YYYY, YY, MM, DD, HH, mm
  and ss (`formatDate`: the user's letters only, so "day" or "ah" stay
  as typed); the date taken, else the file's date. The built-in preset
  "Date taken" (first in Saved settings, cannot be deleted) and a
  button "[d] Date Taken". The dialog reads the dates on a worker with
  Photos' `PaneroImageMetadata::captureForListing` (cached, never on
  slow paths), only once a mask uses `[d`, and only in local folders;
  "Reading when the photos were taken…" holds Start meanwhile.
  `Dialogs` now links `ImageViewerData`.
- **Tests:** unit test `paneromultirenametest` (dateTaken);
  `gui-rename-test.sh` 5 (three photos with Exif dates and a text file
  renamed by `[d:YYYY-MM-DD HH.mm.ss]`, then Undo).
- **PH-6, the slideshow:** `PaneroSlideshow` (ImageViewer) keeps the
  timer, the order (paths: as shown from the photo shown, or random with
  it first; photos trashed meanwhile are passed over) and the display
  awake (the portal's `Inhibit` with the idle flag, else
  `org.freedesktop.ScreenSaver.Inhibit`, asynchronous; an answer after
  the show ended is released at once). Photos: the header command
  "Slideshow" (F5, after Full Screen; checkable while it runs), the
  marked photos when two or more are marked, a floating bar above the
  strip's chevron (Play/Pause, 3/5/10 s, random order, end), the
  interval and order remembered ("Slideshow Interval", "Slideshow
  Shuffle"); Space pauses, ←/→/Backspace move in the show's order and
  start the time again, the photo read ahead is the show's next; Esc
  ends the show and full screen; the end button leaves full screen only
  when the show turned it on; leaving full screen, Edit and Print end
  the show. FM-1: "Slideshow" in the Photos section of the file menu
  and Quick View's footer (`ViewerStart::Slideshow`). Agent decisions:
  F5 (as in presentation programs), the show needs two photos, and
  marked photos make the show (as Print does). Videos in the show come
  with Phase 27. Icons: play, pause, square, shuffle, presentation
  (lucide) as `media-playback-*`, `media-playlist-shuffle`,
  `view-presentation`.
- **Tests:** `gui-slideshow-test.sh` 10 (F5 with four photos, the
  portal answered in the private bus; 3 s set and remembered, the next
  photo in time; paused: no next photo; → and on; random order on and
  off; Esc; two marked photos only; the end button; leaving full
  screen); `gui-type-actions-test.sh` 11 (Slideshow from the menu with
  two marked photos, then Esc); `gui-imageviewer-view-test.sh` 10;
  ctest 33/33.
- **PH-7, star ratings (Photos part):**
  - Data (`app/ImageViewer/paneroimagerating.*`, metadata): XMP Rating
    inside JPEG, PNG, TIFF and WebP; for RAW, HEIC, AVIF, GIF … in
    `NAME.EXT.xmp` next to the photo (darktable's and digiKam's naming;
    the sidecar Panero's RAW edits already use), kept with what else it
    holds, removed when nothing is left, never replaced when it cannot be
    read. EXIF Rating/RatingPercent and MicrosoftPhoto:Rating follow when
    the photo has them. A photo is written like a rotation: a staged
    copy, rating and pixels read back, file date + 1 s, one rename
    (`PaneroImageSave::commit`). `factsForListing` reads the rating with
    the date taken (one cache). Unit test `paneroimageratingtest` (8).
  - Photos (`paneroimageviewerrating.cpp`): the header's "Rating" menu
    (after Mark), Ctrl+Alt + the keys 1–5 above the letters by scan code
    (X11/xkb 10–14, Windows 2–6; 0 removes), stars in the status line and
    full screen's title, "Rated ★★★★☆"; writes queue behind rotations
    and the photo's inspection (and rotations wait for a rating), the
    last choice wins, closing waits. The strip shows "★ 4" on rated
    photos; the star button in the status line filters (★ … ★★★★★ or
    more), the arrows, Space and the slideshow pass over the others, the
    status says "2 of 5 with ★★★ or more". Agent decisions: ratings only
    in local folders (as in-place rotation); Ctrl+Alt+0 removes; the
    filter is not remembered (a forgotten filter would hide photos next
    time); the stars are shown, the label stays "Rating".
  - Fixed on the way: the canvas took 0 and 1 (Fit, 100 %) with any
    modifiers, so Ctrl+Alt+0/1 never arrived.
  - **Build fix:** the top `CMakeLists.txt` (from Krusader) wrote its
    warning flags into the cache with FORCE, so every reconfigure added
    them (and KDE's) again; after many sessions one compile command was
    128 KB and ninja stopped with "posix_spawn: Argument list too long".
    Now a normal variable; the build's `CMAKE_CXX_FLAGS` cache entry was
    reset (same flags, one full rebuild). Owner: an older build folder
    with this problem needs `CMAKE_CXX_FLAGS` emptied in its
    `CMakeCache.txt` once (or a fresh build folder). Also wanted on
    `feature/p25a-base` when the branches are merged.
  - **Tests:** `gui-rating-test.sh` 9 (Ctrl+Alt+4 into a JPEG with
    pixels and date checked; the menu rates a PNG; a GIF's sidecar
    written and removed; read back; quick presses; a rating during a
    rotation; AZERTY é and ( ; the filter ★★★ or more and All Photos).
- **PH-7, the panel:** column `KrViewProperties::Rating` (0xc; "Show
  Rating" in the view's settings, hidden by default and in the brief
  view), ★★★☆☆ with "Rated 3 stars" as its tooltip, Sort By "Rating"
  (stars, then the name). `ListModel`'s date-taken loader became the
  "photo facts" loader: one worker reads the date taken and the rating
  (`factsForListing`) while either column shows or sorts. The info pane
  has a "Rating" row (read again after a rating). Tests:
  `gui-date-taken-test.sh` (+1: two photos with XMP ratings, Sort By
  Rating opens the ★★★★★ one first), `gui-panel-test.sh` (Sort By list),
  `gui-imageviewer-editor-test.sh` (the saved header order has
  "rating").
- **PH-9, Paste Edit to Marked Photos:** the last edit saved in Photos
  onto the marked photos, from the menu of Edit's paste button (Paste
  Previous Edit stays its click) and from the photo's right-click menu.
  Photos leaves Edit first (asking when there are changes; after a save
  the edit just saved is the one pasted) and hands the photos to the
  program (`pasteEditRequested`); `app/panerophotoeditpaste.*` asks once
  with Panero's pop-up and does the work there, so it goes on when the
  window closes. Save Copies writes `NAME-edited.*` next to each photo
  (its own format where Panero writes it, else JPEG; "-2" … when taken)
  and adds them to the strips after their originals; Replace Originals
  stages and checks each photo, copies the original to the Trash, then
  renames over it (as Edit's Replace Original); RAW photos get the edit
  in their sidecar. The crop is fitted to each photo
  (`PaneroImageSave::save(…, recipeSize)` with `PaneroImageOps::adapt`).
  One photo after another on a worker; Activity shows "Pasting the edit
  to N photos" with Stop and keeps the result in its history. One Undo
  ("Undo: Paste Edit to N Photos"): copies to the Trash (and out of the
  strips), originals back from the Trash (the edited version to the
  Trash first), sidecars as they were. A notice says what happened; the
  photos left alone are listed ("GIF photos can only be saved as a
  copy."). `PaneroTrashCopy` (ToolKitData, KIO: keep, find, restore) is
  the Trash part of PDF's Pages mode, moved out and shared.
  Agent decisions: the photo the edit came from (and the file it was
  saved to) is left out; the quality and metadata choices of the edit's
  own save are used and the file date follows "Keep the original file
  date"; Replace Originals never turns into a copy by itself (the photos
  that cannot be replaced are listed and stay marked, so Save Copies can
  follow); the choice is remembered as "Paste Choice" (first time: Save
  Copies); local folders only (as rotating from the panel).
  Tests: `gui-paste-marked-test.sh` 5 (Save Copies: three copies turned,
  originals and the edit's own photo untouched; Undo: copies in the
  Trash and out of the strip; Replace Originals: JPEG and PNG in place,
  originals in the Trash byte for byte, the GIF listed; Undo: originals
  back byte for byte; the edit bar's menu).
- **PH-3, Convert & Resize:** a mode of Photos like Edit and Print: the
  header's new button (Change group, after Edit; icon `transform-scale`
  from lucide "scaling"), the photo's right-click menu, and FM-1's
  "Convert & Resize…" in the file manager (`ViewerStart::Convert`). The
  photos are the marked ones, or the one shown; marking in the strip
  changes them while the mode is open. The panel (`PaneroConvertMode`):
  Format (Same as the Original, JPEG, PNG, WebP when Qt writes it),
  Size (Original, E-mail 1600 px, Web 2048 px, Custom as a long edge or
  a percentage; never enlarged), Quality (JPEG and WebP), Remove the
  location (ticked when E-mail or Web is chosen), Names (Multi-Rename's
  pattern; its rules are now the `PaneroRenameRules` library, shared
  with Photos), Result (the photo shown at its new size and its encoded
  size, worked out on a worker). The settings are remembered ("Convert
  Settings"). Convert… asks with the kit's Save popup in its new folder
  variant (`Request::folder`: the name is a folder's; one already there
  takes the files; a file of that name is refused), "Converted" next to
  the photos first. The program (`app/panerophotoconvert.*`) plans the
  names (the date taken read when the pattern has [d]; a name twice gets
  "-2"), makes the folder, then two workers write the photos through
  `PaneroImageSave::save` (new: `Options::resize`, the Resize width for
  the photo's size, so Edit's resize path is used; metadata kept, the
  location removed when asked; read back; a file already there is never
  replaced). Activity "Converting N photos into Converted" with Stop and
  its history entry; one Undo moves the new files to the Trash and
  removes the folder when Panero made it and it is empty.
  Agent decisions: the names are one pattern field ([N] alone keeps the
  names; [N]-small adds a suffix) instead of two controls; the estimate is
  for the photo shown; local folders only; PNG and TIFF use their own
  compression (the quality field is hidden for PNG); the new files never
  join the strip (they are in another folder).
  Tests: unit `paneroconverttest` (sizes, formats, names, settings);
  `gui-convert-test.sh` 5 (the menu opens the mode with two marked
  photos and the 1600 × 1067 estimate; the names typed; Convert… → Save
  popup → Converted/a-small.jpg 1600 × 1067 and b-small.jpg not enlarged
  as JPEG, GPS gone, camera kept, originals byte for byte, settings
  remembered; Undo: the files in the Trash, the folder removed; Esc);
  `gui-type-actions-test.sh` 14 (+3: FM-1's Convert & Resize… opens the
  mode with the two marked photos; Esc; Quick View's footer list).
  The first run failed there: "Convert & Resize…" has a single "&", which
  Qt takes as a mnemonic. Fixed: labels write "&&"; the panel menu's
  trace, Quick View's footer tooltips and the header's button list show
  the plain text (`KLocalizedString::removeAcceleratorMarker`).
  Regression: view 10, editor 11, paste-marked 5, pdf 111, panel 75,
  rename 5, ctest 35/35.
- **PH-2, Import from a phone, a camera or a card** (`app/PhotoImport/`,
  built ahead of the dev.3 tests). A file panel on a device with a DCIM
  folder shows a notice on top ("3 new photos and 1 video on CARD", Not
  Now · Import…); Import… replaces the panel's view and sidebar splitter
  with the Import view: the newest first, new ones ticked, imported ones
  dimmed with "Imported", thumbnails (KIO previews) only for what is in
  view, a click ticks, Space ticks the selected, Tick: New / All / None,
  "N of M ticked · size", the accent Import N. Below: "Into
  ~/Pictures/YYYY-MM …" with Change… (the kit's file chooser on the main
  window, remembered in "Photo Import") and "Delete from the device after
  importing". The copy (`PaneroImportRun`, one file at a time): staged as
  a hidden file in the destination, hashed while read (SHA-1) and read
  back, size checked; the month folder from the date taken
  (`PaneroImageMetadata::read` of the staged copy; videos and photos
  without one: the file date); the device's file date set; a free name
  "name (2).ext" and `QFile::rename`, which never replaces. KIO-only
  devices (Plasma's mtp:/) go through `KIO::file_copy` and a second
  hashed read with `KIO::get`. Activity "Importing 3 photos and 1 video
  from CARD" with bytes, Stop; the history entry (Copied "to Pictures");
  one Undo moves the copies to the Trash, removes the month folders
  Panero made (when empty) and takes the entries out of the record. The
  delete question (Danger, default Keep, the files listed) comes only when
  the box is ticked and only for verified copies; `KIO::del`, then the
  view looks at the device again.
  Agent decisions: "new" uses Panero's record (name, size, file date of
  each imported file, `imported-photos.txt` in Panero's data folder) plus
  the same name and size in the month folder of the file date; the
  content-hash match for renamed copies is not done yet (every device
  file would have to be read). The list is sorted by the file date (fast
  over MTP); the date taken decides the folder when copying. One file at
  a time (a phone answers one request at a time). Cards are the
  removable mounts under /media, /run/media and /mnt (not /home on its
  own partition). The delete choice is not remembered. "Not Now" lasts
  for the session. The Photos "⋯" menu entry "Import…" waits for a device
  list. A test variable `PANERO_IMPORT_TEST_DEVICES` names folders that
  stand for cards (as `PANERO_PRINT_TEST_PRINTERS`).
  Found by the test and fixed: the items took their size from the first
  placeholder icon, so the names under thumbnails were cut (icons are
  now square canvases of the thumbnail size); the Import button disables
  itself while copying and Qt moved the focus to the panel's drive
  button, so keys went to the hidden panel (the list takes the focus; a
  guard sends focus that lands in the hidden panel back to the view); the
  accent header button always draws Edit's pencil unless text-only.
  Tests: unit `paneroimportrulestest` (kinds, devices and names, months,
  free names, the record); `gui-import-test.sh` 11 (a folder stands for a
  card: the notice counts 3 photos and 1 video with one imported before;
  the view; Import with Delete ticked, Keep: the four copies in
  2026-03, 2025-12 (date taken, not the file date), 2026-02 (the video),
  "IMG_0003 (2).jpg" beside another IMG_0003, byte for byte, file dates
  kept, nothing staged left, the record has 4, the card unchanged; Undo:
  4 in the Trash, two month folders removed, the record empty; again
  with Delete: exactly the four gone from the card, the view shows the
  one left; Show opens the month folder).
- **PH-8, Similar photos** (Phase 29, built ahead; needs no new
  package). "Find Similar Photos" in the photo's right-click menu opens a
  mode of Photos like Convert: Close · "Similar Photos among N Photos" ·
  the accent "Move N to Trash"; the panel lists the groups ("3 photos ·
  the time", Keep the Best, the thumbnails in rows of three, the sharpest
  with a star on an accent disc, marked ones faded), with "Keep the Best
  of Every Group" at the bottom. `PaneroImageSimilar` (ImageViewerData):
  `differenceHash` (9 × 8 greys, 64 bits), `distance`, `sharpness`
  (variance of the Laplacian), `groups` (time order; a photo joins the
  group of the one before when ≤ 10 s later and ≤ 12 bits apart),
  `best`, `analyse` (decoded at 640 px through `PaneroImageDecoder`, the
  date taken else the file date). The photos are read with
  `QtConcurrent::mapped` (all cores; leaving the mode cancels). Keep the
  Best marks through the viewer's own marks (so the panel's marks
  follow). Move to Trash: the viewer emits `trashManyRequested`; the
  controller asks once (`ListPanelFunc::confirmImageDeletion` now takes a
  list; the question only when "Confirm Trash" is on, as for one photo)
  and runs one KrJob, so one Undo brings all back (`restoreTrashed`
  already puts them back in the strip); the groups are worked out again
  without them.
  Agent decisions: the entry is in the photo's menu only (the header is
  full; Photos has no "⋯" menu yet); the thresholds (10 s, 12 bits)
  suit bursts and retakes; photos in network and cloud folders are left
  out (TOOLS-SPEC: local folders only); a group shows its first photo's
  time.
  Tests: unit `paneroimagesimilartest` (the hash is the same at another
  size and close when brighter, moved or softer, far for another view;
  a soft photo is less sharp; groups out of order, the best of each);
  `gui-similar-test.sh` 5 (seven photos: two groups found, s2 and u2
  starred; Keep the Best marks 2, of every group 3; Move 3 to Trash; the
  groups go; one Undo brings the three back; Esc).
  Regression: view 10, editor 11, imageviewer-panel 19, convert 5,
  paste-marked 5, slideshow 10, rating 9, type-actions 14, all passed;
  ctest 37/37.

## 2026-12-12 — Phase 29 ahead: Markup in Edit (PH-5)

- On `feature/p28-photos`. Edit has a fourth tool, **Markup** (TOOLS-SPEC
  §4.3): Select, Arrow, Rectangle, Ellipse, Text, Highlight, Blur,
  Pixelate (icon tiles, Panero Line icons from lucide: mouse-pointer-2,
  move-up-right, square, circle, type, highlighter, droplet, grid-2x2),
  six colors, Small/Medium/Large, a hint and "Remove All Markup".
  - Data: the tool kit's new static `ToolKitMarkup` (Qt GUI only):
    `PaneroMarkupItem` (kind, points in units of a frame, colour, width
    1–3, text) and `PaneroMarkupOps` (line width and text size from the
    frame's short edge, so the markup looks the same at any size; bounds,
    hit test, move; `paint` over a target with blurred/pixelated areas
    taken from a source shown at a given place; `apply`; JSON). The PDF
    notes (DOC-7) are meant to use the same.
  - Recipe: `PaneroEditRecipe::markup`, in units of the turned photo
    (the crop's space), so the items stay on their place when the frame
    changes and turn/flip with the photo (`turned`, `flipped`). It is in
    `operator==` but not in `sameGeometry` (the cached geometry stage is
    reused). `PaneroImageOps::markupFrame` and `applyMarkup` paint it
    last, after Sharpen: in `apply` (previews, the crop tool leaves it
    out), in `render`'s bands and after a resize (saves), and so in Print.
    RAW sidecar: recipe version 6 appends the markup's JSON.
  - Paste Previous Edit keeps the photo's own markup; Paste Edit to
    Marked Photos sends none (the markup belongs to its photo).
  - Drawing: `PaneroMarkupLayer`, a transparent child of the canvas's
    viewport. While the Markup tool is open the preview is rendered
    without the markup and the layer draws it live (blurred areas from
    the shown preview); a drag draws, a click with Text opens an inline
    field (Enter keeps, Esc drops; a click on a text changes it), Select
    picks, moves and restyles; Delete/Backspace remove the selection and
    Esc drops it, taken through ShortcutOverride so they never reach the
    window's Trash, previous-photo or leave-Edit keys. Each finished
    change is one undo step of the edit session. Typing ends (kept)
    before a save or leaving Edit; `\` and Ctrl+Z stay with the text
    field while typing.
  - The edit header's tool switch is 340 px wide (at 400 the Save button
    fell off the header of a 1000 px window).
  Agent decisions: markup in the crop's units (not the output's) so
  crops and turns keep it on the photo; text stays upright when the
  photo turns (its corner turns); the crop tool shows the photo without
  the markup (it shows the photo level and turns it while drawing); the
  highlighter is the chosen colour at 40 % (no automatic yellow); the
  defaults are red, Medium, the Arrow tool, not remembered between
  sessions; one-line text (Enter finishes).
  Tests: `paneromarkuptest` 10 (every kind stored and read, bad input
  skipped, topmost hit, moves, shapes at two sizes, blur and pixelate only
  inside the area, highlight 40 %, text in its bounds);
  `paneroimageedittest::markupFollowsThePhoto` (turn/flip and back,
  sameGeometry, cropped and banded and resized output, turned output,
  blur) and the sidecar round trip with markup; `gui-markup-test.sh` 4
  (arrow and rectangle dragged; yellow large text typed; pixelated area;
  Select + Delete removes the arrow and not the photo, Undo; Adjust shows
  it rendered; Save a Copy writes it: checked in the file's pixels, the
  original unchanged).
  Regression after PH-5: markup 4, imageviewer-editor 11,
  imageviewer-view 10, imageviewer-panel 19, imageviewer (harness) exit 0,
  paste-marked 5, convert 5, similar 5, slideshow 10, rating 9, print 103,
  type-actions 14, all passed; ctest 38/38.

## 2026-12-13 — Work in advance stopped (owner)

- The owner asked to stop at a safe point with nothing half done or
  uncommitted, and the work described so another agent can continue or
  take it phase by phase. Done: PH-5 committed (`61bbdfcaa`) after the
  full regression; `dev/ADVANCE-WORK.md` maps the stacked branches
  (`feature/p25a-base` → `p25b-toolkit` → `p26-pdf` → `p28-photos`), their
  contents and test builds, how to merge fixes forward, what waits for
  the owner, the open items and research notes for DOC-5/6/7 (not
  started). The same file and the same pointer in `AGENTS.md` are
  committed on `feature/p25a-base`, so both ends of the stack show them
  and later merges take them without conflict.

## 2026-12-16 — Advance work continues; nothing is merged (owner)

- The owner installed `libmpv-dev`, `libjack-jackd2-dev`,
  `libavformat-dev`, `libkf5filemetadata-dev` and `qpdf` (checked: mpv
  2.2.0, libavformat 60.16, KF5FileMetaData 5.115, qpdf 11.9; the JACK2
  library and QEMU stay). Owner's rule: advance work stays on its own
  branches, never merged; an agent integrates phase by phase after the
  owner's tests. `dev/ADVANCE-WORK.md` has the branch plan: Phase 27 on
  `feature/p27-player` (from `feature/p26-pdf`), DOC-5/6/7 here, Trim on
  `feature/p29-trim` (from the Player branch), Phase 30 on
  `feature/p30-files`.

## 2026-12-16 — Phase 29: PDF Fill & Sign and notes, built ahead (DOC-5/6/7)

On `feature/p28-photos` (not merged, owner's rule). Phase 27 was finished
first on `feature/p27-player` (its own LOG entry there).

- Data (`6b4c35e07`): `PaneroPdfDocument::formFields()` (text, check box,
  radio with its group, combo, list; areas as displayed; push buttons,
  file fields and signature fields left out) and `writeChanges()` (a
  fresh Poppler document, the values set by field id, notes added as
  Highlight with quads, Text (a note), Line with an open arrow, Square,
  Circle, FreeText; `PDFConverter::WithChanges`). `PaneroPdfFill`:
  `write()` (values and notes, then the signatures with
  `qpdf --overlay --to=… --from=1-N`, then the copy checked: it opens,
  same pages, every changed field reads back), `writeOverlay()`,
  `fromPhoto()`/`trimmed()`, and the signature store
  (`GenericDataLocation/panero/signatures`, folder 700, files 600, only
  its own files removed). Fixture `dev/fixtures/panerofixtureform.h` (a
  hand-written two-page form, page 2 turned /Rotate 90), also
  `panero-fixture-pdf --form` and `make-fixtures.sh`. Unit test
  `paneropdffilltest` 8, including signatures and notes on the turned
  page checked in the rendered pixels.
- Agent decision: `paneropdfdocument.cpp` is compiled as gnu++17,
  because Poppler 24.02's `poppler-form.h` uses `std::optional`; it stays
  the only Poppler file and its code stays C++11 style (CONTRIBUTING
  notes the exception). Poppler-Qt5's `setLinePoints` takes a
  `QLinkedList` (deprecated in Qt 5.15): a local warning switch there.
- Agent decision: signatures are flattened with a qpdf overlay (checked
  on a turned page), not `--flatten-annotations` (it would flatten the
  form fields too).
- Kit (`b2786b7c6`): `PaneroToolTile` and `PaneroSwatch` moved unchanged
  from Photos' editor to `app/ToolKit/panerotooltiles.{h,cpp}`.
- Mode (`c1ff0ca84`): `PaneroPdfFillMode`. Agent decisions on the form
  of it, following TOOLS-SPEC §1.1/§2.2: Cancel left, Undo/Redo, the
  tools Fill · Sign · Notes as the segmented control, Save right; a
  panel on the right (Fill: the field count and a hint; Sign: the notice
  "A picture of your signature … not a digital signature", the saved
  signatures as cards, Draw…, From a Photo…, Remove Signature…; Notes:
  Markup's tiles (Select, Highlight, Note, Arrow, Rectangle, Ellipse,
  Text), six colours, three sizes). Fields are real editors over the
  page (paper colours, the accent as a tint; fonts follow the zoom; Tab
  in page order; the wheel over a list or combo scrolls the pages until
  it has the focus). Signatures and notes live in a layer the view
  paints above the editors (`PaneroPdfViewLayer` with a see-through
  overlay widget); outside the Fill tool the editors let the mouse
  through. Highlight uses the view's own text selection. The view is
  unturned while the mode is open and turned back after. Header command
  "Fill & Sign" (icon `panero-fill-sign`, Lucide file-pen-line; also
  `panero-signature`, `panero-note`), off for protected PDFs. Save as in
  Pages: staged next to the file, `PaneroPdfFill::write` on a worker, the
  original copied to the Trash, the copy committed with
  `PaneroSafeWriter`, Panero's Undo (`PaneroPdfPagesMode::restore`);
  the notice says the signature is a picture.
- Window test `gui-pdf-fill-test.sh` 36: the five field kinds, a drawn
  signature (700/600), moved and resized with its proportions kept, one
  from a photo through the file chooser and the slider, Delete, the five
  note kinds, Undo/Redo, Esc's question, Save (values by
  `qpdf --json`, the annotations' subtypes, the signature's ink in the
  page by `pdftoppm`), the original in the Trash, Panero's Undo, Esc
  without changes. Regression: `gui-pdf-test.sh` 111,
  `gui-markup-test.sh` 4, `gui-imageviewer-editor-test.sh` 11; ctest
  39/39.
- Records: PLAN (Phase 29 item), ARCHITECTURE, CONTRIBUTING (the C++17
  file), USER-GUIDE (Fill & Sign), ADVANCE-WORK (taken from the newer
  copy on `feature/p27-player`, with the Fill & Sign rows).
- Next in advance: Trim (MED-3) on `feature/p29-trim` from
  `feature/p27-player`; then Phase 30 on `feature/p30-files`.

## 2026-12-17 — Owner pages for Phases 28 and 29 (advance work)

The specs `dev/pages/p28-advance.json` (photo work: Import, Convert &
Resize, date taken, slideshow, ratings, Paste Edit to Marked; Q1
Import… in Photos later) and `dev/pages/p29-advance.json` (Similar
Photos, Markup, Fill & Sign and notes from this branch, Trim from
`feature/p29-trim`; Q1 Fill & Sign as an accent button, Q2 Cancel
beside Save everywhere, Q3 the key-frame note). The pages were made in
the main checkout (`feature/p30-files`, which contains this branch)
from the window tests' pictures; the table of all advance pages, how
the pictures are made and what was found: `dev/ADVANCE-WORK.md`. No
code changed on this branch.


## 2026-12-16 — Work in advance: Phase 27, Panero Player (`feature/p27-player`)

Built from `feature/p26-pdf` after the owner installed libmpv-dev and
FFmpeg's development files. Not merged (owner's rule, 2026-12-16).

- **Data parts** (`77b5775fe`): `PaneroMediaView` and
  `PaneroMediaProvider` (`app/Tools/paneromediaview.h`; the plugin
  interface is now `ToolPlugin/4`); `PlayerData`: `PaneroMediaProbe`
  (FFmpeg, files only), `PaneroMediaPlaylist`, `PaneroResumeStore`
  (files of 5 min or more; 200 kept; mode 0600). CMake option
  `PANERO_PLAYER` (pkg-config mpv and libav*). Unit test
  `paneroplayerdatatest` (18).
- **The Player** (`22283a749`): `PaneroMpv` (no config files, scripts,
  ytdl or unsafe playlists; `sub-auto=exact`; gapless audio; the null
  audio output with `PANERO_PLAYER_AUDIO_OUTPUT=null` in tests),
  `PaneroMediaSurface` (OpenGL, or memory when the renderer is llvmpipe
  or in the program's windows; `PANERO_PLAYER_RENDER` overrides),
  `PaneroPlayerWindow` (header with Open, Previous, Next, Save Frame,
  Open In, Info; floating controls with the kit's `PaneroMediaBar` that
  hide while a video plays; seek-bar previews on a worker; strip;
  audio page with cover, title, artist · album and the track list;
  subtitles menu and text size; "⋯": audio track, speed, chapters, frame
  steps, When a File Ends; the keys of TOOLS-SPEC §3.1; Save Frame
  through the Save popup with Undo). One Player window (agent decision):
  another file plays in it. Icons: lucide-static 0.460.0 under `panero-`
  names (plain names would replace file-type icons).
- **Quick View, F3, default program** (`2fd370ac0`): Quick View plays
  through `PaneroMediaProvider` (loaded with the plugin the first time
  an audio or video file is shown) with the kit's bar; a video waits at
  its first frame, music shows its cover and tags; Space, ←/→ (exact
  5 s seeks; ShortcutOverride so the main window's keys do not take
  them), M, a click. "Open in Player" (bar and footer) pauses Quick View
  and passes the time (empty under 0.5 s, so the Player may resume).
  Qt Multimedia is gone from CMake, debian/control (now libmpv-dev and
  libav*-dev; GStreamer recommends dropped), the AppImage script (the
  plugins' folders are deployed) and the Windows package.
  `ListPanelFunc::openPlayer()` for F3 and the "open-player" type
  action. Settings › Desktop Integration: "Open videos and music with
  Panero Player". `PaneroMediaView::seek()` has an exact flag. The
  Player traces the position after a forward frame step (mpv unpauses
  for it; the old check was flaky).
- **Videos in Photos** (`35ed50c39`, PH-1): with the Player installed,
  the panel's list and the folder list (Photos alone) include videos
  (not `.ts`: TypeScript as often). The strip shows a frame with the
  length (`PaneroMediaBar::squareThumbnail`, shared with the Player).
  A video waits at its first frame with the bar; Space or a click plays
  and pauses (agent decision: Space browses on photos only), a
  double-click goes back to Panero, "Open in Player" continues there.
  Print, Photo Sheet, Create PDF, Edit, Rotate, Info and zoom are off;
  Mark, Trash and Copy Path work. Videos are never read ahead.
- **Licences:** Ubuntu's libmpv2 binary is GPL-3+ (it links
  libsmbclient); with Panero's GPL-2.0-or-later the plugin and it go
  together under GPL-3 (`dev/PROVENANCE.md` §4.1, for the owner's
  review). FFmpeg's Debian binaries are GPL-2+.
- **Measured:** a video starts in ~350 ms (OpenGL on llvmpipe, Xvfb);
  start to window 245 ms, idle RSS 165 MB (installed 0.6.0-dev.2:
  255 ms, 172 MB); no plugin loaded at start.
- **Tests:** ctest 34/34; `gui-player-test.sh` 40 (twice);
  `gui-quickview-test.sh` 64 (new phase: audio and video, Open in
  Player at 8.3 s, F3, no libmpv/FFmpeg/Qt Multimedia in the program);
  `gui-photos-video-test.sh` 18 (new); `gui-settings-test.sh` 31;
  `gui-tools-test.sh` 20; `gui-type-actions-test.sh` 8;
  `gui-imageviewer-test.sh`, `-view-test.sh` 10, `-panel-test.sh` 19.
- **For the owner:** Wayland (no weston here), a real GPU (OpenGL,
  hardware decoding), sound, a real music folder; whether Space should
  play a video in Photos (it does) and one Player window.

## 2026-12-16 — Work in advance: Phase 29, Trim (MED-3, `feature/p29-trim`)

Built from `feature/p27-player` (Trim needs the Player). Not merged
(owner's rule, 2026-12-16).

- **The cut** (`TrimCut`, `app/Player/panerotrimcut.*`): the key frames
  around a time (a seek, then the video's packets until the next key
  frame; from the start when the seek lands late; at most 60000
  packets), the start snapped to the nearer one, the cut (the source's
  video, sound and subtitle streams whose codec the container takes;
  data streams, time codes and cover pictures stay out; the codec tag
  kept as FFmpeg's own stream copy decides, so an iPhone's `hvc1`
  stays; the tags, so the date filmed and the place stay; the turn: on
  FFmpeg 6.1 it is in the codec parameters, before it the stream's side
  data is copied), and reading a clip back. Times are the player's (from
  the file's start time); the clip starts at the key frame, sound from
  that time, and ends at the chosen time in decoding order
  (`avoid_negative_ts=make_zero`, so a video with B-frames starts at
  0.066 s with the sound in step, as ffmpeg's own `-c copy`).
- **The helper** `panero-trim` (agent decision: the key-frame lookup and
  the check after the cut run there too, so no Trim code reads the
  video inside Panero; the timeline's frames use the Player's existing
  `PaneroMediaProbe::frameAt` on workers): one request per run, lines
  on standard output, PR_SET_PDEATHSIG, fsync before "done". Installed
  to `libexec/panero/`; Panero looks next to itself, at
  `../<libexec>/panero/` from its program (so the staged tests find it),
  then the configured folder. `PANERO_TRIM_TEST_DELAY` (ms per step,
  at most 200) slows the cut for the window test of Stop.
- **The mode** (`PaneroTrimMode`, `PaneroTrimTimeline`): the round 2
  mockup's bar (Play Selection; the kept part; Cancel and Save Clip…;
  agent decision: Cancel beside Save as in the mockup and in Pages,
  although Fill & Sign has it on the left as TOOLS-SPEC §1.1 says: a
  question for the owner, listed in ADVANCE-WORK). The header's Trim is
  an accent button as in the mockup. While Trim is open: no full screen
  (also not by a double-click), no next file by itself (the gapless
  next is cleared), Page Up/Down, Open, Info and Save Frame off; Space
  plays the selection or on from the play head, Esc stops a save or
  leaves. Save Clip… is off until the handles moved. Saving keeps the
  mode open (the bar shows the percentage, the timeline is off) and
  closes it when the clip is in place; a stop or an error keeps it.
  Closing the window during a save asks first. Times show tenths with
  the locale's decimal sign; file names use dots.
- **File menu:** the type section now also covers videos and audio
  (Open in Player, Trim…), as Quick View's footer did; Trim… is for one
  video (`ListPanelFunc::typeAction("trim-video")` →
  `openPlayer(name, "trim")`).
- **Tests:** `panerotrimcuttest` 10 (key frames in MP4 and Matroska,
  snapping, the cut checked with ffprobe: codecs, length, a key frame
  first, the date; the turn; stop; sound only, missing, damaged, an
  unknown container; the helper's lines); `gui-player-trim-test.sh` 38;
  `gui-type-actions-test.sh` 11 (new: a video's menu and footer, Trim…
  opens the Player in Trim); `gui-player-test.sh` 40 (it now copies only
  the fixtures it uses), `gui-quickview-test.sh` 64,
  `gui-photos-video-test.sh` 18, `gui-tools-test.sh` 20,
  `gui-settings-test.sh` 31; ctest 35/35.

## 2026-12-17 — The Player: a turned video drawn in memory (found for the owner page)

Found while making the owner page `p27-advance` (spec
`dev/pages/p27-advance.json`; the table of all advance pages is in
`dev/ADVANCE-WORK.md`).

- **Crash:** a phone video held upright (a turn of 90 or 270 in the
  file) made libmpv 0.37 abort when the Player drew in memory (its
  software drawing: `mp_image_crop: Assertion 'x1 <= img->w && y1 <=
  img->h' failed`), so Panero closed: Quick View and Photos always draw
  in memory, the Player does on a computer without a graphics card.
  **Fix** (agent decision): when drawing in memory, `PaneroMpv` sets
  `video-rotate=no`, reads the turn from `video-dec-params/rotate`
  (quarter turns) and turns the frame itself; `videoSize()` and Save
  Frame follow the turn. The OpenGL way is unchanged (libmpv turns it).
  Checked against libmpv's own turned frame (the same orientation).
  Known: subtitles of such a video turn with the picture when drawn in
  memory; the status line gives the file's own size.
- "Cannot be played" now sits on an opaque black stage: the last frame
  of the video before showed behind it.
- **Test:** `gui-player-test.sh` plays the turned key-frame video drawn
  in memory (it plays, the turn is 270, the Player keeps running, Save
  Frame's photo is upright 180x320) and copies only its own files into
  the media folder. `PANERO_TEST_PLAYER_RENDER=memory` draws everything
  in memory and writes `build/player-mem-shots` (the pictures of the
  owner page: the normal run forces OpenGL, which Xvfb's llvmpipe draws
  with a black grid).
- **Trim test:** it read the Trim button's place before the Player had
  reported its header (1.5 s after the start under load) and clicked
  nothing (15 checks failed in one run): it now waits for the trace.
  `PANERO_TEST_PLAYER_RENDER=memory` writes `build/trim-mem-shots` (the
  Trim pictures of `p29-advance`).
- **Tests** on this branch: `gui-player-test.sh` 44 + the start budget
  (533 ms under load; the same with and without the fix), 43 drawn in
  memory; `gui-photos-video-test.sh` 18, `gui-quickview-test.sh` 64,
  `ctest` 34/34. The fix is the same commit on `feature/p29-trim`
  (`01f8a3863`; here its cherry-pick `587134696`), with the key-frame
  fixtures from there (`0248fa3b9`).

## 2026-12-16 — Phase 30 in advance on `feature/p30-files`: Send by E-mail, the Archive row, Copy Share Link

Branch `feature/p30-files`, made from `feature/p28-photos` (`dbfdab1a0`);
not merged (owner rule). Agent decision on the order of Phase 30's
items: the type's actions first (FM-10, FM-1's missing rows, FM-9),
then FM-4 Recent, FM-3 Duplicates, FM-5 metadata columns, FM-6 What
takes space, FM-2 search, the first-start assistant, FM-8 last (as the
plan says).

- **Send by E-mail (FM-10, `9c9881c09`):** `PaneroSendMail`
  (`app/panerosendmail.*`) hands the files to the desktop's mail program
  with `xdg-email --subject … --attach …`. In the Photos, PDF and Video
  sections and Quick View's footer; other files get one general entry
  (never two). Photos over 10 MB together: a question (Send Smaller
  Copies / Send as They Are / Cancel); the copies are 1600 px JPEGs
  without the location (`PaneroImageSave`, the E-mail size of Convert &
  Resize) in `~/.cache/panero/e-mail/<time>` (700; folders older than
  two days removed), made on a worker with an Activity row and Stop.
  Other files over 20 MB: a warning. Folders: a question to send the
  files without them. Agent decision: "takes attachments" means the
  mailto: handler is one of Thunderbird, Betterbird, Evolution, KMail,
  Claws Mail, Sylpheed, SeaMonkey; otherwise (a browser, a web mail)
  Panero says so and "Show the Files" marks them in the panel
  (`PaneroViewerController::reveal`).
- **Extract Pages… (FM-1):** a PDF's menu and footer open it in Pages
  (`--position pages`, `PaneroPdfWindow::openInPages`).
- **PaneroPopup's height** now comes from the wrapped text at the width
  it gets, not from `sizeHint()` (a popup with two buttons had a gap
  under its heading). Agent decision; all popup suites pass.
- **The Archive row (FM-1, `bbf096008`):** "Extract To…" beside "Extract
  Here" (the pack group, D-024), and both in Quick View's footer. Which
  archives: `KrArcHandler::arcSupported` (the installed programs), so
  the callers decide the Archive type. `unpackTo(names)` and
  `unpackHere(names)` serve the footer. Icon `panero-extract-to`
  (Lucide folder-input). Quick View traces its footer buttons' places
  (`ui: quick view footer id=x,y`) for the window tests.
- **Copy Share Link (FM-9, `1200b592e`):** `PaneroShareLink`
  (`app/panerosharelink.*`) for one item on a mounted OneDrive, Google
  Drive or Dropbox: after Copy Path. `rclone link` runs as a process
  (stopped after 60 s); the first https line goes to the clipboard and a
  notice over the panels says "Link copied · anyone with the link can
  view". OneDrive and Dropbox: "Copy Share Link…" asks for an expiry
  first (Never, 1, 7, 30 days; the field has the focus); a refused
  expiry offers "Copy a Link Without Expiry". Google Drive: copied at
  once. The link is never traced. Icon `insert-link` (Lucide link).
  `PANERO_SHARE_LINK_TEST=<backend>` treats a stand-in drive as a
  service (window test only).
- **Tests:** new `gui-send-mail-test.sh` 22 (stub `xdg-email` and a stub
  Thunderbird as the mailto: handler; no program is started) and
  `gui-share-link-test.sh` 13 (an alias drive, the real rclone, a
  wrapper in `stage/usr/bin/panero-rclone` that answers only `link`,
  removed on exit; no real drive or link). `gui-type-actions-test.sh`
  19 (the archive). Regression: popups 51, PDF 111, Quick View 45,
  dialogs 4, file operations 17, convert 5, cloud 12; ctest 39/39.
- Not done: Copy Share Link in Quick View's footer (cloud files wait for
  Load there). Video's Trim… and Save Frame… come with the Player
  branches (not repeated here).

## 2026-12-16 — Phase 30 in advance: Recent and the pinned defaults (FM-4)

On `feature/p30-files` (`8007ed03d`), not merged.

- **Pinned defaults:** a new profile pins Home, Desktop, Documents,
  Downloads, Pictures, Music and Videos (missing folders left out);
  existing pins stay.
- **Recent:** `PaneroRecent` (`app/panerorecent.*`) and the pure
  `PaneroRecentList` (`app/FileSystem/panerorecentlist.*`, the xbel
  reader and the merge, unit test `panerorecentlisttest` 5). Panero's own
  history: folders the active panel showed and files opened from a panel
  (`ListPanelFunc::execute`), 40 kept in panerorc `[Panero Recent]`; the
  desktop's `recently-used.xbel` is read only, parsed again only when its
  time changed, watched and re-read when Panero becomes active. The
  merge and the existence check run in a worker; cloud and network paths
  are not checked. Home and the pins are left out. 8 shown.
- Agent decisions: a click on a recent folder opens it; on a file it
  shows it in its folder with the cursor on it (the sidebar navigates;
  "Open" is in its right-click menu): an owner question. "Clear Recent"
  forgets Panero's history and hides what the desktop listed until then
  (a time stamp); Panero never writes the desktop's list. The settings
  page "Drives & Cloud" is now "Drives & Sidebar" with a Sidebar group
  (Recent, Cloud). A right-click on any section title shows or hides
  Recent and Cloud.
- The sidebar traces its Recent and Cloud rows' places (`ui: recent
  section …`, `ui: cloud rows …`); `gui-cloud-test.sh`,
  `gui-share-link-test.sh` and `gui-cloud-freeze-test.sh` click the drive
  from the trace (the sections moved).
- **Tests:** `gui-recent-test.sh` 15 (the pins, the desktop's list
  filtered, a folder and a photo recorded, a file shown, Remove, Clear,
  Hide, shown again, the desktop's file unchanged); settings 29 (its
  bookmark folder is no longer `~/Music`), panel 75, cloud 12, share
  link 13; ctest 40/40.

## 2026-12-16 — Phase 30 in advance: Duplicates (FM-3)

On `feature/p30-files`, not merged.

- **Engine:** `PaneroDuplicates` (`app/FileSystem/paneroduplicates.*`,
  unit test `paneroduplicatestest` 7): files grouped by size, then a
  SHA-256 of the first 64 KB, then of the whole file; hard links and
  nested folders count once; empty files left out; hidden files only when
  asked. It lists one folder at a time, so a skipped folder (a cloud or
  network mount) is never listed: `QDirIterator`'s own recursion would
  have walked into it (found while building the window).
- **Window:** `PaneroDuplicatesView` and `PaneroDuplicatesController`
  (`app/paneroduplicatesview.*`) over the other panel, as Quick View. The
  search runs on a worker with an Activity row (Stop); cloud folders
  (Panero's mounts, `~/Cloud Offline`, Windows sync folders, gvfs) are
  skipped and counted. Keep rules Newest, Oldest, Shortest Path and In
  Folder (the 12 folders with the most files); a group always keeps one
  copy. Move Marked to Trash asks once (Panero's popup, short paths),
  checks size and date of every file again first (a changed file stays,
  and so do the marked files of a group whose kept copy changed), uses the
  panel's delete job (Undo), then the trashed files leave their groups.
  Entry points: a folder's menu (also marked folders), the empty space's
  menu, Tools › Find Duplicates… (`panero find duplicates`, ui.rc 41).
- `KrusaderView::takeOverlay`/`releaseOverlay`: one tool covers a panel
  at a time; Quick View and Duplicates close each other first, so the
  splitter's layout is restored before the next one changes it.
- Agent decisions: Esc in the list closes Duplicates (as the Search
  results in TOOLS-SPEC §5.2; Quick View's Esc only goes back to the
  panel); Enter shows the file in its folder through
  `PaneroViewerController::reveal` (the focus goes to the panel; Tab
  returns); the question always asks before the Trash, as the spec says
  ("asks once"), even with "Confirm Trash" off; "Include subfolders" is
  remembered (`[Panero Duplicates] Subfolders`). Found while testing: the
  footer's text widened the view and the splitter jumped when it changed;
  it wraps now.
- **Tests:** `gui-duplicates-test.sh` 39 (the menus, the question, the
  groups, every keep rule, the last copy refused, Tab/Space/Insert/Enter,
  the Trash and Ctrl+Z, a changed file left out, Esc, Quick View and
  Duplicates replacing each other, a cloud folder refused, Home searched
  with the two cloud folders left out). Regression: Quick View 45, panel
  75, type actions 19, popups 51; ctest 41/41.

## 2026-12-16 — Phase 30 in advance: metadata columns (FM-5)

On `feature/p30-files`, not merged.

- **Reader:** `PaneroFileFacts` (`app/FileSystem/panerofilefacts.*`, unit
  test `panerofilefactstest` 7 with a PNG, a two-page PDF and a WAV made
  in the test): KFileMetaData's extractors, metadata only (no text), one
  extraction at a time (the plugins are not promised to be thread-safe),
  a cache by path, size and time. KFileMetaData is optional in CMake
  (`PANERO_HAVE_FILEMETADATA`); the Debian package build-depends on
  `libkf5filemetadata-dev` and recommends `libkf5filemetadata-bin` (the
  extractors).
- **Panel:** columns Dimensions, Duration, Pages, Artist, Album and
  Camera after Rating (`KrViewProperties`, MAX_COLUMNS 0x13). Hidden
  until chosen (`KrInterDetailedView` keeps "Show …" keys for every
  optional column, as Date Taken and Rating already did; a state saved
  before the columns existed shows them hidden). The column menu has a
  "Details" section. The model reads the rows on screen and 40 rows
  around them (the detailed view reports them after scrolling, resizing
  or sorting), every row while sorted by one of the columns; never on
  slow (cloud, network) paths. Sorting: files without the value follow in
  both directions, then the name A to Z (as Date Taken). New columns get
  a fitting width (their values and the title with the sort arrow).
- Agent decisions: Camera is "maker model" without the maker twice
  ("Canon EOS R6", "Apple iPhone 12"); Artist falls back to the album
  artist; a panel of about 500 px shows at most one or two of these
  columns before scrolling sideways (the user chooses the columns).
- **Tests:** `gui-metadata-columns-test.sh` 17 (each kind of file, a
  text file without values, a cloud drive never read, 65 of 300 rows read
  before scrolling, End reads the end, sorting both ways and reading every
  row, the column menu). Regression: date taken 4, panel 75, settings
  29; ctest 42/42.

## 2026-12-16 — Phase 30 in advance: What takes space (FM-6)

On `feature/p30-files`, not merged.

- **Counting:** `PaneroSpace` (`app/DiskUsage/panerospace.*`, unit test
  `panerospacetest` 9) counts a folder in the caller's thread into
  Krusader's `File`/`Directory` tree, so the radial map draws the same
  tree: file sizes (as the panel shows them), hard links once (device and
  inode), symbolic links never followed, hidden files counted. Folders not
  counted stay in the tree, empty, with their reason: the ones the caller
  names (Panero: cloud and network folders), on Linux other drives and
  `/proc`, `/sys`, `/dev`, `/run`. `replace` puts a folder counted later
  in its place, `remove` takes a trashed one out; both fix the sizes above.
  Krusader's `fileTree.cpp` is now its own small library
  (`PaneroFileTree`) so the worker and its test need no widgets.
  Found while testing: Krusader's `Directory::remove` does not delete
  the entry, and `File::fullPath(root)` still starts at the top.
- **View:** `PaneroSpaceView` and `PaneroSpaceController`
  (`app/panerospaceview.*`) over the other panel through `takeOverlay`
  (Quick View and Duplicates close first): the summary and Count Again or
  Stop; Up and the folder's place ("Space › Big · 4.0 MiB"); List or Map
  (remembered, `[Panero Space] View`); the list with Name, Size and a
  Share bar, the largest first (500 rows, the rest summed in one row);
  the footer with the selection, Show in Panel and Move to Trash. Keys:
  Enter and Right into a folder, Backspace, Left and Alt+Up back out,
  Enter on a file shows it in its folder, Delete moves to the Trash,
  Menu or Shift+F10 the row's menu (Open or Count It, Show in Panel,
  Move to Trash), Tab back to the files, Esc closes. The map is
  Krusader's radial map without its own menu (it deletes without the
  Trash): a click on a ring goes into it, in the middle back out.
  Counting runs in a worker with an Activity row (Stop); the Trash is
  the panel's job (Undo), and the trashed rows leave the tree.
- **Entry points:** Tools' "disk usage" action (Alt+Shift+S) is now
  "What Takes Space" and opens the view (no Disk Usage window); a
  folder's menu and the empty space's menu. A cloud folder as the folder
  itself asks first ("Count what takes space in …?"), then counts all of
  it.
- Agent decisions: the file size is counted, not the blocks on the drive
  (as the panel, Properties and Duplicates; sparse files count their
  full size); other drives inside the folder are not counted until
  asked (as `du -x`); the old Disk Usage window's code stays (its
  `DiskUsage` widget is the sidebar's viewer), only the window is no
  longer opened; the dialog inventory no longer opens it.
- Found in review: a count (or a Duplicates search) replaced by a newer
  one left its Activity row behind; the row now goes when its worker
  ends, in both views. Closing What Takes Space frees the counted tree,
  and the map lets go of a folder before it is trashed or replaced.
- **Tests:** `gui-space-test.sh` 36 (the menus, the count with a hard
  link and hidden files, into folders and back by keys, the map and a
  click in its middle, Enter on a file, Tab both ways, the row's menu,
  Delete with the question, the sizes after the Trash, Ctrl+Z, Count
  Again, Home with a cloud folder not counted and then counted by Enter,
  a cloud folder asked first and counted whole, Esc, Quick View and What
  Takes Space replacing each other). Regression: Duplicates 39, Quick
  View 45, panel 75; ctest 43/43.

## 2026-12-16 — Phase 30 in advance: the search (FM-2), first part

On `feature/p30-files`, not merged. In progress: the engine and the index;
the bar, the results in the panel and the window test come next.

- **Engine:** `PaneroSearch` (`app/Search/panerosearch.*`, unit test
  `panerosearchtest`): names (every word in the name, or a pattern with
  `*` and `?`), the chips (kind of file by extension, changed since, larger
  than), hidden files as the panel shows them, cloud folders skipped (the
  caller's rule), inside documents: a document matches by its name or by
  every word in its text; text files are read here (up to 32 MB), PDF and
  office documents through `PaneroFileFacts::documentText` (KFileMetaData's
  extractors with plain text, sharing FM-5's lock), or not read at all
  where the desktop's index answered. Folders are hits by name while no
  chip is on. Hits are handed over in small groups as they are found.
- **Index:** `PaneroDesktopIndex` (`app/Search/panerodesktopindex.*`):
  LocalSearch / Tracker 3 over D-Bus (`org.freedesktop.LocalSearch3`, else
  `org.freedesktop.Tracker3.Miner.Files`; the endpoint's `Query` with a
  pipe and bound parameters, the cursor parsed as the endpoint writes it).
  It answers for the user folders it indexes by default (Desktop,
  Documents, Downloads, Music, Pictures, Videos) when it knows them;
  elsewhere the search reads the files. Found while testing: Qt keeps the
  sent message, with a copy of the pipe's write end, while a call is
  pending, so the call is released as soon as its reply is in.
- **Tests:** `panerosearchtest` 9 (and an index probe that runs only from
  `dev/scripts/search-index-test.sh`: a private Tracker 3 indexer in its
  own D-Bus session and a throwaway HOME, never the real index; PASS:
  it knows the user folders and finds a note by a word inside it);
  `panerofilefactstest` 7 (now also a PDF's text).


## 2026-12-16 — Phase 30 in advance: Find (FM-2), the bar and the results

On `feature/p30-files`, not merged. FM-2 is done; agent decisions marked.

- **The bar:** Krusader's search bar grows a Find state (`KrSearchBar`,
  Ctrl+F, Edit › Find…, the toolbar's Search): the field, the Subfolders
  (on, remembered) and Inside Documents switches beside it, a second row
  with the Type, Date and Size chips, the status ("Search results in
  Documents · 48 found") and Stop. Find sits on top of the list (agent
  decision: the quick search stays where it was configured). Typing still
  jumps to a name in the list; Enter searches; a switch or chip searches
  again once a search ran; with no words and no chip a hint says why
  nothing ran. Tab moves between the field and the chips (Tab is the
  window's panel switch otherwise: the bar takes its ShortcutOverride).
- **The results:** `PaneroFindSession` runs `PaneroSearch` in a worker and
  puts the hits into the panel's own virtual folder (`virt:/Search
  Results`, "… 2" for the next panel or tab) through a new
  `VirtualFileSystem::setFiles` (no O(n²) check); the panel opens it and
  reads it again as hits come (the first at once, then at most every
  0.4–1.5 s as the list grows); at most 5,000 (agent decision: then the
  search stops, "refine the search"). The bar stays while the results
  are shown; Esc or × goes back to the folder; a folder in the results
  opens it (the bar closes) and Back shows the results again. A name in a
  virtual folder is the full path: the list shows the name and a new
  Folder column ("~/Find/Photos", shortened in the middle), only while a
  list has such names; quick search and filter match the name. The
  Activity has a row with Stop while it runs.
- **Inside documents:** the desktop's index (LocalSearch) answers for the
  folders it covers; the rest is read (`Query::indexedFolders`, so Home
  mixes both). Cloud and network folders are never read (D-018; the
  status counts them); in a cloud folder itself only its own names are
  searched. Agent decision, not built: the estimate before a scan over
  30 s (TOOLS-SPEC §5.2): the status counts and Stop instead.
- **Actions:** the toolbar's "find" opens Find; Krusader's search window
  is Tools › Advanced Search… (Ctrl+S, action "advanced search";
  `paneroui.rc` version 42). The cloud folder rule of Duplicates and What
  Takes Space moved into `PaneroCloudScope` (one copy instead of three).
  The panel's trace says how long a folder took to read (`ms=`).
- **Tests:** `gui-search-test.sh` 43 (Ctrl+F, Enter with subfolders, the
  Folder column, Subfolders off, Type, Date and Size, no criteria, Inside
  Documents, Esc back, Quick View on a result, Delete and Ctrl+Z, a folder
  and Back, the other panel's own results with a cloud folder skipped,
  the toolbar's action; it stops itself if a panel leaves its HOME).
  `panerosearchtest` 9 (the index for some folders, reading the others).
  Regression: panel 75, Quick View 45, metadata columns 17, What takes
  space 36, Duplicates 39, type actions 19, pop-ups 51, PDF 111, tools 20,
  Recent 15; ctest 44/44.
- **Found and fixed while testing:** Tab in the field switched panels and
  the following keys walked the other panel out of the test's HOME (it
  only listed folders and ran one search over `build/`; nothing was
  changed); the test now stops when a panel leaves its HOME and presses
  Delete only on the results.

## 2026-12-17 — Phase 30 in advance: the first-start assistant (§7, FS1)

On `feature/p30-files`, not merged. The one-page first start became the
assistant of TOOLS-SPEC §7 (D-057 FS1); agent decisions marked.

- **Steps:** 1 the way of working (the three cards as before, and the
  Krusader import when a Krusader profile exists; Next waits for a card,
  Skip does not), 2 the look (System, Light, Dark; Panero look; file
  icons; list rows Compact, Comfortable, Spacious — agent decision: the
  "text size" of the spec is the row and icon size Panero already has,
  not a font size; drive buttons), 3 your folders (the default pins as
  check boxes for a new user, Recent, hidden files), 4 cloud drives (the
  sidebar section; "Connect a cloud drive when Panero opens"), 5 open
  with Panero (the default file manager switch and one switch per tool,
  each off), 6 ready (three keys that suit the chosen way of working, F1,
  a link to the user guide). Steps 4 and 5 are Linux only (agent
  decision: Windows has neither switch yet).
- **Buttons:** Set Up Later, Back, Skip, Next (Start Panero on the last
  step). Agent decision: Set Up Later saves the steps confirmed with
  Next and keeps the defaults of the rest (Skip takes a step back out);
  on the first step that means Krusader's commander marking, as before
  (owner check). Help › Welcome Assistant… (renamed from Welcome Page…,
  same action name) shows the same steps with Cancel and Apply; there
  "Connect a cloud drive now".
- **Add Cloud:** agent decision: not inside the assistant (it is its own
  popup flow); the choice is stored (`[Panero] Connect Cloud After
  Start`) and `PaneroFirstStart::afterStart` opens the sidebar's Add
  Cloud 0.6 s after the main window shows, once.
- **Pins:** `PaneroNavigationDock::defaultPins()` is the one list of
  default folders (the sidebar's first start and the assistant); the
  ones a new user unticks are kept in `[Panero Pins] Left Out Defaults`.
- **Keyboard:** each step starts on its first control; the cards are an
  exclusive group (arrow keys move between them, Tab leaves the group).
- **Tests:** `gui-first-start-test.sh` 27 (the steps in order, Next
  waiting for a card, Skip, the settings the confirmed steps write and
  nothing from a skipped one, Connect a cloud drive opening Add Cloud
  once, Help's assistant with the current way of working and Cancel, Set
  Up Later on the first step: nothing saved, the default pins). `gui-settings-test.sh` and `gui-panel-test.sh`
  click through the new steps. Regression with Find and the assistant:
  settings 29, panel 75, archive 17, search 43, Recent 15, cloud 12;
  ctest 44/44.

## 2026-12-17 — Phase 30 in advance: other programs' Open and Save dialogs (FM-8)

On `feature/p30-files`, not merged. FM-8 is done, so Phase 30 is built in
advance; agent decisions marked.

- **The minimum part** (Panero never opens another file manager) was
  already true: Print's "Open" opens the saved PDF in its program and
  "Show in Panero" shows the files in a panel; every "Show in folder"
  goes to a panel; the radial map's "Open File Manager Here" cannot be
  reached (Panero's map has its own clicks).
- **`panero-portal`** (`app/Portal/`, libexec): the desktop portal's
  FileChooser backend (OpenFile, SaveFile, SaveFiles, Request.Close),
  Qt Core and D-Bus only, started by D-Bus activation. Each request
  starts `panero --portal-chooser` (agent decision: Panero's own program
  in a mode before KCrash and the single instance, so the chooser has
  Panero's look; a crash ends at once instead of waiting for a crash
  dialog) with the request as JSON on its input; the chooser answers on
  its output. Fault rules: no program, no window within 5 s (a precise
  timer: a coarse one fired at 4.8 s), or the chooser ending without an
  answer: the same request goes to the backends the dialogs had before
  (the line Panero replaced, else `default=`, else the desktop's UseIn
  backends, then GTK's) and their answer is passed on; none there: the
  request ends with 2. The chooser ends when panero-portal is gone (its
  process id comes in the request: found when a stopped panero-portal
  left a chooser open).
- **The chooser:** the ToolKit's `PaneroFileChooser` in a window of its
  own, with a Save kind (a name field, the base name selected, Replace
  asked with Panero's pop-up, Cancel the default), a list of the
  program's filters (MIME types become their patterns; a filter without
  patterns shows every file, never none), Ctrl+Enter accepts, Enter in a
  list without a current item takes the folder shown. SaveFiles chooses a
  folder and asks once when files of those names are there. Agent
  decisions: the program's extra choices are not shown (their initial
  values are answered); the places are the chooser's own (not the
  sidebar's pins); X11 keeps the dialog above the program's window,
  Wayland does not yet.
- **The switch** (Settings › Desktop Integration, "Open and Save
  dialogs", off): writes the user's `<desktop>-portals.conf` (a copy of
  the configuration in use, so every other portal stays as it was) with
  `org.freedesktop.impl.portal.FileChooser=panero;`, and puts it back
  when off (a file the user had: the replaced line is kept in a comment
  and restored byte for byte; a file Panero made: removed). **Found
  while testing:** xdg-desktop-portal 1.18.4 ignores a line's order (it
  takes the first installed backend in its own order: UseIn for the
  desktop first, then by name), so `panero;gnome;gtk;` gave GNOME's
  dialog; Panero is now alone on the line. Disabled, with a note, when
  `panero.portal` is not installed (AppImage, a local build). The
  desktop reads it at the next sign-in (agent decision: no restart of
  the user's portal from Panero).
- **Tests:** `paneroportaldialogtest` 9 (requests, answers, the
  portals.conf text, the switch in temporary folders). `gui-portal-test.sh`
  47 in a private D-Bus session with its own panero-portal, GTK backend
  and portal: the three methods, filters, Replace, Esc, the program's
  Close, panero-portal stopped while open; faults: no chooser program,
  a chooser without a window (GTK's dialog after 5.1 s), a chooser
  killed while open, no fallback at all; the switch through Settings;
  the real portal reading the user's file, and a program (a small GLib
  client: `gdbus call` leaves the bus and the portal then closes its
  request) getting a file through the portal from Panero's chooser.
  `test-deb.sh` allows and checks the two new files under /usr/share
  (not run: it needs a package build).
- **Process hygiene:** the first test run stopped early (an unset
  variable) and left its own panero-portal, GTK backend, chooser, Xvfb
  and bus; they were found by their HOME and stopped by PID. The test
  now has an exit trap and lists what its private bus started.
- **Regression** after the file chooser's changes (Save kind, filters,
  the name field): gui-pdf 111, gui-pdf-fill 36, gui-settings 29,
  gui-import 11, gui-first-start 27, ctest 45/45 (with
  `paneroportaldialogtest`), all passing.

## 2026-12-17 — Owner pages for the work built in advance

The last item of the advance order (2026-12-16): one owner page per
phase built ahead, for when the owner reaches it. Specs in `dev/pages/`
(`p26-advance.json` … `p30-advance.json`), pages made with
`dev/scripts/owner-page.py` into `build/owner-pages/`, each checked with
`owner-page-test.py`; the table, how the pictures are made and what
was found: `dev/ADVANCE-WORK.md`, "Owner pages for the advance phases".

- **Pages:** Panero PDF (21 pictures; W1, W2, C1), Panero Player (13;
  S1 Space in Photos, S2 one window, L1 the GPL-3 libmpv), photo work
  (12; Q1), Phase 29 (14; Fill & Sign's button, Cancel's place, the
  key-frame note), the file manager (24; Q1–Q8). Every question has a
  recommendation. Pictures are the window tests' own, cropped where a
  popup is the point.
- **Found while making them** (agent decisions, each small):
  - The Player's pictures had a black grid: the Player test forces
    OpenGL, which Xvfb's llvmpipe draws so. `PANERO_TEST_PLAYER_RENDER=
    memory` takes them drawn in memory, as on a computer without a
    graphics card (`feature/p27-player`, `feature/p29-trim`).
  - Drawing in memory, a phone video held upright made libmpv abort
    (`mp_image_crop` assertion in its software drawing): Panero
    crashed. Fixed on both Player branches: libmpv is asked not to turn
    the picture (`video-rotate=no`), Panero reads the turn
    (`video-dec-params/rotate`) and turns the frame itself; size and
    Save Frame follow. The OpenGL way is unchanged. Checked against
    libmpv's own turned frame.
  - "Cannot be played" showed the previous video's last frame behind
    it: the message is now opaque on black.
  - The first-start assistant's buttons were plain, unlike Panero's
    pop-ups: `PaneroPopup::styleButton` (new, public) gives Next and
    Start Panero the accent look, Later, Back and Skip the plain one.
  - The Trim test clicked Trim before the Player had reported its
    header when the machine was busy: it now waits for the trace.
  - Phase 25A's `paneroactivitywindow.cpp` line 504 uses a C++17
    `if (init; condition)` (a test trace; GCC warns). Not changed on
    `feature/p25a-base` (the dev.3 build): an open item for its fix
    round.
- **Seen, not changed:** a turned video's status line gives the file's
  own size; the file chooser's dates are in a short format unlike the
  panel's; a PDF list box's chosen row is Poppler's white on black.
- The Player's 500 ms start budget was missed by 15–90 ms in these
  runs; the same start with and without the fix (three runs each) gave
  the same times: the machine's load (about 3.6), not the change.
- **Tests:** here `gui-first-start-test.sh` 27, `gui-popups-test.sh` 51,
  `gui-settings-test.sh` 29 (the button change touches every pop-up);
  the five pages 15/15 each in `owner-page-test.py`. The Player
  branches' numbers are in their own log and `dev/ADVANCE-WORK.md`.

## 2026-12-17 — In advance: the integration rehearsed, Panero Text's options, upstream re-checked

The owner asked which other steps could be done in advance (Qt 6 named
as an example), then: "Do all the 3 steps that you mentioned". Qt 6 is
not started: D-056's trigger has not come (no Zorin OS 19 beta or date;
Zorin OS 18.1 has Qt 6.4 and no KF6). The details of all three are in
`dev/ADVANCE-WORK.md`, "Done in advance after the owner pages".

- **Integration rehearsal** (agent decision: a scratch branch, so no
  advance branch is merged): `rehearsal/integration` from
  `feature/p25b-toolkit` with every advance branch merged in the
  planned order, `git rerere` on so the resolutions replay at the real
  integration. Code conflicts only at 28 after 27 (the image viewer:
  slideshow and video together), Trim after 28 (a test) and 30 after
  Trim (CMake checks, the file menu's Video and Archive rows); one
  integration fix (`6880a4a45`, the type-actions test's rows).
- **Found by it:** Phase 30's new rows moved two places that window
  tests clicked at fixed positions (the dialogs switch in Settings,
  pushed down by the Player's switch; the sidebar's folder tree,
  pushed down by Recent, already failing on `feature/p30-files`).
  Fixed on `feature/p30-files` (`0bbc6bf7a`): with `PANERO_UI_TRACE`
  Settings and the sidebar say where they are, the tests read it.
- **Found, not a product problem:** window tests in a deep worktree
  fail because KIO's worker socket path passes 108 characters; run them
  from a short path (the cloud tests from the main checkout with
  `PANERO_TEST_STAGE`).
- **Panero Text (Phase 31):** the proposal `dev/TOOLS-SPEC.md` 8.1,
  the page `p31-text-options` (3 pictures to accept, X1–X7), pictures
  from a mockup on `mockup/txt` (Kate's real editor component in the
  kit's window; agent decision: a mockup branch, never merged, so the
  phase's own code starts from the answers). The build needs
  `libkf5texteditor-dev` later.
- **Upstream re-check:** `dev/BACKPORTS.md` on `feature/p25a-base`
  (list only).
- **Tests:** the rehearsal build: `ctest` 47/47 and every window suite
  passing (the list in `dev/ADVANCE-WORK.md`); here after the fix
  `gui-portal-test.sh` 48, `gui-cloud-restart-test.sh` 8,
  `gui-cloud-test.sh` 12, `gui-recent-test.sh` 15,
  `gui-settings-test.sh` 29; the page 16/16 in `owner-page-test.py`.


## 2026-12-18 — The owner's test of 0.6.0~dev.3

- The page went to the owner as a claude.ai page again (the owner's
  wish: a link to click; the local file stays as the fallback):
  https://claude.ai/artifact/JL6eSRAKgjTeysTbGeuXKG, answers in its
  database document `tests/p25a-dev3`.
- All 14 pictures accepted; T1 (a real interrupted copy) and T2 (the
  viewer's toolbar and window place) work; N1 (a): **Phase 25A is
  done, start 25B.**
- New requests (listed under Phase 25A in `dev/PLAN.md`, "From the
  dev.3 test"): the packing window in the new look, a bigger Activity
  state (options with mockups), the F-key bar showing Shift's commands,
  the photo viewer remembering its size and maximized state, Open in
  VS Code for folders (done as a service menu on the owner's machine,
  not in Panero).

## 2026-12-18 — Phase 25B integrated, the dev.3 requests

- `feature/p25a-base` (records of the dev.3 test) merged into
  `feature/p25b-toolkit` (c090fa72d): only PLAN, LOG, AGENTS,
  ADVANCE-WORK and BACKPORTS changed; no conflict, nothing for rerere.
  The branch builds.
- **Packing window** (3f1dad1b6): the owner's "window when we pack" is
  the progress window of every file operation (`PaneroJobWindow`), not
  the Compress pop-up (already new). It now has the pop-up look: the
  operation's icon on a tinted disc (red for a permanent delete), the
  heading in bold with the percentage, quiet From/To captions, a slim
  accent bar, amount and speed in one line, Cancel and an accent "Keep
  in Background". `gui-popups-test.sh` 51/51. Also the C++17
  `if (init; cond)` in the Activity flyout's trace (ADVANCE-WORK's open
  item) is gone.
- **Photos' window** (8be670e72): the size and the maximized state are
  saved when the window closes ("Image Viewer": Window Size, Window
  Maximized) and used for the next photo; full screen entered from a
  maximized window counts as maximized; a maximized window keeps the
  size it restores to. New `gui-imageviewer-window-test.sh` runs under
  GNOME Shell (real Super+Up, Super+Down, Alt+F4): 9/9.
- **F-key bar's Shift layer** (424e6d50e): after a quarter second of
  Shift alone each key shows its Shift face in its own place (Multi-Rename
  F2, View… F3, New File F4, Copy Later F5, Move Later F6; F7–F9 have no
  Shift command and are empty). No relayout, one repaint; a capital or
  Shift+arrows never change the bar (any other key cancels the wait).
  Agent decision: the Shift face shows "F2", not "Shift+F2" (it never
  fit beside "Multi-Rename" at 1280–1560 px; Shift is the key being
  held); screen readers hear "Shift+F2". New `gui-fnkeys-shift-test.sh`
  7/7 light and dark.
- **Activity button options** (7cd7adc17): the button draws itself
  for `PANERO_ACTIVITY_LOOK` b (the ring as large as the button, the
  percentage inside), c (wider while files are copied: ring, percentage,
  time left), d (wider: a small card with what runs, a slim bar,
  percentage and time left); without the variable it is today's (a).
  KIO reports no speed for a copy of many small files, so the button
  measures the bytes done over the last seconds. Pictures from a real
  copy of 30,000 files, light and dark:
  `dev/scripts/make-activity-mockups.sh` (8 checks). Page (claude.ai,
  the owner's wish): https://claude.ai/artifact/Fj6yhTXPr65dQM1bYRtsTM,
  answers in db doc `tests/p25b-activity` (A1; recommended D).
- **Start budget:** the first measurement (410 ms against dev.3's
  280 ms of 2026-12-11) was the machine's load (about 3.9). dev.3 was
  built from its tag in a worktree and measured alternately with dev.4:
  dev.3 350/345 ms, dev.4 374/356 ms. The F-key bar looked up its Shift
  commands at start (8 keys × every action): now at the first Shift, in
  one pass. Then dev.3 353/346 ms, dev.4 363/356 ms (+2.8 %); idle RSS
  170 → 172 MB (+1.2 %). Within the budget.
- **Found:** `build/bin/tools/panero_pdf.so` and `build/stage` were left
  from building `feature/p26-pdf`/`p30-files` in the same `build/` on
  2026-12-17: `panerotoolstest` failed ("pdf" available). Removed, the
  stage made again. An integrating agent should clear `build/stage` and
  `build/bin/tools` when switching branches.

### Test build 0.6.0~dev.4

- `dist/panero_0.6.0~dev.4-1_amd64.deb` from 0a2df3d15 (local tag
  `v0.6.0-dev.4`, not pushed): 27/27 autotests in the container; lintian
  without E/W, two infos (the known unused override, a spelling hint
  inside a linked library; the missing `Keywords=` of dev.3 is gone);
  test-deb 119 passed, 0 failed (1 skipped), upgrade from 0.6.0~dev.3.
- Window tests (all passing): pop-ups 51 light + 51 dark, fnkeys-shift
  7, jobs 27, panel 75, fileops 17, crash 22, imageviewer panel 19, view
  10, editor 11, activation 2, open-with 6, window 9, print 85, quickview
  43, type-actions 8, tools 19, dialog 4, archive 17, sort 8, raise 6,
  filemanager 21, rename 2, settings 24, help 34, look 30, cloud 12,
  cloud-freeze 1 (no main-thread wait); ctest 28/28.
- Owner page https://claude.ai/artifact/3Bx9YHZp7tkgpa5UtNtonU (local
  `build/owner-pages/p25b-dev4.html`, spec `dev/pages/p25b-dev4.json`,
  answers in db doc `tests/p25b-dev4`): 16 pictures (packing window light
  and dark, the Shift layer, the design build's 10 before/after pictures
  of p25b-design, FM-1's menu and Quick View), T1 and T2 to try, D1, T1,
  S1, N1; owner-page-test 15/15 (the Activity page 16/16). Nothing is
  merged into `main`.

### More Activity proposals (the owner: "find some other practical proposals beside mine")

- Four looks that show the state somewhere else, next to today's button
  (new `app/JobMan/paneroactivitylooks.{h,cpp}`, `PANERO_ACTIVITY_LOOK`
  e–h): **E** a 3 px progress line along the toolbar's lower edge; **F**
  the status row of the panel the files go to (moving or deleting: the
  one they come from) fills up with what runs, the percentage and the
  time left, a click opens the progress window; **G** a card at the
  bottom right above the panels' status rows (after 0.8 s; Pause,
  Cancel, × hides it until the next operation; a click opens the
  progress window); **H** the window title starts with "23 % · " and the
  taskbar gets `com.canonical.Unity.LauncherEntry` (progress and count;
  JobMan links Qt5::DBus outside Windows).
- `PaneroActivityTransfer` knows the folders: `from` and `target` (F
  picks its panel by them). The shared parts (summary of what runs, the
  time left from the bytes of the last seconds) moved from the button
  into `PaneroActivityLooks`; the button looks b–d use them.
- Found: Zorin's taskbar (zorin-taskbar) shows the LauncherEntry
  `count` as a badge, and only while another window is active (it clears
  the count of the focused app, as for notifications); it has a
  `progress-show-bar` setting but this version draws no bar. Ubuntu's
  dock and KDE draw the progress.
- Pictures: `make-activity-mockups.sh` now shoots a–h (crops per look;
  checks for E, F's panel, G, H's title and D-Bus signal: 28 checks);
  new `make-activity-outside-mockup.sh` for H under GNOME Shell with
  Zorin's taskbar in a throw-away profile. Page updated (8 looks; A2
  "besides the button", recommended H). E–H are not in the dev.4
  package: they come with the next test build.
- Checks after the change (default look A): jobs 27, fileops 17, panel
  75; ctest all passed; activity looks 28/28; the page's test 16/16. The
  page https://claude.ai/artifact/Fj6yhTXPr65dQM1bYRtsTM was updated
  (version 1797610390-8843; the db declaration kept).

## 2026-12-18 — The owner's answers on 0.6.0~dev.4; the 25B fix round

- **Answers** (db docs `tests/p25b-dev4` and `tests/p25b-activity`): all
  18 checks of the 25B page accepted; D1 (a) the look the tools copy, T1
  (a) "photo.jpg — Panero", S1 (a) Shift+F8 = Delete Permanently, N1 (a)
  25B done, start Phase 26. Activity: B, C, D accepted, A1 (c), A2 none,
  "make B, C and D selectable in the options … Make C as default". Notes:
  saving in Photos in the Panero look; the VS Code logo on "Open in VS
  Code"; K4's − and + the whole height with text under the icons; Edit in
  Quick View's footer.
- Then the owner: "go ahead and do all steps" (the proposal of this
  session: the 25B notes, Phase 26 and Phase 27 integrated, the
  recommended answers of the p26/p27 advance pages — W1, W2, C1, S1, S2
  and L1 (Ubuntu's GPL-3 libmpv) — and one test build 0.8.0~dev.1 for
  both phases).
- **Activity button setting:** Settings › Appearance › Activity button:
  Ring with the percentage (B), Percentage and time left (C, default),
  Small card (D); `[Panero Appearance] Activity Button=ring|progress|card`;
  applied at once (`PaneroAppearance::settingsChanged` →
  `PaneroJobsAction::reloadLook`). Look A (the small ring icon), the E–H
  prototypes, `PANERO_ACTIVITY_LOOK` and `make-activity-outside-mockup.sh`
  are gone; `make-activity-mockups.sh` became
  `gui-activity-button-test.sh` (default, ring, card in light and dark:
  the look each gives during a real copy; 80,000 files now, 30,000 ended
  before the picture on a quiet machine): 12/12. The menus' Activity
  entry keeps the ring icon.
- **Shift+F8** is a default shortcut of "Delete Permanently"; the Shift
  layer shows "Delete F8" (`gui-fnkeys-shift-test.sh` 7/7).
- **K4:** `PaneroZoomGroup`'s − and + expand to the group's height (with
  text under the icons the level button is taller); checked with a
  picture of the hovered − (full height).
- **Edit** (`edit-photo`) in the Photos type actions for one photo: the
  menu and Quick View's footer; `PaneroImageViewer::beginEditWhenReady()`
  (Edit at once, or when the photo is shown). `gui-type-actions-test.sh`
  10/10 (two new checks: Edit in one photo's menu, Edit opens Photos'
  Edit).
- **VS Code's icon:** `Icon=vscode` is only in `/usr/share/pixmaps`;
  `QIcon::setFallbackSearchPaths` gets that folder (not on Windows).
- Settings test 25/25 (new: an applied setting reaches the Activity
  button); jobs 27/27 with look C.

## 2026-12-18 — Phase 26 integrated: 25B merged in; W1, W2, C1

- `feature/p25b-toolkit` (with the fix round) merged into
  `feature/p26-pdf` (4a3cc6eb1): the conflicts were the fix round's Edit
  beside p26's Create PDF (viewer start modes `View, Print, Sheet, Pdf,
  Edit`, the Photos type actions `open-photos, edit-photo, rotate-left,
  rotate-right, create-pdf, print, photo-sheet`), USER-GUIDE and this
  log; rerere recorded them.
- **W1 (a):** Photos saves in Panero's look. `PaneroSavePopup` gained a
  Pictures start (`pictures`), a Format choice (`formats`, the names and
  the hint follow it) and returns the format and the files the user
  agreed to replace. Print, Create PDF and Photo Sheet ask through it
  (`paneroprintsavedialog.*` removed); the editor's save question is a
  `PaneroPopup` (Discard Edits / Cancel / Save a Copy… / Replace
  Original, Advanced inside, the last answer remembered) and Save a Copy
  / Export a Copy use the popup with JPEG, PNG, TIFF, HEIC.
- **W2 (a):** `paneroTrashFirst()` (KIO::trash) moves a file the user
  agreed to replace to the Trash before Print or the editor writes.
- **C1 (a):** Create PDF's Margins (None, Small = 1 cm) in the Quality
  box, only in Create PDF (in Print the row pushed Custom's fields out of
  the panel: two Print checks failed, fixed), remembered as `PDF
  Margins`. "The photo's own size" is deferred (one paper per layout;
  D-061).
- D-061 records the answers. Print test 108/108 (new: Margins, the saved
  page white on all four edges).

## 2026-12-18 — Phase 27 integrated; test build 0.8.0~dev.1 (Phases 26 and 27)

- `feature/p26-pdf` merged into `feature/p27-player` (a39d5c2ab): Photos'
  CMake list (panerotrashfirst, the Tools link), `closeEvent` (stop the
  video, then save the window size), the advance map and this log.
- The owner's answers S1, S2, L1 (a) are as built; D-062 records them and
  the licence: LICENSING.md, `debian/copyright` (Comment) and PROVENANCE
  say that the package as a whole follows GPL-3 because Ubuntu's libmpv2
  is GPL-3+, while Panero's own code stays GPL-2.0-or-later.
- **Found and fixed while integrating:**
  - The cloud-freeze test now also opens a real PDF in Panero PDF, a
    video in Quick View and the same video in Panero Player on the stopped
    drive (pictures `build/cloud-freeze/04–06`). Panero Player froze the
    window: `PaneroMediaPlaylist`'s constructor called `QFileInfo::isFile`
    and listed the folder on the GUI thread. `openFiles()` now starts with
    `PaneroMediaPlaylist::named()` (the paths as given, no disk access;
    libmpv opens the file on its own thread) and reads the folder on the
    Player's worker pool; `listRead()` swaps the list in (or says "cannot
    be found"). Unit test `namedPlaylistReadsNothing`.
  - `gui-imageviewer-window-test.sh` failed on this branch only (p26 passed,
    checked with a p26 build in a temporary worktree): a window Photos
    opened maximized was un-maximized by GNOME Shell at once. Bisected to
    the video page in Photos' page stack: its media bar raised the
    window's minimum width (235 → 272 px), and with it Mutter did not keep
    the maximized state. The page's size policy is now Ignored (as the
    video view in it); `restoreWindowSize()` moved to the end of the
    constructor.
  - The package build failed in `paneroplayerdatatest`: in the container's
    C locale QCollator's numeric mode does nothing ("Clip 10" before
    "Clip 2"). The folder list sorts naturally itself now.
- **Window tests (all on `feature/p27-player`, the last build):** activity
  button 12, archive 17, cloud-freeze 1 (now with the tools), cloud-restart
  7, cloud 12, crash 22, date-taken 3, dialog 4, filemanager 21, fileops
  17, fnkeys-shift 7, help 34, imageviewer (activation, editor 11,
  open-with 6, panel 19, harness, view 10, window 9), jobs 27, look 30,
  panel 75, pdf 111, photos-video 18, player 45 (OpenGL) + 43 (memory),
  popups 51, print 108, qt5ct 3, quickview 64, raise 6, rename 2, settings
  32, sort 8, tools 20, type-actions 10; ctest 34/34. `gui-followup-test.sh`
  still stops at its stale click (known, PLAN).
- **Budgets:** PDF first page 28 ms (300 pages: 34 ms; budget 300), a
  video starts in 319 ms with OpenGL (budget 500; in memory 1.7 s, no
  budget), start to window 269 ms and idle RSS 165 MB / PSS 93 MB
  (`budget.sh`, 5 runs; the installed 0.6.0~dev.4: 282 ms, 172 MB); no tool
  plugin loaded at start.
- **Package:** `dist/panero_0.8.0~dev.1-1_amd64.deb` (`build-deb.sh`:
  33/33 autotests in the container, lintian: only the known I/X notes);
  `test-deb.sh` 119 passed, 0 failed (1 skipped), upgrade from
  0.6.0~dev.4. Local tag `v0.8.0-dev.1` (not pushed).
- **Owner page:** https://claude.ai/artifact/Js2um4sLioYVB7fTzgfUT8 (spec
  `dev/pages/p26p27-dev1.json`, answers in db doc `tests/p26p27-dev1`;
  local file `build/owner-pages/p26p27-dev1.html`, owner-page-test 15/15):
  the nine dev.4 notes, the PDF and Player pictures, five things to try,
  N1 (26 and 27 done → Phase 28) and M1 (25A–27 into `main`).
- Untouched: `main`, `feature/p28-photos`, `feature/p29-trim`,
  `feature/p30-files`.

## 2026-12-19 — 0.8.0~dev.1 tested; fix round 0.8.0~dev.2 (D-063)

Branch `feature/p27-player`. The owner's answers on the dev.1 page (db
doc `tests/p26p27-dev1`): all checks accepted, T4 works, T2/T3 not tried;
T1 (video) and T5 (Activity opens by itself) problems; notes: no taskbar
icons for PDF and Player, make PDF and Player the defaults after
installing, PDF "more like Adobe Reader" (pan or arrow, select text),
video bad in Photos, Quick View and Player. N1 = b (another round),
M1 = b (`main` unchanged). Recorded in D-063.

- **How the video problem was found:** the window tests run on Xvfb
  (X11); the owner runs GNOME 46 on Wayland. A private headless GNOME
  Shell (`gnome-shell --headless --wayland --virtual-monitor`, temporary
  HOME and runtime folder, Zorin's extensions, a test extension that
  turns on unsafe mode for Eval and Screenshot) showed it with copies of
  the owner's videos (HEVC 1080p, turned by metadata; the copies and the
  pictures of them stayed in the session's scratch folder and were
  deleted). Now `dev/scripts/lib/gnome-session.sh` and
  `dev/scripts/gui-wayland-test.sh`.
- **Fixes:** (1) frames drawn in memory are made opaque
  (`PaneroMpv::opaqueFrame`): libmpv's `bgr0` leaves the fourth byte
  undefined and a Wayland window took it as alpha (Photos, Quick View,
  Player in memory: transparent, black, torn). (2) `cscale=bilinear`:
  libmpv 0.37's default chroma scaler with hardware decoding (nv12) and a
  turned picture put the colour in other places than the brightness
  (ghosted, sepia) in the OpenGL Player; checked against ffmpeg's frame;
  `hwdec=no` and `gpu-dumb-mode` also fixed it, other options did not.
  (3) `hwdec=vaapi-copy,auto-copy-safe`: `auto-copy-safe` took NVDEC and
  woke the laptop's NVIDIA card. (4) the probe turns the strip frame and
  gives the size as shown; the Player's facts follow the turn when libmpv
  reports it. Player statistics in the trace (`PANERO_PLAYER_STATS=1`,
  libmpv's log with `PANERO_PLAYER_LOG`).
- **Taskbar icons:** GdkPixbuf sniffs only the first bytes; Panero's SVGs
  began with a long comment, so GNOME Shell could not load the tools'
  icons. `<svg>` first in all app SVGs; PNGs 16–256 px for PDF, Player
  and Text (`render-icons.sh`, installed by `app/Tools/CMakeLists.txt`).
- **Defaults once:** `PaneroDefaultPrograms::makeToolsDefaultOnce()` 2 s
  after the first window (file manager, tool or Photos): PDF and Player
  on unless the user set the switch; "Tools Made Default" in
  `[Panero Integration]`. The launcher's MIME types are read with
  `KDesktopFile` from the installed launcher.
- **Activity:** `popupForNewJob()` opens the flyout only when no Activity
  button is visible (trace `ui: activity new job shown in the button`);
  `gui-jobs-test.sh` and `gui-crash-test.sh` follow.
- **Panero PDF:** Select Text (V) and Hand (H) in the header (checkable,
  remembered as `Pointer`), Hand drag and middle-button drag pan, a Hand
  click follows links, Ctrl+A selects the page's words, a context menu.
  Line icons `panero-select` (lucide mouse-pointer-2) and `panero-hand`
  (lucide hand) from lucide-static 0.460.0.
- **Quit signals:** SIGTERM/SIGHUP/SIGINT now write to a socket; the main
  thread saves and quits (the handler's save corrupted the heap while a
  video played in Quick View: "corrupted double-linked list", a crash on
  quit; found by the Wayland test).
- **Window tests (all, the last build):** activity button 12, archive 17,
  cloud-freeze 1, cloud-restart 7, cloud 14 (now: the copy shows in the
  button, a click opens the tabs; the trace gives the button's place),
  crash 22, date-taken 3, dialog 4, dnd-flatpak 3, filemanager 21,
  fileops 17, fnkeys-shift 7, help 34, imageviewer (activation 2, editor
  11, open-with 6, panel 19, harness, view 10, window 9), jobs 26, look
  30, panel 75, pdf 118, photos-video 18, player 45 (OpenGL) + 43
  (memory), popups 51, print 108, qt5ct 3, quickview 64, raise 6, rename 2,
  settings 37, sort 8, tools 20, type-actions 10, **wayland 23**; ctest
  34/34. `gui-followup-test.sh` still stops at its stale click (known).
- **Watch:** `gui-imageviewer-window-test.sh` failed 3 of 9 runs at "the
  window manager maximized it" (Mutter on X11 left the window at its
  saved size), then passed 21 of 21; 0.8.0~dev.1's package passed 12 of
  12 in the same rounds. Before the passing runs, two at-spi buses left
  by earlier `gui-fileops-test.sh` runs (test HOME, displays :82 and
  :87) were stopped by PID. If it fails again, compare with dev.1 first.
- **Budgets:** PDF first page 42 ms (300 pages: 40 ms; budget 300); a
  video starts in 368 ms with OpenGL (budget 500); start to window 281 ms,
  idle RSS 165 MB / PSS 73 MB (`budget.sh`, 5 runs); no tool plugin loaded
  at start.
- **Package:** `dist/panero_0.8.0~dev.2-1_amd64.deb` (`build-deb.sh`:
  33/33 autotests in the container, lintian: only the known I/X notes;
  the tool PNG icons are in it); `test-deb.sh` 119 passed, 0 failed
  (1 skipped), upgrade from 0.8.0~dev.1. Local tag `v0.8.0-dev.2` (not
  pushed).
- **Owner page:** https://claude.ai/artifact/SwRActV8LZXNdRoFb3QLSo (spec
  `dev/pages/p27-dev2.json`, answers in db doc `tests/p27-dev2`; local
  file `build/owner-pages/p27-dev2.html`, owner-page-test 15/15): ten
  pictures (video on Wayland in Photos, Player and Quick View, the
  taskbar icons, the defaults, the Activity button, Select Text and
  Hand), six things to try, P1 (Photos the default too?) and N1 (26 and
  27 done → Phase 28).
- The copies of the owner's videos and every picture of them were deleted
  from the session's scratch folder; the page shows only the test video.
- Untouched: `main`, `feature/p28-photos`, `feature/p29-trim`,
  `feature/p30-files`.

## 2026-12-19 — 0.8.0~dev.2 tested (D-064); Phase 28 integrated; the dev.2 fixes; test build 0.9.0~dev.1

The owner submitted the 0.8.0~dev.2 page (db doc `tests/p27-dev2`): all
ten pictures accepted, T2–T6 work, T1 a problem ("full screen is also
breaking the app, it is all black. The rest works good."); P1 (a) Photos
the default too, once at the first start; N1 (a) 26 and 27 done, start
Phase 28. In the chat: split the Activity button (option a: one Cloud
button beside it); in the Player's strip the thumbnails still had a mark;
the wheel stopped at a video in Photos; no "Opening image…" text when
scrolling fast. All of it for the next build with Phase 28.

- **Branch `feature/p28-photo-work`** from `feature/p27-player` (agent
  decision: a new branch named after the phase being tested). Merged
  `feature/p28-photos` up to its last Phase 28 commit `94f7f83b2`
  (PH-4, PH-6, PH-7, PH-9, PH-3, PH-2); Phase 29's parts on that branch
  (Similar Photos, Markup, Fill & Sign) stay for Phase 29's build
  (agent decision: one test build per phase). Conflicts resolved as in
  the rehearsal (rerere replayed only USER-GUIDE; the rest by hand, the
  same resolutions): Photos' Space, the photos fetched ahead, a video
  turning off Convert; `ViewerStart` with Edit, Slideshow, Convert; the
  Save popup's formats with its folder variant; the type actions; the
  icon map; `gui-type-actions-test.sh` (Slideshow and Convert with the
  marked photos, then Edit with one); ARCHITECTURE; LOG. ctest 37/37;
  slideshow 10, rating 9, convert 5, paste-marked 5, import 11, rename
  5, date-taken 4, type-actions 16, photos-video 18.
- **Full screen black in the Player (T1):** reproduced in the private
  GNOME Shell and with a 40-line Qt program: Qt 5.15 on Wayland shows
  no window with a QOpenGLWidget in full screen (black on a GPU, garbage
  with llvmpipe); a raster window or a native child OpenGL window is
  fine; deleting the QOpenGLWidget does not help, neither does a
  frameless window, the alpha format or showing the window again. On
  Wayland the Player now draws with OpenGL into a framebuffer of its own
  context on the surface's thread and reads the frame back
  (`ImageSurface`, Engine::OpenGL); the window stays a plain one. X11
  keeps the QOpenGLWidget. `gui-wayland-test.sh` goes into full screen
  and back in the Player (OpenGL and memory) and Photos (32 checks; the
  QOpenGLWidget fails it). The harness' first key was lost: the virtual
  devices are made when the session starts.
- **Photos:** the wheel over a video goes on (`PaneroWheelSteps`, shared
  with the canvas); the photo before stays while the next is read (400
  ms at most), no "Opening image…".
- **Player:** the strip has no mark circles (`PaneroStrip::setMarkable`).
- **The Cloud button (D-064, option a):** `PaneroCloudAction`
  (`app/JobMan/panerocloudbutton.*`), "panero cloud" before "panero jobs"
  on the toolbar (gui version and `LayoutVersion` 41). Hidden until a
  drive is set up; one drive: its icon, several: `folder-cloud`; the
  Activity button's ring with the cloud transfers' progress (a turning
  quarter, 40 ms steps only while the size is unknown and the button is
  visible), the places' badges (`PaneroActivityView::stateBadge`, now
  shared): tick, pause, "!"; not connected: the icon greyed, no badge
  (agent decision: drives connect when opened, a cross at every start
  looked like an error). The flyout is `PaneroActivityView` with
  `Scope::Cloud` ("Cloud Drives", Open for the drive, tabs only with two
  or more drives, Pause All and Undo hidden, Clear History of the cloud
  only); `PaneroActivity::cloudOverall()` sums the drives (one drive: its
  own words). The Activity button and flyout: files only (no cloud
  quarter or red dot). The window: All activity, Files, All cloud drives
  (two or more), each drive; Clear History clears the place shown; Open
  in a Window from a one-drive Cloud flyout selects that drive. Trace
  `ui: cloud button drives=N state=… running=N at X,Y`, the Activity
  trace has `scope=`. Pause/Resume for the cloud (named in the proposal)
  does not exist: rclone's uploads cannot be paused. Tests: new
  `gui-cloud-button-test.sh` (17: no drive, two drives, grey, tick, tabs,
  window, the Activity flyout without cloud; light and dark), cloud 18,
  jobs 26, activity looks 12. Found: the cloud tests left their test
  keyring daemons running (eight since 2026-12-18, each with its test
  HOME; stopped by PID); both tests now stop the one with their HOME.
- **Videos in the slideshow (TOOLS-SPEC §3.3):** `PaneroSlideshow` holds
  the show on a video (`setOnVideo`, `videoEnded`), to its end or for its
  first 10 s (`VideoLength`, "Slideshow Videos" in "Image Viewer"); the
  video plays when the show reaches it, Space pauses both, a video that
  cannot be played moves on after the interval. The bar's Videos menu
  (line icon `panero-video`) shows only when the show has videos.
  photos-video 24 (a 6 s video stays 6.0 s at 3 s per photo; first 10 s:
  10.0 s, measured on the log's clock).
- **Photos the default once (P1 = a):** `makeToolsDefaultOnce` with its
  own key "Photos Made Default", so dev.1/dev.2 users get Photos at their
  next start; a switch the user set stays. Unit test
  `photosOnceAlsoForThoseWhoHadTheTools`; settings 38.
- **Records:** D-064 (index; D-033's combined button and flyout
  superseded), PLAN, OPEN-QUESTIONS, AGENTS, ADVANCE-WORK (the toolbar
  layout note for `feature/p30-files`), ARCHITECTURE, USER-GUIDE,
  What's New, metainfo, `debian/changelog`, version `0.9.0-dev.1`.
- **Window tests: leftovers and a stale click.** The cloud, rename,
  dialog, fileops and cloud-freeze/-restart tests left the helpers of
  their `dbus-run-session` running (session and accessibility buses, the
  test keyring, GVfs; 8 keyrings and 13 buses since 2026-12-18, each with
  its test HOME, stopped by PID). They had used up the inotify limit (128),
  so `gui-followup-test` failed with "Cannot initialize inotify". New
  `dev/scripts/lib/stop-home.sh` (`stop_home_helpers HOME`) stops, by PID,
  only the helpers whose environment has the test's HOME; the seven tests
  call it at the end and the reruns leave nothing. `gui-followup-test`
  also clicked a spot that is the drive bar now (the right panel's current
  folder is at X+1106, Y+104); 6 passed.
- **Measured:** the whole window suite, 43 scripts: all pass, about 955
  checks (pdf 118, print 108, panel 75, quickview 64, popups 51, player 45
  (47 with OpenGL), settings 38, help 34, wayland 32, jobs 26,
  photos-video 24, crash 22, filemanager 21, tools 20, cloud 18,
  cloud-button 17, archive 17, fileops 17, type-actions 16, activity-looks
  12, import 11, …). `ctest` 37/37. Start to window (budget, 9 runs): 260
  and 273 ms against 262 and 260 ms for the installed 0.8.0~dev.2; RSS 164
  MB (163), PSS 90 MB (88); no plugin loads at start. Player on Wayland:
  started in 120 ms the first time, then 24–28 ms; on X11 with OpenGL 303
  ms in the test session.
- **Package:** `build-deb.sh` from `8d7db4086`: 36/36 autotests in the
  container, lintian without E or W (only the known I/O notes).
  `test-deb.sh` 119 passed, 0 failed (1 skipped: codec fixtures), upgrade
  from 0.8.0~dev.2. `dist/panero_0.9.0~dev.1-1_amd64.deb` (sha256
  `6a01f7e4…bb115`), local tag `v0.9.0-dev.1` (not pushed).
- **Owner page `p28-dev1`:** https://claude.ai/artifact/UnuMSYBQrwH8qXGbZna4sW
  (db doc `tests/p28-dev1`; 24 pictures and things to try: the Phase 28
  pictures, the Cloud button (K1–K4), full screen video (F1), the Player's
  strip (F2), slideshow videos (W2), X1–X5 to try with own files; Q1
  Import… in Photos' menu, N1 Phase 28 done). `owner-page-test.py` 15/0.

## 2026-12-21 — 0.9.0~dev.1 tested (D-065); the dev.1 fixes; Phase 29 integrated; test build 0.10.0~dev.1

The owner's answers on `p28-dev1` (db doc `tests/p28-dev1`): Phase 28
done (N1 = a), K1–K4, F1, F2, N1, W1, W2, T1, T2, E1–E3 accepted, X1–X3
and X5 work. Import (I1–I3, X4, Q1 = a "completely remove the import")
and Convert & Resize (C1, C2) rejected: both taken out. Four notes, all
fixed on `feature/p28-photo-work`, then Phase 29 merged on
`feature/p29-work`.

- **Removed** (`f7d2a5ba0`): `app/PhotoImport/` (the notice, the view,
  the scan, the run, the rules and their test), Photos' Convert mode,
  the program's `PaneroPhotoConvert`, the file menu's Convert & Resize,
  `ViewerStart::Convert`, the import and convert window tests. Kept:
  `PaneroConvert` (rules and test) and the saver's resize for Phase 30's
  Send by E-mail, the Save popup's folder variant.
- **Phone browsing** (`2ef91ad22`; "really slow or it is freezing
  Panero … Files is faster"): measured read-only on the owner's phone
  with the new `dev/scripts/phone-browse-bench.sh` (SKIPs without a
  phone; the staged Panero in a test HOME reaches the real gvfs through
  a link and a `gio` wrapper; no pictures, the photos are private). The
  Camera folder (2,158 entries): `gio list` 1.0–1.2 s, `ls -l` through
  the FUSE mount 2.6–3.6 s, Panero 3.3 s. Cause: Panero read the folder
  through FUSE (a readdir, then a stat per file), listed the next level
  ahead and read a folder just read again at once; a phone answers one
  request at a time, so each of these queued behind the others (and the
  Import notice's scan read all of DCIM on each visit). Now a gvfs
  folder is listed by `gio list` in one request on the worker
  (`PaneroGioListing`, unit test `panerogiolistingtest`; readdir + stat
  stays the fallback), nothing is listed ahead under gvfs and the
  immediate re-read is skipped there (the 30 s check stays). Measured:
  storage 68 ms, DCIM 68 ms, Camera 1265–1399 ms; no stall of the
  window (`PANERO_UI_TRACE` prints `ui: stall N ms` over 250 ms) in any
  step, in the 15 s after, or in Photos on the phone.
- **Marks** (`a86defcdf`; "the blue dot with the check … is not so clear
  to see (what is better, red, green or what?)"): agent decision, asked
  as Q1 on the next page: the tools' marks in the file manager's mark
  colour (red, D-047; `PaneroToolIcons::markColor()`, set from
  `PaneroTheme` in `main.cpp`), the strip's badge 24 px with a white
  ring and a shadow, the Mark button's circle in the same red.
- **The Rating button** ("the zoom icon on it … is wrong"): with the
  owner's labels under the icons (`Button Style=3`) every menu button of
  a tool header painted the zoom's magnifier and every accent button a
  pencil (`PaneroHeaderButton`). Each draws its own icon now (accent
  buttons tinted to their ink); zoom uses the line magnifier.
  `gui-rating-test.sh` takes the header with labels and checks that the
  Rating and Print icons differ.
- **Old-style windows** ("for example the batch rename"): the inventory
  (`gui-dialog-inventory.sh`, now also 32–41: Multi-Rename, Settings,
  What's New, Report a Problem, Export, Import, the first-start
  assistant, Keyboard Shortcuts, Configure Toolbars, Quick Settings)
  showed Krusader's and KDE's look in Multi-Rename, Settings,
  Synchronize Folders, Search, Locate, Manage User Actions, Mount
  Manager, Frequent Folders, What's New, Report a Problem and KDE's two
  dialogs. New `PaneroWindowStyle` (in `PaneroPopups`): one window
  style sheet from the pop-ups' design, given to every dialog window
  when it is first shown by an application event filter (`main.cpp`);
  pop-ups and the Activity window keep their own (`keepOwnStyle`).
  Sections are bold headings without frames, tabs are pills (the chosen
  one in the accent), fields, lists and buttons are rounded, buttons
  lose their icons, the default or accepting button is the accent verb,
  checked toggles get an accent outline. Combo and spin boxes draw grey
  chevrons from `resources.qrc` (Fusion's arrows were cut off by a
  rounded border, also in the pop-ups); greyed text is halfway between
  text and window colour (`PaneroPopupParts::dimmedText()`), readable in
  dark. Multi-Rename: Start is **Rename**, last (Undo Last Rename, Close,
  Rename), its pattern parts are chips. Mount Manager's "MountMan.Info"
  heading is "Selected device". Measured: the style takes 4–9 ms for a
  window, 70 ms for Settings (all its pages are polished again).
  `gui-settings-test.sh` clicks moved 10–14 px down; 38/0.
- `dev/scripts/lib/stop-home.sh` no longer prints "No such file" for a
  helper that ended while it was looked at.
- **Phase 29 integrated** on `feature/p29-work` (from
  `feature/p28-photo-work`): `feature/p28-photos` merged (Similar
  photos, Markup, Fill & Sign; 13 conflicts: the viewer without Convert,
  Fill & Sign's layer first and then the Hand in `PaneroPdfView`, the
  records), then `feature/p29-trim` (the Player's surface and libmpv
  files kept from this side, which has the Wayland drawing and the same
  turned-video fix; `openFiles` with Trim and the folder read on a
  worker; the type-actions test's Edit before the video). Integration
  fixes: Similar Photos leaves the folder's videos out and pauses a
  playing one.
- **Tests on the integrated build:** `ctest` 41/41. The whole window
  suite, 46 scripts, about 1,030 checks, all pass (pdf 118, print 108,
  panel 75, quickview 64, popups 51, player 47, settings 38, player-trim
  38, pdf-fill 36, help 34, wayland 32, look 31, photos-video 27, jobs 26,
  crash 22, filemanager 21, tools 20, cloud 18, archive 17, cloud-button
  17, fileops 17, type-actions 16, similar 5, markup 4, …; help's one
  failure in the first run was its version check reading CMakeLists.txt
  before the rebuild). Trim's pictures drawn in memory
  (`PANERO_TEST_PLAYER_RENDER=memory`, 38). Start to window (budget, 9
  runs): 258 ms against 260 ms for the installed 0.9.0~dev.1; RSS 165 MB
  (165), PSS 91 MB (89); no plugin loads at start.
- **Package:** `build-deb.sh` from `548186d3a`: 40/40 autotests in the
  container, lintian without E or W. `test-deb.sh` 119 passed, 0 failed
  (1 skipped: codec fixtures), upgrade from 0.9.0~dev.1.
  `dist/panero_0.10.0~dev.1-1_amd64.deb` (sha256 `a63975e6…f1e2c`), local
  tag `v0.10.0-dev.1` (not pushed).
- **Owner page `p29-dev1`:** https://claude.ai/artifact/LJMo11fTPoaymzJZzyLnjL
  (db doc `tests/p29-dev1`; 26 pictures and things to try: the dev.1
  fixes D1–D6 (D1 with the strip's badge in red, blue and green), the
  Phase 29 pictures S1–S3, K1–K2, F1–F6, M1–M3, X1–X6 to try (the phone
  again, the new features on copies of own files); Q1 the colour of marks,
  Q2–Q4 the advance page's questions, N1 Phase 29 done). No picture of
  the owner's files. `owner-page-test.py` 15/0.

## 2026-12-22 — 0.10.0~dev.1 tested (D-066); the fixes; PDF tabs; drop-down lists

The owner's answers on `p29-dev1` (db doc `tests/p29-dev1`): Phase 29
done (N1 = a); every picture marked was accepted (D3, D5 not marked),
X1–X6 work; Q1–Q4 = a. Two notes (the PDF icon, tabs in Panero PDF),
and one during the round (drop-down lists in Settings). All on
`feature/p29-work`.

- **Q2, Q3:** Fill & Sign is an accent button with its name beside
  Pages (its label "Fill && Sign" as icon text: QToolButton reads `&` as
  a mnemonic). With two named buttons the header no longer fitted
  1100 px (Print and Properties went into the toolbar's » menu): the PDF
  window is 1160 px wide by default and the search field 180 px; the
  trace says `overflow=0`. Cancel beside the main button in Fill & Sign,
  Print's crop step (Cancel, Done) and the file chooser (Cancel, Open);
  TOOLS-SPEC §1.1.
- **The PDF icon:** Papirus (Panero's file icons, D-024) draws PDF files
  with Adobe Acrobat's mark. `fetch-papirus-icons.sh` writes Panero's own
  `application-pdf.svg` at every size: Papirus's `text-x-generic` page in
  PDF red (#c03630, the corner #f36961) with white lines; the gzip, xz
  and lzip PDF links follow it; the theme's SOURCE says so.
  `build/papirus-blue` made again.
- **Tabs** (`app/ToolKit/panerotabbedwindow.*`, D-066): a top-level
  window with a tab row and a stack of documents; Panero PDF's
  `PaneroPdfWindow` (a QMainWindow) is embedded as a document
  (`Qt::Widget`), so its header, modes, status line and shortcuts stay
  as they were (a hidden tab's shortcuts are inactive). The plugin
  registers the kind (how a window is made and shown with the tool's
  taskbar identity) and opens files into the window used last, into its
  blank tab if it shows one; `isBlank()` and `path()` (the file being
  opened too) keep two quick opens apart. A tab dragged more than the
  row's height off the row starts a QDrag (a picture of the document);
  let go over another window of the kind it moves there (where it was
  let go), over its own window's pages or outside every window it
  becomes a window (at the pointer on X11). The emptied window closes
  after the drag, not inside the drop. Esc closes the window; closing
  asks with Panero's pop-up from two tabs on, then each document closes
  in turn (its own questions first). Undo's "the file is back" reaches
  embedded documents through the window. KDE's accelerator manager had
  put `&` into the tab texts: `setNoAccel`. New
  `gui-pdf-tabs-test.sh` (27, light and dark): tabs from outside, the
  same file again, Ctrl+Tab, dragging out and back, the tab menu,
  Ctrl+W, middle click, the question with Cancel and Close All.
- **Drop-down lists:** since D-065's window style, a combo box's list
  was drawn by Qt's menu delegate under the style sheet: a list over the
  field, about 70 px high, the current row an empty box and the rows cut
  off, in Settings, every styled window and the pop-ups' combo boxes
  (Compress, the Save popup). Now `combobox-popup: 0` (the list under the
  field), a `QStyledItemDelegate` on each combo box
  (`PaneroPopupParts::styleComboLists`, from `styleField`, from
  `PaneroWindowStyle::apply` and for combo boxes polished later in a
  styled window; font combo boxes keep theirs) and the rows' look in the
  sheet (26 px, rounded selection). `PANERO_UI_TRACE` prints `ui: combo
  list rows= row= height= below=`; `gui-settings-test.sh` (Appearance)
  and `gui-popups-test.sh` (Compress' kind) check whole rows under the
  field. The window style's event filter now looks only at dialogs'
  Show events.
- Removed the stray `--help/` folder in the checkout (three fixture
  PDFs from a mistyped command on 2026-12-18, untracked).
- **Tests:** pdf 118, pdf-fill 36, print 108, settings 39, popups 52,
  pdf-tabs 27 (and 27 in dark).

## 2026-12-22 — Phase 30 integrated; test build 0.11.0~dev.1

- **Branch:** `feature/p30-work` from `feature/p29-work` (`af38a6d3a`),
  `feature/p30-files` merged (`02466ddb3`). rerere had the rehearsal's
  resolutions for the root CMake file and the context menu; by hand:
  `app/CMakeLists.txt` (Phase 30's sources without
  `panerophotoconvert.cpp`), `app/Panel/CMakeLists.txt` (no
  `PhotoImport`), the PDF plugin (the tabs kept; the "pages" position of
  Extract Pages… opens the file in a tab in Pages), `panerotypeactions`
  (Edit for one photo kept, no Convert, Send by E-mail for photos,
  PDFs and videos, the Archive row), `map.txt` (both lists),
  `paneroui.rc` 43 (41 and 42 on the two sides; the toolbar layout stays
  41), the type-actions test (both fixtures; the integration fix
  `6880a4a45` applied by hand with the Edit part), and the records
  (Phase 30's LOG entries placed by date). D-065 checked: no Import or
  Convert files, menu entries or test parts came back.
- **Integration fixes** (`a48f5cdc6`):
  - The first-start assistant's step 5 (Open with Panero, built in
    advance before D-063/D-064) said each switch is off until turned on,
    and a box left off was turned on 2 s after the window by the first
    start's defaults (`makeToolsDefaultOnce`). Now the tools' boxes are on
    at the first start (`PaneroDefaultPrograms::madeDefaultAtFirstStart`),
    a confirmed step records each answer (`keep`), so a box left off
    stays off; Skip gives the first start's defaults; folders stay off.
    Agent decision within D-063/D-064; TOOLS-SPEC §7 says so.
    `gui-first-start-test.sh` 34 (the boxes, Skip, a run with PDF off).
  - `gui-cloud-button-test.sh` clicked the sidebar's Cloud section at a
    fixed place; Recent moved it: the drive's row now comes from the
    `ui: cloud rows` trace (17).
  - `gui-pdf-tabs-test.sh dark` has its own HOME and pictures
    (`build/pdf-tabs-dark-shots`): it deleted the light ones.
  - `gui-type-actions-test.sh` raises the main window above the Player
    (Trim) before the archive's pictures (no window manager in Xvfb).
  - `owner-page-test.py` removes its downloads folder at exit; the
    leftover `/tmp/owner-page-test-*` and `/tmp/panero-activation.*`
    folders of earlier test runs were removed.
  - The package build failed on `panerofilefactstest` (`4a627c404`): the
    build container has KFileMetaData but not its extractor plugins
    (`libkf5filemetadata-bin`, a Recommends), so the reads gave nothing;
    the two read checks now skip without an extractor
    (`PaneroFileFacts::canRead`). Without that package the metadata
    columns are offered but stay empty (known; the package recommends it).
- **Tests on the integrated build:** `ctest` 47/47. The whole window
  suite, 56 scripts (55 and the tabs in dark), 1,357 checks, all pass
  after the fixes (pdf 118, print 108, panel 75, quickview 64, popups 52,
  portal 48, player 47, search 43, duplicates 39, settings 39,
  player-trim 38, space 36, pdf-fill 36, first-start 34, help 34, look
  31, wayland 32, pdf-tabs 27 and 27, photos-video 27, jobs 26, send-mail
  22, crash 22, filemanager 21, type-actions 21, tools 20, cloud 18,
  metadata-columns 17, archive 17, cloud-button 17, fileops 17, recent
  15, share-link 13, …). Start to window (`budget.sh`, 9 runs): 266 ms
  against 267 ms for the installed 0.10.0~dev.1; RSS 167 MB (165), PSS
  81 MB (78); no plugin loads at start.
- **Version** 0.11.0-dev.1 (`2687ca272`): What's New, changelog,
  metainfo.
- **Package:** `build-deb.sh` from `4a627c404`: 46/46 autotests in the
  container, lintian without E or W. `test-deb.sh` 122 passed, 0 failed
  (1 skipped: codec fixtures), upgrade from 0.10.0~dev.1;
  `gui-qt5ct-test.sh` 3. `dist/panero_0.11.0~dev.1-1_amd64.deb` (sha256
  `68cf1b1e…ad9ca6`), local tag `v0.11.0-dev.1` (not pushed).
- **Owner page** `p30-dev1`: https://claude.ai/artifact/TZYnbUmXgNPF1XV4n1bkbn
  (db doc `tests/p30-dev1`; `build/owner-pages/p30-dev1.html`): 36
  pictures (the PDF tabs, Fill & Sign, Cancel, the PDF icon in a panel,
  the drop-down lists, Multi-Rename and Synchronize Folders again, and
  p30-advance's 24 Phase 30 pictures from this build), X1–X10, Q1–Q8 of
  p30-advance, Q9 (tabs at the top or under the header, for Panero Text
  too), N1.

## 2026-12-22 — The phone freeze (owner's report, inspected; not fixed yet)

The owner, on the installed 0.10.0~dev.1 (`/usr/bin/panero` from
2026-12-21; not 0.9.0), with the phone (vivo, MTP) connected: Panero
froze while preparing to copy photos from the phone, "as I navigated in
the second tab to where I want to copy the files"; meanwhile Photos
could not be opened from Files either. Inspected on the frozen process
(PID 3738, started 09:39) from `/proc` only (ptrace is not allowed for
another process without sudo, so no backtrace):

- **The GUI thread** was in `futex_do_wait`, its voluntary context
  switches unchanged for minutes: it waited for another thread.
- **One `KIO::WorkerThread`** (started 09:40:21, when the phone's
  folder was opened) was in `request_wait_answer`, i.e. inside a call on
  the FUSE file system (`gvfsd-fuse`), and its context switches grew by
  about 2.5 a second: it was going slowly through a folder, one FUSE
  request at a time. Panero had
  `/run/user/1000/gvfs/mtp:host=vivo_…/Internal shared storage/DCIM/Camera`
  open as a directory (2,158 files): a `file:/` listing of the Camera
  folder through FUSE, where each entry's `lstat` costs about 0.4 s
  (`gio list` gives the whole folder in 1.3 s, D-065).
- `gvfsd-mtp` itself was idle between requests; nothing was hung, only
  slow.

**Why the window froze** (KIO 5.115.0 sources, `slave.cpp`,
`workerthread.cpp`, `scheduler.cpp`): KIO runs `file:/` jobs in a
thread by default ("Threads are enabled by default, set
KIO_ENABLE_WORKER_THREADS=0 to disable them"). Cancelling a job
(`SchedulerPrivate::cancelJob` → `Slave::kill`) aborts the worker and
then deletes the `Slave` at once (`deref()` → `delete this`); the
`WorkerThread` is its child, and `~WorkerThread()` calls `wait()`. The
worker only notices the abort after its current command, so the GUI
thread waits until the whole listing of the Camera folder has gone
through FUSE: minutes. Krusader before KF 5.9x used worker processes,
where a kill is a signal and never waits.

**Who listed the phone through KIO:** the panel lists phone folders with
`gio list` since 0.10.0 (D-065), but the sidebar's folder tree
(`KrFileTreeView`, a `KDirModel`/`KDirLister`) follows the current
folder and lists it through KIO's `file:/` worker on the FUSE path; for
slow paths it only turns off watching and the `hasChildren` reads. When
the other tab went elsewhere, the tree opened its new root, which
stopped the Camera listing: the cancel above. Any other `file:/` KIO job
on the phone (a copy with F5, Properties, sizes) is cancelled the same
way and freezes the same way; copies through FUSE are also slow.

**Photos from Files while frozen:** `panero --image-viewer` finds the
running Panero on D-Bus and calls it with a blocking `QDBusInterface::call`
(default timeout 25 s), and on failure tries a second method (another
25 s) before opening the photo itself; the tools' and the folders'
hand-overs wait 25 s the same way. With the GUI thread blocked, nothing
appears for about 50 s.

The fix items are in `dev/PLAN.md` (Phase 30, "Found by the owner
2026-12-22"). The owner was told how to end the frozen Panero.

## 2026-12-22 — 0.11.0~dev.1 tested (D-067); the fixes; the phone freeze fixed; Phase 31 Panero Text; test build 0.12.0~dev.1

- **The owner's answers** (db doc `tests/p30-dev1`): every picture
  accepted except A1; X6 and X9 did not work; Q1–Q9 (a), N1 (b), and in
  messages: Phase 31 in this round, "the last from the list", fixes
  after it, Qt 6 later, and a short list of what stays open (written at
  the top of `dev/IMPROVEMENTS.md`). Decisions: D-067.
- **The phone freeze** (`fcadd4812`, the inspection is the entry
  before): `KIO_ENABLE_WORKER_THREADS=0` in `main.cpp` (unless set), the
  folder tree stops at a gvfs top folder and never lists `virt:` or
  `krarc:`, the hand-overs to the running Panero (Photos, the tools,
  folders) probe for 3 s and then open in a process of their own; the
  disk-usage tip took the screen from `QDesktopWidget` and now from
  `QScreen`. The window tests set `GIO_USE_VOLUME_MONITOR=unix` and
  `GVFS_DISABLE_FUSE=1`, so a test's private bus never mounts the
  owner's phone. `gui-slow-folder-test.sh` 11 (a slow folder: the tree
  stays, a cancel does not wait, Photos from Files opens in 3 s while
  the window is busy). Copies through GIO not built (D-067, measured).
- **Send by E-mail** (`031efc9f6`): `PaneroSendMailCommand` builds the
  mail program's own command from its desktop entry (Thunderbird
  `-compose`, Evolution and KMail `mailto:` with `attach=`, a Flatpak
  through the document portal); Panero watches its first 8 s and on an
  error or a crash shows a pop-up with the other mail programs and "Use
  it from now on". `panerosendmailcommandtest` (new), `gui-send-mail-test.sh`
  31 (a fake mail program that fails, the pop-up, the next one).
- **The portal** (`fb78233f2`): the switch asks "Restart the Portal Now"
  or "At the Next Sign-In"; the restart goes through systemd's D-Bus
  (`RestartUnit` of the user's `xdg-desktop-portal.service`);
  `panero.portal` has an empty `UseIn=` (the portal only uses Panero
  through `portals.conf`). `gui-portal-test.sh` 54 with a fake systemd
  manager on the private bus; `test-deb.sh` checks the file.
- **The other answers** (`35eaaf564`): Extract Here into a folder named
  like the archive (A1), the Name column wider than the panel
  (`KrInterDetailedView`, every panel), Set Up Later gives Two panels
  (Q6), the chooser's places are the sidebar's pins (Q8,
  `PaneroPinnedFolders` in the kit); `PaneroMarkdown` and
  `PaneroMarkdownView` moved from Quick View to the kit for Panero Text.
  `gui-search-test.sh` 44, `gui-type-actions-test.sh` 24,
  `gui-first-start-test.sh` 34.
- **Phase 31, Panero Text** (`b3f0f0349`): `app/TextTool/` (the
  `panero_text` plugin: `PaneroTextTool`, `PaneroTextDocument`, Kate's
  editor component in the kit's tabbed window), `ListPanelFunc::openText`
  (F3, F4, Shift+F4 on a new file, Quick View's Open in Text at the
  shown line), the Text section of the type actions, the menu entry with
  33 text types, "Text Made Default". Built without sudo: KTextEditor's
  `-dev` headers unpacked into the build SDK (`dev/ENVIRONMENT.md`);
  `debian/control` has `libkf5texteditor-dev`. Found and fixed while
  testing: the header had two search buttons (one Find and Replace now),
  Preview showed on non-Markdown files (only Markdown now), the line
  count had one extra line, the mini map was on (off until turned on;
  View's choices are kept for every file and window, `[Text]` in
  `panerorc`), the status buttons had Qt's arrows ("UTF-8 ⌄", "LF ⌄").
  `gui-text-test.sh` 50 in light and dark (open, F3/F4, a 52 MB log in
  about 250 ms read only, the preview, save with the Trash copy and Undo,
  recovery after a crash, a link, the administrator's file, settings
  kept); `gui-cloud-freeze-test.sh` opens a text file on the stopped
  drive with F3. `panerotoolstest` uses its own plugin folder (`4b990f9d6`):
  the build's folder now has Panero Text.
- **The last check before the build** (owner: "do another check … fix
  it"): a review of the round's diff and the whole suite found
  - the settings test (4) and the tools test (2) still assumed Panero
    Text was not installed: the settings test now keeps a web page type
    as "the user's other default" and checks Panero Text's switch (on at
    the first start, off gives the Text Editor back), 43; the tools test
    asks for a tool Panero does not know (the "not installed" case is in
    `panerotoolstest`), 21;
  - `gui-wayland-test.sh` failed 2 of 3 runs: SIGTERM with a video in
    Quick View crashed after the save ("corrupted double-linked list"):
    open windows are never deleted at a quit and libmpv's threads kept
    drawing; `PaneroMpv::end()` on `aboutToQuit` (the surfaces free
    their render contexts on `ending()`); and a core dump of another run
    showed Panero PDF crashing at its start in `getenv` (dconf's thread,
    started by reading GNOME's pointer theme with GSettings, against the
    `setenv` calls after it): the pointer theme is read in a child
    process. Afterwards 3 + 8 runs (the last 8 with glibc's malloc
    checks) without a crash;
  - F4 and Shift+F4 ignored an editor program set in Settings › General
    › Editor: it keeps them now (`ListPanelFunc::builtInEditorChosen`,
    the setting's hint names Panero Text, `gui-text-test.sh` checks it);
  - Extract Here left an empty folder after a failed extraction: removed.
- **Tests:** `ctest` 48/48. The whole window suite, 56 scripts (and the
  PDF tabs and Panero Text in dark), 1,492 checks, all pass after the
  fixes above (pdf 118, print 108, panel 75, quickview 64, portal 54,
  popups 52, text 52 and 52, player 47, search 44, settings 43,
  duplicates 39, player-trim 38, space 36, pdf-fill 36, first-start 34,
  help 34, wayland 32, look 31, send-mail 31, pdf-tabs 27 and 27,
  photos-video 27, jobs 26, type-actions 26, crash 22, tools 21,
  filemanager 21, cloud 18, …, slow-folder 11). Start to window
  (`budget.sh`, 9 runs): 284 ms, the same as the installed
  0.11.0~dev.1 measured right after it (284 ms; the machine was busier
  than for the 266 ms of 0.11.0~dev.1's entry); RSS 166 MB (165), PSS
  80 MB (80); no plugin loads at start.
- **Version** 0.12.0-dev.1: What's New, changelog, metainfo.
- **Merged into `main`** (`e76978d47`, D-068: the owner, "also merge into
  the main"), the records commit after it; nothing pushed.
- **Package:** `build-deb.sh --ref main`: 47/47 autotests in the
  container, lintian without E or W. `test-deb.sh` 122 passed, 0 failed
  (1 skipped: codec fixtures), upgrade from 0.11.0~dev.1.
  `dist/panero_0.12.0~dev.1-1_amd64.deb` (sha256 `c3ff4395…4cbdc942`),
  local tag `v0.12.0-dev.1` on the merge commit (not pushed).
- **Owner page** `p31-dev1`: https://claude.ai/artifact/W8KoxrVhqnVtbVYdv32wfu (db doc `tests/p31-dev1`;
  `build/owner-pages/p31-dev1.html`): the dev.1 notes (A1, E1–E2, P1–P2,
  F1–F2), Panero Text T1–T13, X1–X7 to try (with the short Firefox test
  the owner asked for), Q1–Q3, N1.

## 2026-12-22 (night) — Fix round 0.12.0~dev.2 (D-069), `feature/fixes-0.12-dev2`

The owner's answers to `p31-dev1` (N1 b) and two messages in the chat:
Panero Text in place of Krusader's editor; the Open and Save dialog like
Panero itself, in every situation, even without Files.

- **Name column** (F1), **a photo from another program in a new left
  tab**: `e62c05a23`.
- **X4, windows on Wayland** (`b9055d2c2`): `PaneroWindowFront`; every
  "comes to the front" goes through it (an activation token on Wayland).
- **One viewer and editor** (`c62773600`): `PaneroFileOpener`,
  `PaneroBytesView`, `PaneroTextRemote`; `app/KViewer/`, the Lister and
  the per-panel sidebar removed.
- **The dialog** (`581d64604`, `cc5d2a364`, `cfd5a949e`): the sidebar's
  sections with the folder tree and the cloud drives, the panels' path
  bar, columns and sort arrow, the other program's choices; above the
  program's window on Wayland (KWayland, optional). Checked in private
  Wayland sessions with real programs: Flatpak Firefox (open and save),
  Flatpak Sublime Text, GTK 4's file dialog and Document Viewer (with
  `GTK_USE_PORTAL=1`) show it. VS Code (its Electron wants portal
  version 4, Zorin has 3), LibreOffice, Image Viewer and Text Editor draw
  their own and keep it.
- **Without Files** (`gui-without-files-test.sh`): Files hidden from a
  whole session; folders, "Show in folder", Properties, the Trash, the
  computer, the network and the portal's "open folder" all reach Panero.
- **VS Code's frozen Save** was not Panero: GTK's dialog plays a sound,
  and the sound server hung in the kernel on the laptop's sound chip.
  Nothing on the owner's computer was changed.
- **Found while testing, fixed:**
  - after changing the view (Details, Thumbnails) the keyboard went
    nowhere: from this round's removal of the old sidebar (a layout shows
    a new view later than the splitter did). Found by the panel, print
    and cloud tests;
  - a second Panero took a connected cloud drive away from the first,
    perhaps with files on their way (an old fault): it now uses the first
    one's connection (`PaneroCloud::isConnectedElsewhere`,
    `gui-cloud-restart-test.sh`);
  - "Show in folder" while Panero was closing reached nobody: the D-Bus
    names are given back as soon as it quits;
  - Krusader's Disk Usage window, not opened anywhere any more, removed.
- **Side effect of the tests, for the owner to know:** private GNOME
  sessions ended and restarted the desktop's icons program (the icons
  went for a moment) until `lib/gnome-session.sh` turned that extension
  off in them (`9e1c048b8`).
- **Tests:** `dev/scripts/window-suite.sh` runs all window tests, eight
  at a time: 68 runs of 62 scripts, 1,682 checks in 9 minutes (before, one
  after another, about an hour). All pass on `cfd5a949e`; one test
  (`imageviewer-panel`) needed its second run, it waits for the copy
  question now instead of a fixed time. The suite's first runs also found
  two tests that shared a home and mounted test drives that made the
  drive row of other tests' windows two lines high: separate homes, and
  the tests with a drive one after another. `ctest` 48/48. Start to window
  264 ms (`budget.sh`, 5 runs), RSS 166 MB, PSS 77 MB.
- **Version** 0.12.0-dev.2: What's New, changelog, metainfo; new build
  dependency `libkf5wayland-dev`.
- **Package** `dist/panero_0.12.0~dev.2-1_amd64.deb` (local, tag
  `v0.12.0-dev.2` on `808391168`, not pushed), sha256
  `94ec9111174e5786fb899fbba1573d6142e2de3165af4d48c9f790e11fc83c7e`.
  Container autotests 47/47, lintian without errors or warnings.
  `test-deb.sh` (install, beside Krusader, upgrade from 0.12.0~dev.1,
  remove): 121 passed, 1 failed, 1 skipped. The failure was the test's own
  list of expected files, which did not know the new D-Bus file of the
  dialogs' cloud service; with the list extended and a check that this
  service starts Panero minimised, the install part passes (95 passed,
  1 skipped). The other parts were not run again.
- **Owner page** `p31-dev2`: https://claude.ai/artifact/AAGeutnebPbsSXggtwAHcf
  (db doc `tests/p31-dev2`; `build/owner-pages/p31-dev2.html`): D1–D5,
  V1–V2, F1–F2, X1–X5, Q1, N1.

## 2026-12-23 — The full review comes before the owner's test

The owner has no time to test 0.12.0~dev.2 now and wants the full review
first, by another agent, findings only, on `feature/fixes-0.12-dev2`. Its
prompt in `dev/PLAN.md` is rewritten for that (before: review and fix on
`main`). The owner chooses from the findings afterwards; the chosen ones
go into 0.12.0~dev.3 with other small fixes. Page `p31-dev2` stays open.

## 2026-12-23 — The full review of 0.12.0~dev.2 (findings only)

Ten areas, one reviewer each, at most three at a time; each finding was
checked a second time by the main session. No program code, test or
packaging was changed.

- **Result:** `dev/REVIEW-2026-12-0.12-dev2.md`, 182 findings: 15 P0,
  45 P1, 77 P2, 45 P3. Not ready for a public release before the P0 and
  most of the P1 are fixed; 13 of the 15 P0 and 34 of the 45 P1 are small
  work. Common cause: the tests use whole files, fast folders and nothing
  else happening.
- **Tests run:** `ctest` 48/48 in a normal build, 47/48 with the address
  and undefined-behaviour sanitizers (`panerojobstest` has a
  use-after-free in the test itself). Window tests on the sanitizer build:
  44 runs, 1,070 checks by the main session, more by the reviewers;
  `gui-imageviewer-window-test.sh` fails (finding 5-10), other failures
  came from the copied test folders. The crashes found need cases the
  tests do not have.
- **Side effects, for the owner to know:** two test runs (15:18) brought a
  real administrator password question onto the owner's screen, because
  the window tests are not cut off from the system bus (9-12). It was not
  answered and nothing was changed. After that the tests ran without the
  system bus; one of them asked it once for the list of drives, reading
  only. A process of the test round of 22 December (`panero --tool pdf`
  on a file of `build/dev-cloud`) still runs; it was left alone.
- **Not tested:** real cloud accounts, phones, a NAS, a printer, FAT and
  network drives, a real logout, KDE, the AppImage, a new package. The
  section Coverage has the list per area.
- **Next:** the owner decides what goes into 0.12.0~dev.3; the prompt is
  in `dev/PLAN.md`, Priorities.

## 2026-12-23 (evening) — The review checked, the owner's decision page

- **Checked:** the code behind all 15 P0 findings and 17 others was read
  again by the session that wrote most of it; all are real. Nothing was run
  again here; the rest stands on the review's own second check.
- **Rated differently from the review:** up: Del in Find and F8 in the lists
  (8-1, 10-8, as important as the P0), wrong sizes after copying (1-9),
  questions behind their window (8-19), the dialog's faults (4-3, 4-5, 4-6,
  4-10), drives that cannot be opened (8-15). Left out: 2-16, 2-17, 3-21,
  3-23. The "take now" findings are split into two builds.
- **Page `review-012`:** https://claude.ai/artifact/7nX1YnDCBpkATLMFBBs8Yd. The template has short
  rows for long lists of decisions now (`"row": true`), and a page may have
  only questions (`owner-page-test.py` covers both kinds).
- A process left over from the cloud freeze test of 22 December (9-5) was
  ended.
- No program code was changed.

## 2026-12-23 (night) — 0.12.0~dev.3, part 1: the tests, crashes, keys, the Open and Save dialog

The owner's answers to `review-012` and `p31-dev2` are recorded (D-070).
Then part 1, on `feature/fixes-0.12-dev2`, one commit per topic. For each
finding the cause was checked again in the code; its test was run on the
dev.2 build first and failed there.

- **The tests themselves** (9-12, 9-13, 9-1, 9-2, 9-5):
  `lib/test-env.sh` cuts every window test off from this computer and
  stops and unmounts what the test started. The suite refuses a wrong word
  and has exit codes for "nothing run" and "only at the second try". New:
  `suite-self-test.sh`. The stricter tests found four things at once:
  Panero Player froze (below); `gui-dnd-flatpak` and `gui-raise` had only
  worked with the real system bus (they have an empty one of their own
  now); the freeze test had never opened Panero Text, because `xdotool`
  left Ctrl pressed after closing the Player.
- **Crashes** (7-1, 5-1, 8-2, 8-3, 8-7, 2-10): damaged files in Quick View
  and when turning a photo; a folder that changes while it is read, while
  a menu is open or a name is typed; Cancel while a drive connects.
- **Not in the review, found on the way:** closing Panero Player while its
  file is on a drive that does not answer froze every window (mpv is ended
  on its own thread now). `KrServices::quote()` put names with an
  apostrophe between double quotes, so backticks in such a name would have
  run as a command.
- **Keys and menus** (8-1, 10-8, 8-5, 8-4, 8-13): Del in Find's field and
  F8, F5, Del in Duplicates and What Takes Space no longer reach the files
  of the panel behind; `PaneroToolList`, `FileSystem::Hold`.
- **8-19:** a question belongs to the window that asks it.
- **The Open and Save dialog** (4-3, 4-5, 4-6, 4-10): several folders are
  returned; names and other programs' texts are plain text in every pop-up
  (`PaneroPopup` takes plain text, a `PaneroMessage` with tags starts with
  one); a program proposes a name, never a path, also not as `file:%2F…`;
  Alt and the underlined letter work. **New, the owner's notes on dev.2:**
  Details or Thumbnails (Alt+Shift+D, Alt+Shift+T, Ctrl and the wheel, a
  Sort menu) and Quick View beside the files (Ctrl+Q), kept for the next
  dialog, also in the tools' own Open… (`PaneroFolderTiles`,
  `PaneroChooserPreview`).
- **Test results, all on the new code:**
  - `ctest` 49 of 49 (`panerocloudsecuritytest` is skipped there; run with
    its private keyring, `cloud-security-test.sh`: 16 of 16).
    `suite-self-test.sh` 21 of 21.
  - The whole window suite three times; the last run, after the changes
    below: **71 of 71 tests at the first try, 1,778 checks, nothing left
    running.** The first two ended with "only when run again" (exit 3), so
    each of those tests was looked into:
    - `dnd-flatpak`: dragged a fixed row, which is a line lower while another
      test has a cloud drive mounted. Fixed; 3 of 3 beside a cloud test.
    - `imageviewer-panel`: without a free file watcher a panel looks only
      every half second, and the test pressed Undo sooner (failed 6 of 6,
      passes 6 of 6 now). Panero itself is right here; see also 1-9.
    - `imageviewer-window`: finding 5-10, a real fault on X11 with GNOME Shell
      (Photos closed maximized does not always open maximized). It is in
      dev.4 (C5) and not fixed: **this test fails by chance until then.**
    - `rename`: failed once, then passed in every later run (old test 31 of
      31). **Cause not found.** The test waits for its dialog now and says
      what it saw.
    - `without-files`: passed, but lost its cleanup and left a private GNOME
      session (37 programs) after every run. Fixed; the suite fails a test
      that leaves a program running now.
  - Address and undefined-behaviour sanitizers: the unit tests of the changed
    parts and `chooser`, `meanwhile`, `space`, `duplicates`, `search`: no
    report.
- **Seen, not fixed:** `panero --tool pdf` started on a drive that does not
  answer waits until the drive answers.
- **Not pushed** (1-1, 1-10, 1-12 and 2-11 are open): the work is only on this
  computer. No package was built.
- **Next:** part 2; the prompt is in `dev/PLAN.md`, Priorities.

## 2026-12-24 — 0.12.0~dev.3, parts 2 to 6 (all fixes, D-071)

One entry for the work on all parts; what was decided on the way is in D-072.

- **Panero Text** (3-1, 3-3, 3-4, 7-4, 7-16 of part 2; the other findings of
  this tool were taken along: 3-13 with 7-13, 3-15, 7-7, 7-12, 7-14): new
  `PaneroTextWriter`, `PaneroSafeWriter::create()`, the watched file, Save a
  Copy…, a Markdown preview made on a worker. New tests: `panerotextwritertest`,
  `gui-text-save-test.sh` (`bytes`, `full`, `outside`, `crash`; the shim
  `fulldisk.c`) and `gui-text-large-test.sh`; the server part of
  `gui-view-edit-test.sh` has a crash now. On the old code `bytes` fails 7 of 16,
  `full` 8 of 14, `outside` 10 of 13, `large` 6 of 8. Markdown with 12 photos:
  the longest answer while typing went from 509 ms to 2 ms, with 450 KB of text
  from 2,551 ms to 94 ms.
- **Archives** (1-1 to 1-4, 1-10, 1-11, 1-12, 1-14; 1-16 except rar, arj and
  ace): `KrArcHandler` packs from a given folder and unpacks into a folder of its
  own, `AbstractJobThread::moveIntoPlace()`, names after `--` or `./`, the
  password through the input; the krarc worker the same. Found on the way: KIO
  asks for a moved folder without saying that it is one (merged now), the
  progress window could open above a question, the worker gave up after 30
  seconds. New tests: `gui-archive-test.sh` (`compress`, `extract`, `side`) with
  `lib/files-window-test.sh`, `panerokrarctest`, more in `paneropacktest`. On the
  old code `compress` fails 4 of 6, `extract` 4 of 9, `side` 4 of 5,
  `panerokrarctest` 5 of 8.
- **Copy and undo** (1-5 to 1-8, 1-15 and the Trash message, Q3): the journal
  knows which Panero an operation belongs to and leaves edited files alone;
  `PaneroNewFolder` makes a typed folder before the copy; `PaneroUndo` keeps
  steps with numbers and asks itself; `PaneroRenameBatch` is one step;
  `JobMan::waitForJobs()` stops all operations; `PaneroMainNotice` is the one
  message over the panels. New test: `gui-undo-test.sh` (`newfolder` 8, `undo` 15,
  `stop` 7 checks), more in `paneroopjournaltest`. On the old code `newfolder`
  fails 6 of 8, `undo` 8 of 14, `stop` 6 of 7. Also green: `jobs`, `fileops`,
  `popups`, `rename`, `crash`, `share-link`. Five checks of `popups` failed twice on
  the way and passed when it ran alone: this computer has only 128 file watchers
  for all programs, and a panel without one does not see what other programs do.
- **Synchronize Folders** (1-23, 1-24): `SynchronizeRun` replaces the loop in
  `Synchronizer`; the window says Trash or permanently and lists what was not
  done. New test `gui-synchronize-test.sh` (`errors` 10, `delete` 7 checks); the
  old code fails 7 and 5 of them.
- **Cloud drives** (2-1 to 2-9, 2-11, 2-12, 2-14, 2-19, the question before Copy
  Share Link, Q4): new `PaneroBisync`, `PaneroUploads`, `PaneroOfflineProblem`,
  `PaneroCloudWait`; `PaneroOffline` rewritten around the first. New tests:
  `panerocloudofflinetest` (17 cases with the real rclone and a server of its
  own), `gui-cloud-drives-test.sh` (`gone` 6, `quit` 8, `signout` 6, `solve` 7
  checks), `gui-share-link-test.sh plain`; `panerocloudtest` has 69 cases now and
  `panerocloudsecuritytest` 16. The old code loses a moved folder in `gone`, ends
  without a word in `quit` and fails the encoded link in `plain`; for kept folders
  the review's own runs show it (`build/review-0.12/work-02/repro*.log`). Found on
  the way: rclone calls lost lists "retryable", and they never come back without a
  repair; with a very long home folder rclone's socket path was too long and no
  drive could be connected; `cancelWhileRcloneIsAsked` depended on how fast rclone
  answers.
- **The desktop** (4-1, 4-2, 4-9, 1-9 and One Panero, D-070 Q1): new
  `PaneroDocumentPortal` (drags, the clipboard, attachments) and `PaneroInstance`;
  `DefaultFileSystem::hasAutoUpdate()` is only true with a real file watcher.
  `paneroportaldragtest` has a stand-in portal now and fails with 17 files on the
  old way; new `gui-one-panero-test.sh` (`folders` 13, `windows` 7 checks; the old
  code fails 11 and 4) and `gui-sizes-test.sh` with the shim `noinotify.c`.
- **Photos** (3-2, 3-6, 3-7, 3-9 to 3-12, 5-2 to 5-19): `PaneroNewFiles` writes
  new files beside their place and puts them there together; Rotate keeps a
  motion photo's video and the colour profile; an edited photo that changed on
  the disk is not overwritten; Markup turns with the photo and Blur cannot be
  read; copies without the location lose the place names and the small picture;
  8-bit PNGs stay 8 bits; more types open; the strip fills wide windows. New
  tests: `gui-photo-save-test.sh`, `gui-photo-view-test.sh`,
  `gui-photos-video-test.sh`, `paneronewfilestest`, more in `gui-markup-test.sh`
  and `gui-slideshow-test.sh`. GNOME Shell forgets the wish "maximized" for
  about half of the windows that have it before they are shown: it is asked for
  once more (5-10), and `gui-imageviewer-window` no longer fails by chance.
- **Duplicates and space** (1-17, 5-3, 5-16): no list goes into a Trash; Similar
  Photos keeps the photo with the most pixels.
- **PDF** (3-5, 3-10, 3-16, 3-18, 6-1 to 6-16): notes are printed
  (`PaneroPdfAppearance`), another program's version is read before Panero
  changes the file, printing belongs to no window, fields of one name hold one
  value, a signed PDF asks, slow drives do not hold the window. New tests:
  `gui-pdf-file-test.sh` (`open`, `outside`, `print`, `signed`, `slow` …),
  `gui-pdf-fill-test.sh`, more in the PDF unit tests.
- **Printing** (6-3, 6-10, 6-11, 6-14, 6-15): photos go to the printer with `lp`,
  like PDFs; "Sent to" only when the printer took them. `gui-print-send-test.sh`
  with a stand-in for CUPS (`lib/fake-cups.py`).
- **Player and Trim** (3-22, 7-5, 7-6, 7-8 to 7-11, 7-15, 7-17):
  `gui-player-list-test.sh`, `panerotrimcuttest`.
- **Logging out** (3-8, 4-4): one place prepares and starts every window
  (`prepareWindows`, `mainWindowOpened`, `runTools`); `PaneroUnsaved` keeps the
  work, `PaneroInhibit` and `PaneroSessionEnd` ask. `gui-end-test.sh` with a
  stand-in session manager.
- **Quit, Undo and jobs** (1-18, 1-22, 3-14, 3-20, 3-24): Quit counts and stops
  what the tools write, a rating has an Undo step, Split, Combine and
  Multi-Rename say what went wrong. `gui-end-test.sh quit` and `rate`,
  `gui-split-test.sh` (the old program crashes in it).
- **Find and results** (1-13, 8-6, 8-8, 8-16): documents outside the desktop's
  index are read, pipes are passed over, Compress and Extract work in results.
  `gui-search-test.sh`, `gui-advanced-search-test.sh`.
- **Quick View** (7-2, 7-3): archives are read as a stream (3 GB were written to
  the temporary folder for a file of 14 MB), long lines in pieces (7 to 35 s
  before). `gui-quickview-heavy-test.sh`.
- **Look** (10-1 to 10-18, 8-18): contrast in both looks, `PaneroBar` for narrow
  windows, `PaneroFit` for 1024x600, Panero's symbols on every command, one
  wording. `text-check.py` and `icon-check.py` run in CI. New tests:
  `gui-narrow-test.sh`, `gui-small-screen-test.sh`, `gui-details-test.sh`,
  `gui-looks-test.sh`, `panerobartest`.
- **Archives, the rest** (1-13, 1-19 to 1-21, 10-9): the password is asked by
  Panero once and kept for five minutes; a large archive can be cancelled.
- **Drives, servers, large folders** (1-25, 2-10, 2-13, 2-15, 2-18, 3-16, 8-9,
  8-10, 8-14, 8-15): `PaneroVolumes` mounts and opens drives with a password;
  folders from a server are read on a worker; a folder with many files is read
  again after nine times the time the last reading took. New tests:
  `gui-drives-test.sh` (a stand-in for UDisks2), `gui-dead-server-test.sh`,
  `gui-many-files-test.sh`, `gui-cloud-pin-test.sh`.
- **Settings, Recent, exports, imports** (4-7, 4-8, 4-14, 8-11, 8-12, 10-3):
  `gui-settings-keep-test.sh`, `panerosettingsarchivetest`, `paneroimporttest`.
- **The desktop, the rest** (4-10 to 4-14): the dialog says where nothing can be
  saved; Show in Folder marks several files.
- **Build, licences, papers** (9-4, 9-7 to 9-10, 10-13): `sanitizer-suite.sh`,
  lintian and `budget.sh` can fail the build, the texts of the 237 Go modules in
  rclone are in the package, Krusader's papers are in `doc/krusader`, Qt 5.15 and
  KF 5.115 are the oldest versions.
- **The main window** (8-17): names that are not UTF-8, Redirect Link, pins of
  two programs, the terminal, rights. `gui-main-window-test.sh` with a stand-in
  for Konsole's part. Found on the way, in 0.12.0~dev.2 too: after a copy and
  Delete within a second the files stayed in the list although they were in the
  Trash. KDirWatch compares whole seconds; `FileSystem::catchUp()` looks at the
  exact time.
- **The tests themselves, the rest** (9-6): every window test ran against a
  stand-in "panero" that ends at once; what still said PASS there was made to
  follow a check that the thing before it happened. A name that starts with "… "
  belongs to the check before it and fails with it (`check_true` in
  `lib/test-env.sh`; 28 copies of `check()` are one now). Two checks of
  `gui-fileops-test.sh` had tested nothing for weeks: they looked for a question
  "already exists" that has had another title since the pop-ups of D-059.
  Advanced Search traces what it found.
- **Found while the build was checked:** Panero could take a file that was just
  copied to a cloud drive for uploaded. rclone empties its note about a cached
  file and writes it anew; who read it in that moment saw nothing. Quit did not ask
  then, and with "Keep opened files" off, or with Free Up Space, the only copy
  could be deleted. The note is read again, and one that stays unreadable counts as
  not uploaded (`panerocloudtest`, `notesThatAreBeingWritten`; in 0.12.0~dev.2 too).
  It had stayed hidden because `cloud-security-test.sh` ended with 0 when a test
  failed, since part 1; `suite-self-test.sh` checks that now.
- **The build** (local tag `v0.12.0-dev.3` on 8a50ca684, nothing pushed):
  - Window suite (7 jobs, 13 minutes): 145 tests, 2,372 checks, all passed the
    first time and none skipped. The run before it had found four tests to
    repair (`synchronize:slow` without a free inotify instance, "Info" in
    `narrow`, the start of the Player without a graphics card, `print`). After the
    fix of the cloud notes: the tests with a cloud drive again, and both private
    cloud test programs in full (16 and 19 passed).
  - Sanitizers (address, undefined behaviour): 62 unit tests, the six window
    tests of `sanitizer-suite.sh` and 69 more window tests of the changed places
    on `build-asan`: no report. Two time limits were missed there, because that
    build is about three times slower.
  - `dist/panero_0.12.0~dev.3-1_amd64.deb`, built in the clean container, lintian
    without E or W. The first build stopped at four unit tests that only pass on a
    computer like this one (files of the source folder, root, another TGA plugin);
    they are fixed. `test-deb.sh`: 123 passed, 0 failed, 1 skipped (the photo
    fixtures) with the upgrade from 0.4.0-1; the upgrade from 0.12.0~dev.2, too.
  - Start to window, in turn with the installed 0.12.0~dev.2: 317 and 309 ms
    (median of 7), idle 168 MB RSS, no tool plugin loaded at start.
  - The owner's page: `p31-dev3` (address in `dev/PLAN.md`, Priorities 2).
- **The owner asked about the repository** (after the build): clean it up before
  the push, and what the old branches are. Looked at, nothing changed: 67 of the 77
  local branches are completely in `main` (the numbers are in `dev/PLAN.md`,
  "Cleaning up the repository"). The page `p31-dev3` asks G1–G3 now instead of N2
  and says that dev.4 and dev.5 are part of dev.3. A question of an owner page can
  have `"ask": true`: the recommended answer is marked but not ticked, for an OK to
  push or delete.
- **2026-12-25:** the owner submitted the page `p31-dev3` once, but still checks some
  things and submits it again: nothing of it is worked on yet. They asked about the
  version numbers. Decided: 0.5.0 is the next public release (D-073); checked for it: dpkg's order, apt's downgrade
  (simulated), What's New, the settings import and `release.yml`. No version was
  changed. Their question when 1.0.0 comes: a proposal is in
  `dev/IMPROVEMENTS.md`, item 11. Found on the way: rclone 1.76.1 is out with
  security fixes; it goes into 0.5.0 (`dev/PLAN.md`, Priorities 2).
- **2026-12-25, later: the owner's final answers and the way to 0.5.0** (D-074).
  - **New Window (X1).** The first idea was wrong: on Wayland the launcher seemed to
    wait for a permission that never came. The test behind it had not opened the
    submenu at all. With the mouse moved as a hand moves it, the window opened, on
    dev.3 too: exactly over the first one. The computer centres new windows
    (`center-new-windows`), and its journal shows four starts from the taskbar at the
    time of the test.
    A second window asks the first for its place now (`PaneroInstance::besideOther`)
    and opens 40 pixels smaller on each side.
  - **Activity.** A button in the toolbar's "»" menu is hidden, and Qt ignores a
    hidden button's new size: the toolbar has to be told itself.
  - Tests that fail on dev.3 and pass now: `gui-wayland-front` (C), `gui-one-panero
    windows`, `gui-chooser d`, `gui-undo undo`, and the new `gui-toolbar`.
  - **Clean-up:** 77 local branches to 2, ten old working folders (11 GB) gone; `dev/HISTORY.md`. The one test
    that was never saved (`realOneDriveFolders`, for a PC with OneDrive) is in
    `autotests/panerocloudfilestest.cpp`.
- **2026-12-25, the second review and 0.5.0~rc.1.** A fresh agent read the places
  changed since `v0.12.0-dev.2` and reported four faults; each was checked, repaired
  and has a test that fails without the repair:
  1. **Free Up Space and Sign Out** deleted files that were only on this computer: a
     folder moved into a kept folder has old dates, and Panero looked for changes by
     date. It reads bisync's own lists of both sides now (`Mirror::lists`,
     `panerocloudtest`).
  2. **Fill & Sign** could not save a PDF that opens without a password but is
     protected (an owner password): the notes' appearance cannot go into an encrypted
     file. Panero writes into an open copy, and `qpdf --copy-encryption` gives it the
     same protection again (`paneropdffilltest`, `keepsTheProtection`).
  3. **Synchronize**, Replace with "Same for the others", still asked for each file that
     waited behind the first question (`gui-synchronize-test.sh replace`).
  4. **Synchronize** with the Trash moved a whole folder there, also with files that the
     comparison had not listed (`gui-synchronize-test.sh delete`).
  The agent did not read all: most of the PDF window, Quick View, the Player, the text
  window and the panels were left out for time.
- **Found on the way:** `paneropathbartest` opened its window on the desktop of whoever
  ran it. No unit test does that now.
- **Windows, a first look** (the owner asked for it with this build):
  - `dev/windows/cross-check.sh` compiles Panero for Windows in a container, without
    Windows and without a push. Seven small places did not compile since 2026-11-28;
    they are repaired. **Everything compiles and links, with PDF, Player and Text.**
  - `dev/windows/wine-check.sh` starts that build in Wine: the main window and all four
    tools open and show their files, F5 asks its question. Of 51 unit tests 26 pass.
    What the other 25 say is in `dev/IMPROVEMENTS.md`, "What a Windows round needs".
  - The decisions are on a page of their own, `win-decisions`.
- **The checks of 0.5.0~rc.1** (built from `ccc398b35`, tag `v0.5.0-rc.1`, only here):
  - Window suite: 147 tests, 2,403 checks, all passed the first time.
  - Package: 61 unit tests in the clean container without a failure (5 are skipped there),
    lintian without errors or warnings. Installation, next to Krusader, removal, and the
    change from 0.4.0 and from 0.12.0~dev.3: 130 checks passed. `test-deb.sh` can go to a
    lower number now, for the one step from 0.12.0~dev.3.
  - Sanitizers: 62 unit tests, six window tests (304 checks) and eleven more for the
    places changed since dev.3 (198 checks): no report. Two of the eleven failed at first
    because of the tests: a wait that was too short for the slow build, and a tag that
    made the path of a drive's socket longer than Linux allows.
  - Start to window 341 ms (dev.3: 351 ms on the same computer in turn).
  - The owner's page: https://claude.ai/artifact/Fn98b1hoktszQSPRXJhdCK.
- **2026-12-25, later: the owner's test of 0.5.0~rc.1 and 0.5.0~rc.2** (D-075). Three
  points, each with a test that fails on rc.1 and passes now:
  1. **New Window** "is still not opening another session". The first repair (D-074)
     was for something else. The journal's `_CMDLINE` settled it: GNOME ran the plain
     start, not `--new-window`, because it goes on with the menu file that it read
     before the update. Repeated in the private GNOME by replacing the menu file while
     it runs (`gui-wayland-windows-test.sh new`). Panero started again with nothing to
     show opens a second window now (`gui-one-panero-test.sh windows`).
  2. **A double click on a photo** left Panero behind when another program was used in
     between: the photo's window closed before Panero had the focus
     (`gui-wayland-windows-test.sh photo`).
  3. **Undo** says what it brought back (`gui-undo-test.sh undo`, `panerojobstest`).
  - Learned: a desktop test must also start from the state before an update. And run
    the unit tests before the package build: the first one stopped at `panerojobstest`,
    whose own answers were set before Panero's Undo set its own.
- **The checks of 0.5.0~rc.2** (built from `87663da31`, tag `v0.5.0-rc.2`, only here):
  - Window suite: 149 tests, 2,489 checks. One check of Quick View's test failed the
    first time. That was the test: it looked once, 0.4 s after the keys, and it sent its
    first keys before the window had the keyboard (without a window manager Panero gets
    it with its first click). Repaired; passes four times with 30 busy processes.
  - Package: 61 unit tests in the clean container without a failure, lintian without
    errors or warnings. Installation, next to Krusader, removal, and the change from
    0.4.0 and from 0.5.0~rc.1: 130 checks passed.
  - Sanitizers: 62 unit tests, six window tests (304 checks) and eleven more for the
    changed places: no report. Five of the eleven failed at first, all because the slow
    build shared the computer with the package build; they passed when run again (two of
    them after their checks waited for the result).
  - Windows: `cross-check.sh` compiles and links everything, no error.
  - Start to window: the packages rc.2 329 ms, rc.1 324 ms, in turn.
  - The owner's page: https://claude.ai/artifact/G8ffCxaEwLNprLCFTYLUxV. The page test
    counted only the pictures of a gallery, and so none here ("0 of 0" passed); it
    counts those of the rows too.
- **2026-12-25, evening: 0.5.0 is done** (D-076). The owner accepted 0.5.0~rc.2 and
  answered the page for Windows (D-077). 0.5.0 is merged into `main`, tagged and pushed,
  without a release; the next public one is 0.5.1 for Linux and Windows together.
- **2026-12-25, night: Panero for Windows, Parts 1 to 5** (D-077, D-078), on
  `feature/windows-0.5.1`. What was built is in `dev/PLAN.md`, Priorities 2b, and
  `dev/windows/README.md`. Learned on the way:
  - **Wine shows more than a compiler does.** Pictures of the program there found: Enter on
    a file opened KDE's empty "Open With" window (KDE knows no programs on Windows, now
    `PaneroWinOpen`); the toolbar had Breeze's icons, and dark ones on dark in the dark
    appearance (Panero's line icons were a symbolic link, now two ready layers); files and
    folders without Windows' icons although D-077 W2 says so; Restart did not start
    again; Send by E-mail knew no mail program (now Simple MAPI, `PaneroMapi`); settings
    could not be imported (now `PaneroRestart`).
  - **GitHub's Windows found what Wine cannot:** Windows does not report a stopped file
    operation as stopped. Most other failures there were the tests: a file's date needs
    write access, `convert.exe` is Windows' disk tool, MSYS2's shell gives an administrator's
    process rights past every file's own, and `ctest` waits for a D-Bus daemon that a test
    starts. A test writes its messages only with `QT_FORCE_STDERR_LOGGING=1`.
  - A push stops the run of the push before: let the window tests end first. With
    `folder_from` they run alone, on an earlier run's folder.
  - The installer passes its 44 checks on GitHub's Windows (install, start, again,
    "Open with", Explorer's menu, uninstall with nothing left).
- **2026-12-25, late: Part 6 begins.** All of GitHub's Windows run is green for the first
  time (`7131e785c`). Then its pictures were looked at one by one, and they showed what no
  check had looked for:
  - Folders in an archive were files named `sub\three.txt`, and a folder "C" came up beside
    the archive. Reading the archive program (`kio_krarc`) for more of the same found: files
    read in Windows' text mode (damaged), no question for a password, names only in the
    computer's own language, the temporary folder never removed. All repaired; its unit
    test runs on Windows now, and so does the packing test, which found two more: the name
    of an unpacked `.gz`, and a working folder that stayed behind.
  - The packing test on GitHub's Windows then showed that Windows' own `tar.exe` leaves out
    a file in use without a word. The tar family goes through the bundled 7-Zip now (D-078),
    and a `.tar.gz` opens as a folder. On the way, for both systems: a tar whose header has a
    small checksum was not taken for a tar, and to see whether a tar is in a compressed file
    all of it was unpacked; its first block says it.
  - "R&D" was "RD" in a tab, on Linux too: Qt takes `&` as the mark of a letter
    (`paneroLabel()`).
  - A tool's window went below the taskbar on a small screen, with Panero's icon.
  - A shortcut whose file is gone was only listed with hidden files.
  - In an archive the drive button said "System (/)"; it names the archive's disk now, and
    the files there and under Recent have Windows' icons.
  - After **Dark** the file lists stayed white until the restart, on Linux too: the style
    sheet was emptied before it was set again, and a widget with a style of its own did not
    get it back. On Windows, "System" follows Windows' own light or dark setting now, and
    the title bar is dark over a dark window.
  - **Cancel in the last moment** of packing was sometimes taken for a good end: GitHub's
    Windows found it by its timing. Panero asks once more before the archive takes its place.
  - **The end by a signal** (log-off, SIGTERM) deletes the windows in the order of an ordinary
    end now. Before, `QApplication` took them away while it took itself apart. The reason to
    look: on 2026-12-25 Panero crashed twice in the Wayland tests at a session's end with a
    video playing, under very heavy load. **That crash could not be brought back**: 8,400 ends
    of the Player alone and more than 1,500 of the whole Panero, with a crash catcher, the old
    build too. So it is not proven that this was the cause.
  - `dev/windows/give-installer.sh` (the owner runs it) offers the installer to the VM.
  - Learned: a green run says that the checks pass. Look at the pictures as well, and let a
    unit test that is switched off on Windows run there before its part counts as done.
- **2026-12-25, night: what was offered on Windows and did not work.** With GitHub's run
  green, every menu and every page of the settings was opened once in Wine. That found:
  - **HEIC, AVIF, RAW and Photoshop files** could not be shown, although the installer offers
    Photos for them: KDE's picture formats were not in the package (`kimageformats.sh`).
  - **The Thumbnails view** had only icons (`PaneroThumbnailJob`).
  - **Checksums** and **Compare by Content** looked for programs of Linux.
  - **The command line and user actions** ran nothing at all: `(cd '…' && (…))` is the
    language of `/bin/sh`, and Windows runs `cmd.exe`.
  - **Connect to Server** offered servers that cannot be reached there; it is Open Network
    Path now, with Windows' own question for a name and password.
  - Locate, the terminal in the window, "File System Root", Mount Manager and their settings
    could do nothing and are taken out.
  - Tests: `panerohashtest`, `panerothumbnailjobtest`, `panerocommandtest` (each runs on both
    systems; the command test starts the system's real shell), `gui-thumbnails-test.sh`, and
    in `tools-gui-test.py` the picture formats, the thumbnails, a checksum and a shared folder.
  - **A shared folder** opened, but without its name, its free space and its folder tree, and
    a server that is switched off could have stopped the window: Panero knew servers only from
    Linux's list of mounts. Above a drive and a share there is no ".." any more.
  - Two checks of the test were wrong: "light icons" had counted the white title bar.
  - **The folder tree went empty** when another program deleted the folder of a panel, and
    stayed so until Panero was started again (seen in a picture of the test, no check noticed).
    "C:" without a slash is the folder a program is in, and KIO names the drive so: it took
    the drive for deleted. Panero is in no folder now on Windows
    (`PaneroPaths::leaveStartFolder()`), so other programs can also delete and rename the
    folder a panel shows. For the same reason nothing new at the top of a drive appeared by
    itself, in a panel or in the tree. Tests: `panerofoldertreetest`, `paneropathstest`,
    two checks in `gui-test.py`.
  - **A red "The folder … does not exist." stayed** although the folder was there again and
    its files were listed, on Linux too: only opening a folder hid it, not reading it again
    (`gui-main-window-test.sh listing`). The message writes the path as the system does.
  - Learned: a program that builds and passes its tests on a second system still offers what
    only the first one has. Open every menu entry once there.
- **Test build `0.5.1~dev.1`** (commit `d12dd5019`): the installer from GitHub's run
  51844813696 and the `.deb`, page `v051-dev1`
  (https://claude.ai/artifact/Q2E41Ttx84JLfNcAKinwPV). Checked: 67 unit tests, the cloud
  tests, 150 window tests with 2437 checks (`cloud-freeze` only when run again: its stand-in
  drive did not mount), GitHub's Windows with the window, tools and installer tests. Not
  tested by anyone yet: a phone, a real printer, the administrator's question, Windows 11 of
  a user (GitHub has Windows Server 2025).
  - Learned: a package built at the same time makes tests fail that measure time
    (`paneropackageinstallertest` under the sanitizers). Run them alone.
- Seen, not changed: "Run in terminal" of a user action uses KDE's Konsole on Linux, also
  where it is not installed (`dev/IMPROVEMENTS.md`, item 13).
