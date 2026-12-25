# Open questions for the owner

Record the answer and date under each question; move resolved items to the
bottom section.

## Open

- **0.12.0~dev.3 test, page `p31-dev3` (asked 2026-12-24):**
  https://claude.ai/artifact/JWL5mMqGvjx333Px5pSTu3
  (db doc `tests/p31-dev3`). Twelve pictures, eight things to try (X1–X8),
  N1 (what comes next; recommended: the short second review, then the merge),
  and since the owner's question of the same day about the repository (instead
  of N2, the push): G1 (the old branches; recommended: keep the history, write
  `dev/HISTORY.md`, delete them), G2 (when to clean up and push; nothing is
  ticked in advance, recommended: first of all), G3 (the tags of the test
  builds; recommended: push them).
  **Not final:** the owner submitted it once on 2026-12-25, still checks some
  things and submits it again. Do not work on it before they say so, and read
  the page anew then.
- **The version numbers (the owner asked on 2026-12-25; the proposal below
  waits for their yes, which the next session's prompt gives):** 0.4.0 is the
  last public release, 0.5 to 0.12 were only test builds. Proposal:
  - The next public release is **0.5.0**, with everything since 0.4.0. Its
    test builds are `0.5.0~rc.N`, because `0.5.0~dev.1` to `dev.5` exist
    (Print Photos).
  - After it the last number grows with each release, also with new functions:
    0.5.1, 0.5.2, … The middle number grows only when the owner says so (a big
    step, for example Qt 6), and 1.0.0 is the first official release.
  - A test build has the number of the next release and only its own counter
    grows (`0.5.1~dev.1`, `~dev.2`, …), however many there are. The jump came
    from a new middle number for each phase.
  - The 17 tags `v0.5.0-dev.1` … `v0.12.0-dev.3` go to GitHub as `test/0.5.0-dev.1`
    … `test/0.12.0-dev.3`, so that no version above 0.5.0 stands beside it.
    `dev/HISTORY.md` says which test build had what.
  - Linux and Windows have the same number. A Windows build that needs changes
    in the code comes with the next last number, for both.
  - To do with it: this replaces "numbers only grow" (D-040) for versions that
    were never public. `CMakeLists.txt`, the metainfo, and one section or entry
    0.5.0 in place of the test builds' in `app/panero-whatsnew.md` and
    `debian/changelog` (Debian's order wants growing numbers there);
    `dev/release-notes/v0.12.0.md` becomes `v0.5.0.md`. `gui-*` and unit tests
    that name a version are checked. On the owner's computer apt asks once,
    because 0.5.0 is lower than 0.12.0~dev.3, and What's New does not open by
    itself that one time (`shouldShowAfterStart`); the settings stay.
- **0.4.0~dev.2 test (asked 2026-12-03):** checks S1–D1 and N1 on
  https://claude.ai/artifact/Awj2cGJ91zv9N4RMtL4CBN (db doc
  `decisions/beta-dev2-test`). (dev.1 was answered: D-046.)

## Resolved (the full review and 0.12.0~dev.2, answered 2026-12-23, D-070)

- **Decisions on the full review, page `review-012`**
  (https://claude.ai/artifact/7nX1YnDCBpkATLMFBBs8Yd, db doc
  `tests/review-012`): every group as recommended; Q1 (a) one Panero, Q2 (a)
  Extract asks as Copy does, Q3 (a) a message after moving to the Trash, Q4
  (a) ask before a public Google link, Q5 (a) the boxes stay ticked, Q6 (b)
  no AppImage in the next release, Q7 (a) the owner switches the setting on,
  the history stays, Q8 (a) with a third build for what is "later", Q9 (a) a
  short second review. Notes: push when finished; an idea for a cloud icon
  in the system tray, to be proposed, not built.
- **0.12.0~dev.2 test, page `p31-dev2`**
  (https://claude.ai/artifact/AAGeutnebPbsSXggtwAHcf, db doc
  `tests/p31-dev2`): everything accepted, X1–X5 work, N1 (a). Q1 (a) with
  the note: thumbnails or the list as in Panero, and the quick preview.

## Resolved (0.12.0~dev.1, answered 2026-12-22, D-069)

- **0.12.0~dev.1 test, page `p31-dev1`** (https://claude.ai/artifact/W8KoxrVhqnVtbVYdv32wfu,
  db doc `tests/p31-dev1`): every picture accepted except F1 (Find's Name
  column: the normal view, only resizable); X2 (Panero's dialog in
  Firefox: the page's command could not work) and X4 (Panero Text: on
  Wayland a second file stayed behind) problems. Q1 (a) F3 and F4 both
  open Panero Text, Q2 (a) Panero Text the default program for text, Q3
  (a) the editor's settings under View › More. N1 (b) another round.
  Notes: Panero Text in place of Krusader's viewer and editor; a photo
  opened from elsewhere shows in a new tab of the left panel; VS Code's
  frozen Save (the sound system, not Panero). During the round: the Open
  and Save dialog like Panero itself, in every situation, also without
  Files. All done in 0.12.0~dev.2.

## Resolved (0.11.0~dev.1, answered 2026-12-22, D-067)

- **0.11.0~dev.1 test, page `p30-dev1`** (https://claude.ai/artifact/TZYnbUmXgNPF1XV4n1bkbn,
  db doc `tests/p30-dev1`): every picture accepted except A1 (Extract
  Here into a folder named like the archive); X6 Send by E-mail opened
  nothing; X9 Panero's dialog did not open in Firefox (the portal needed
  a restart); X8 skipped; note: Find's Name column could not be widened.
  Q1–Q9 (a); Q6 Two panels, Q8 the sidebar's pinned folders. N1 (b)
  another round, with Phase 31 (the owner: "that is the last from the
  list", "we leave qt6 for later"). All done in 0.12.0~dev.1.

## Resolved (0.10.0~dev.1, answered 2026-12-21, D-066)

- **0.10.0~dev.1 test, page `p29-dev1`** (https://claude.ai/artifact/LJMo11fTPoaymzJZzyLnjL,
  db doc `tests/p29-dev1`): D1, D2, D4, D6, S1–S3, K1, K2, F1–F6, M1–M3
  accepted, X1–X6 work; D3 and D5 not marked (shown again). Q1 (a) red
  marks, Q2 (a) Fill & Sign an accent button beside Pages, Q3 (a) Cancel
  beside Save everywhere, Q4 (a) the key-frame note as it is, N1 (a)
  Phase 29 done, Phase 30 next. Notes: the PDF file icon (Adobe's mark,
  from Papirus), tabs in Panero PDF; during the round: drop-down lists
  in Settings (all fixed in 0.11.0~dev.1).

## Resolved (0.9.0~dev.1, answered 2026-12-21, D-065)

- **0.9.0~dev.1 test, page `p28-dev1`:** K1–K4, F1, F2, N1, W1, W2, T1,
  T2, E1–E3 accepted; X1–X3 and X5 work. Import (I1–I3, X4) and Convert
  & Resize (C1, C2) rejected: both taken out; Q1 (a) "completely remove
  the import". N1 (a): Phase 28 done, Phase 29 next. Notes: marks easier
  to see, the Rating button's icon, phone browsing slow or freezing,
  old-style windows (all fixed in 0.10.0~dev.1).

## Resolved (0.8.0~dev.2, answered 2026-12-19, D-064)

- **0.8.0~dev.2 test, page `p27-dev2`:** all ten pictures accepted;
  T2–T6 work; T1: full screen video black on Wayland; P1 (a) Photos the
  default too, once; N1 (a) Phases 26 and 27 done, Phase 28 next. Asked
  after it: split the Activity button? Option (a), one Cloud button
  beside Activity.

## Resolved (0.8.0~dev.1, answered 2026-12-19, D-063)

- **0.8.0~dev.1 test (asked 2026-12-18), page `p26p27-dev1`:** all
  pictures accepted; T4 works; T1 (video) and T5 (the Activity list
  opening by itself) problems; T2, T3 not tried; N1 (b) another round
  first; M1 (b) `main` unchanged until the next release; notes: taskbar
  icons, PDF and Player default after installing, PDF like Adobe Reader.

## Resolved (Phases 26 and 27, answered 2026-12-18, D-061, D-062)

- **Phase 26, work in advance (asked 2026-12-12), for the review of
  `feature/p26-pdf`:**
  - **W1 Photos' "Other folder…":** Print and Photo Sheet's Save popup
    opens the system's folder chooser (D-054); the new kit Save popup
    (Panero PDF) opens Panero's own file chooser in the window (§1.5).
    a) Photos also uses Panero's chooser and the kit's Save popup
    (recommended: one Save popup everywhere, no system dialog);
    b) keep the system's chooser in Photos.
  - **W2 Replacing a file when saving:** the PDF tool puts a replaced
    file in the Trash; Photos' Save replaces it for good (after asking).
    a) both put it in the Trash (recommended: Reliable, same everywhere);
    b) leave Photos as it is.
  - **Answered 2026-12-18:** W1 (a), W2 (a), with C1 (a) Create PDF's
    margins; Phase 27's S1 (a), S2 (a), L1 (a) — the owner's "go ahead
    and do all steps" on the recommended answers.

