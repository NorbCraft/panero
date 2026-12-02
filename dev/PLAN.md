# Panero plan

What is being worked on, in what order, and what is known to be wrong.
Status legend: `[ ]` todo · `[~]` in progress · `[x]` done · `[!]` blocked.
The plan of phases 0–21 up to 2026-12-01 (preview 1 to the 0.3.0
development build) is in `dev/archive/PLAN-history.md`.

## Where things stand (2026-12-01)

- **Released:** Linux 0.1.2 (2026-11-30), tag `v0.1.2`, the recoverable
  baseline. Windows was last released with preview 13.
- **Development builds (references, not releases):** `0.2.0~dev.1`
  (image viewer, branch `feature/0.2.0-image-viewer`) and `0.3.0~dev.1`
  (editor, branch `feature/0.3.0-image-editor`).
- **Active branch:** `feature/viewer-redesign` (from
  `feature/0.3.0-image-editor`).
- **Test build:** `0.2.0~dev.2` (V3 View mode) for the owner's test; the
  results come back through https://claude.ai/artifact/8xHu562ZDtWqYZ16M266CS
  (db doc `decisions/viewer-v3-test`): a checklist and decisions D1 (release
  0.2.0 after approval) and D2 (editor prototypes first).
- **Platform:** Linux only until the owner asks for a Windows round; the
  Windows build must keep compiling.

## Priorities

1. **0.2.0: redesigned image viewer** (Phase 21, V0–V3): large photos
   open, direct rotation, modern View mode, launcher and activation.
2. **0.3.0: editor** (V4–V5): fast render engine, new tone model,
   crop/straighten, unified Edit mode, Auto, Vibrance, Sharpen.
3. **Release preparation** for each (V6). Nothing is published until the
   owner has tested and approved the package.
4. Later: the backlog below, then 1.0.0.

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
  - [ ] Owner tests the package (page https://claude.ai/artifact/8xHu562ZDtWqYZ16M266CS).
- [ ] V4 Editor core (render engine, tone model, crop/straighten, unified
      Edit mode) → `0.3.0~dev.2` test package.
- [ ] V5 Auto (tone, white balance), Vibrance, Sharpen, histogram zones.
- [ ] V6 Release preparation; publish only after the owner's approval.

## Known problems

Image viewer and editor (details and evidence: `dev/REVIEW-2026-12.md`
section 5; fixed in the phase named):

| ID | Problem | Phase |
|---|---|---|
| C1 | ~~photos above 33.5 megapixels do not open~~ fixed in V0; the editor still cannot save above 32 MP | V4 |
| C2 | editor too slow at full-screen sizes (2.1 s per straighten step, 14 s export at 24 MP) | V4 |
| H1 | ~~rotating enters Edit mode and needs a save dialog~~ direct lossless rotation since V3 | — |
| H2 | straightening crops and re-zooms at every step; range only ±15° | V4 |
| H3 | ~~the viewer launcher without a file exits at once~~ opens Panero in Pictures (V3) | — |
| H4 | View mode fixed in V0 (previews in device pixels, up to 4096 px); the edit preview stays at 2048/1600 px | V4 |
| H5 | ~~a prefetched photo is decoded again when browsing quickly~~ fixed in V0 | — |
| H6 | tone adjustments work on gamma-encoded values (harsh clipping) | V4 |
| H7 | Edit mode ends when switching photos | V4 |
| H8 | ~~the viewer window is not raised or activated when reused~~ raised and activated, launch token forwarded (V3) | — |
| H9 | ~~marks and delete logic duplicated~~ one controller since V1; the window class is still large | V3/V4 |
| M3–M7 | ~~zoom, full screen controls, Replace Original sequence, strip, title~~ fixed in V2/V3 | — |
| M1–M15, L1–L8 | other medium and low findings | per the review |

Elsewhere:

- The DocBook handbook in `doc/` still describes Krusader; Panero's user
  documentation is `USER-GUIDE.md`.

## Backlog (carried over, not scheduled)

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
