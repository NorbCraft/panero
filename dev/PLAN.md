# Panero plan

What is being worked on, in what order, and what is known to be wrong.
Status legend: `[ ]` todo · `[~]` in progress · `[x]` done · `[!]` blocked.
The plan of phases 0–21 up to 2026-12-01 (preview 1 to the 0.3.0
development build) is in `dev/archive/PLAN-history.md`.

## Where things stand (2026-12-07)

- **Published:** Linux **0.4.0, the first public beta** (2026-12-04),
  https://github.com/NorbCraft/panero/releases/tag/v0.4.0 (.deb, AppImage,
  sources, licences, SHA256SUMS; marked Latest). The only other GitHub
  release left is preview 13 (the last Windows build); the older release
  pages were removed on 2026-12-05 at the owner's request, their tags stay.
- **Approved, local:** 0.2.0 (tag `v0.2.0`, branch `release/0.2.0`), a tag
  only; its changes are in 0.3.0.
- **Active branch:** `main` (0.4.0 merged from `feature/public-beta`).
- **Active work:** Phase 23, Print Photos (D-051, `dev/PRINT-PLAN.md`), on
  branch `feature/print-photos`. Redesigned after the owner's answers
  (D-052, D-053): Print… and Photo Sheet… in the image viewer, Edit's
  crop for printing, sheets as JPEG files for kiosks and the GNOME window
  fix; `0.5.0~dev.4` passed the owner's test; the owner measures the prints
  (calibration page) before the merge into `main` (no release). Also waiting: the owner's beta feedback and the
  phone check below, then Stage E (other distributions) and 0.4.x fixes.
  Discussions and private vulnerability reporting are on.
- **Planning (Phase 24):** round 1 is answered (D-055: a family of Panero
  tools, a shared tool kit, plugins, Poppler + qpdf + libmpv). The base
  is decided in D-056: merge upstream Krusader, switch to Qt 6 when Zorin
  has KF6, and take upstream's fixes now. The round 2 page (specification
  `dev/TOOLS-SPEC.md`, real-build mockups) waits for the owner's answers
  (→ D-057). Then the master plan. Nothing is implemented before it.
- **Releases stay local** until the owner publishes (D-038): test builds
  are tagged `vX.Y.Z-dev.N`, approved versions `vX.Y.Z`; pushing a tag
  publishes nothing.
- **Platform:** Linux only until the owner asks for a Windows round; the
  Windows build must keep compiling.

## Priorities

1. **After the public beta (Phase 22, D-045, released as 0.4.0):** the
   owner's feedback and reports from beta users, Stage E (tests on other
   distributions), then 0.4.x fixes.
2. Later: `dev/IMPROVEMENTS.md`, the backlog below, then 1.0.0.

Done: 0.2.0, the redesigned image viewer, and 0.3.0, the editor
(Phase 21, V0–V6).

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

## Phase 24 — Product direction and master plan (planning)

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
- [ ] Owner answers round 2 → D-057; `dev/TOOLS-SPEC.md` updated to the
      answers.
- [ ] Master plan: phases with objectives, specifications, acceptance
      criteria, tests, documentation duties and stop conditions in this
      file; a handoff and a starting prompt for the implementation
      session.

## Phase 23 — Print Photos (D-051)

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
- [ ] Owner measures the prints on
      https://claude.ai/artifact/5Pv5eCHepe5VB9cjNvkStX (db doc
      `tests/print-calibration`: M1–M8). All within ±1 mm → merge
      `feature/print-photos` into `main` (N1, no release); otherwise find
      the cause (printer scaling or Panero) and propose fixes.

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
  - The Activity flyout sometimes stays open after a copy has finished.
  - Cancelling the creation of a ZIP archive leaves the partial archive
    behind; it must be removed.
  - "Open" in the notice after saving in Prepare for Print opens the
    system's file manager (`QDesktopServices::openUrl` in
    `PaneroPrintMode::showResult`); it must open in Panero.

  The first two are fixed in the next fix round; the third before Phase
  23 merges.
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