## Resolved (product direction, answered 2026-12-07)

- Round 1 (https://claude.ai/artifact/Cmfon5x947Eav5HGCcVorP) → D-055;
  round 1b, the base (https://claude.ai/artifact/D6xgjj5js5knN6Fvjrz3te)
  → D-056; round 2, the tools in detail
  (https://claude.ai/artifact/Hi4gvWN4sUf86hk3N8ynzB) → D-057.

## Resolved (public beta readiness page, answered 2026-12-03, D-045)

- **B01–B27, X1–X6:** answered on
  https://claude.ai/artifact/5Ez5CVEfSAxRZG7FF9YnBw (db doc
  `decisions/beta-readiness`); all recommendations except B13.
- **Follow-up (chat):** status bar "total, then marked"; cloud photos in
  the viewer like Windows, one ahead; phones with the drives and in a
  sidebar section; look prototypes first, in the beta.

## Resolved (layout page, answered 2026-12-02, D-037)

- **L1 Viewer layout:** B, the header bar.
- **N5 Q5 note:** the save button remembers the last choice.
- **N8 Q8 note:** launching without a photo opens Panero in Pictures.
- **I1 Icons:** the viewer follows Panero's icon setting.

## Resolved (asked and answered 2026-11-17)

- **Q1 — Local repository location.** → Repository root is
  `~/Projects/panero` itself (no nested `panero/` folder). The
  handoff folder was moved to `dev/handoff/` (since 2026-12-01
  `dev/archive/handoff/`).
- **Q2 — Commit e-mail.** → GitHub no-reply address
  `349977413+NorbCraft@users.noreply.github.com`, name "Norbert Szabo",
  configured per repository only.
- **Q3 — Privilege flow.** → Owner runs `dev/scripts/bootstrap-host.sh` once
  with sudo in a terminal. Further privileged needs are batched into a script
  for the owner rather than ad-hoc prompts.
- **Q4 — Isolation for clean installs.** → Both: Docker (user added to `docker`
  group by the bootstrap script) for quick packaging iterations, and a libvirt
  VM (Ubuntu 24.04 cloud image) for clean GUI install tests.
- **Q5 — Publishing the handoff material.** → Commit everything; the gmail
  address in `START-HERE.md` was redacted to the account name.
- **Q6 — Testing on this machine.** → Yes: KDiff3 and the Panero `.deb` may be
  installed on the host, and test windows may open on the live desktop. The
  owner's Krusader config and files must stay untouched.
- **Q7 — X11 coverage.** → XWayland (`QT_QPA_PLATFORM=xcb`) + Xvfb, reported
  honestly as such (not a native Xorg session).
