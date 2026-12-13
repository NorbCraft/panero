# Work built in advance (2026-12-11 to 2026-12-13)

The owner asked on 2026-12-11: "continue to implement in advance from the
following phases one after another … stop just if you have a blocker", so
that the phases are already done, or nearly, when the owner tests them. This
file is the map of that work, the same on every branch that has it, so an
agent can continue it or take it phase by phase into the branch being
tested. The details are in each branch's `dev/PLAN.md` (its phase sections)
and `dev/LOG.md`.

**Stopped on 2026-12-13 at the owner's request, at a safe point:** every
branch is committed, built and tested; nothing is half done. The next
item, PDF Fill & Sign and notes (DOC-5/6/7), is **not started** (no code;
research notes below).

## The branches

Stacked: each branch was made from the one above and contains all of it
(checked on 2026-12-13 with `git merge-base --is-ancestor`).

| Branch | Tip | Contents | Owner's test build |
|---|---|---|---|
| `feature/p25a-base` | see `git log` | Phase 25A and the dev.3 fix round (D-060) | `0.6.0~dev.3`, local tag `v0.6.0-dev.3`, owner page `build/owner-pages/p25a-dev3.html`: **waiting for the owner's test** |
| `feature/p25b-toolkit` | `56ee185f6` | Phase 25B: the tool kit (`app/ToolKit/`), Photos on it ("Panero Photos"), the K-1–K-7 polish as a design build, the file type's actions (FM-1) | `0.6.0~dev.N`; owner page `build/owner-pages/p25b-design.html` (K-1–K-7, D1, T1) not yet seen |
| `feature/p26-pdf` | `17d46cc19` | Phase 26: Panero PDF (reading, search, copy text, printing, Pages mode with qpdf, Combine, Extract, Split, Create PDF from photos, photos as pages), the kit's file chooser and Save popup, Panero Photos and PDF as default programs (F2), Quick View's PDF pages on Panero PDF's engine | `0.7.0~dev.N` |
| `feature/p28-photos` | `61bbdfcaa` + records | Phase 28 complete: date taken in Multi-Rename (PH-4), slideshow (PH-6), star ratings (PH-7), Paste Edit to Marked Photos (PH-9), Convert & Resize (PH-3), Import from a phone, camera or card (PH-2). Phase 29 ahead: Similar Photos (PH-8), Markup in Edit (PH-5) | `0.9.0~dev.N` (Phase 28), `0.10.0~dev.N` (Phase 29) |

Phase 27 (Panero Player and videos in Photos) is **skipped for now**: it
needs `sudo apt install libmpv-dev` (the owner runs it). It is meant to be
built from `feature/p26-pdf` on its own branch (`feature/p27-player`), then
merged with `feature/p28-photos`. Phase 29's Trim (MED-3) also needs
`libavformat-dev`.

Commits on `feature/p28-photos` after `feature/p26-pdf`, oldest first:
`790219dde` PH-4, `13d58e13e` PH-6, `88f800ce6` and `ff6d3b927` PH-7,
`36f798c91` PH-9, `b10e3f513` PH-3, `94f7f83b2` PH-2, `a8ac477a3` PH-8,
`61bbdfcaa` PH-5, then the records of this stop.

## How to continue

- **Fixes from an owner test** go on the branch of the phase tested, then
  are merged forward, one branch into the next:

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
- **Continuing in advance:** on `feature/p28-photos` (or a new branch from
  it): PDF Fill & Sign and notes (DOC-5/6/7, TOOLS-SPEC §2.2), then
  Phase 30 (`dev/PLAN.md`). Stop at a blocker (a sudo install, an owner
  decision, the owner's devices).

## Waiting for the owner

- The dev.3 test (`p25a-dev3.html`, results as `p25a-dev3-results.json`).
- The 25B design page (`p25b-design.html`).
- Phase 26: a real printer; Create PDF's margins and "the photo's own
  size"; open questions W1 and W2 (`dev/OPEN-QUESTIONS.md`).
- Phase 28: Import with a real phone (the Plasma `mtp:/` path through KIO
  is untested; the window test uses a card folder).
- `sudo apt install libmpv-dev` (Phase 27), later `libavformat-dev` (Trim).

## Open items inside the built phases

- PH-2 Import: "Import…" in Photos' "⋯" menu (needs a device list) and
  matching renamed copies by content hash are not done.
- PH-5 Markup: the PDF notes (DOC-7) are meant to use the same items
  (`ToolKitMarkup`); the drawing layer `PaneroMarkupLayer` is in
  `app/ImageViewer/` and would move to the kit with a frame provider
  instead of the canvas (one layer per PDF page).

## Notes for DOC-5/6/7 (research only, not decisions)

- Poppler-Qt5 24.02 (headers in `build/sdk/usr/include/poppler/qt5`):
  `Page::formFields()` gives `FormFieldText` (`setText`),
  `FormFieldButton` (`setState`; CheckBox, Radio), `FormFieldChoice`
  (`setCurrentChoices`, `setEditChoice`); `rect()` is normalized to the
  displayed page. Saving: `Document::pdfConverter()` with
  `PDFConverter::WithChanges`. Annotations: `Page::addAnnotation`
  (Highlight with quads, Text notes, Line with arrow ends, Geom, Ink).
  Only `app/PdfTool/paneropdfdocument.cpp` includes Poppler: new calls
  belong there.
- The signature is to become part of the page (TOOLS-SPEC). qpdf's
  `--flatten-annotations` would flatten the form fields too; an idea is a
  one-page overlay PDF per signed page (QPdfWriter) placed with
  `qpdf --overlay … --to=N --` (check rotated pages).
- qpdf for development: `build/sdk-qpdf/usr/bin` (`dev/ENVIRONMENT.md`);
  there is no system `qpdf` on this machine.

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
