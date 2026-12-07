# Open questions for the owner

Record the answer and date under each question; move resolved items to the
bottom section.

## Open

- **0.4.0~dev.2 test (asked 2026-12-03):** checks S1–D1 and N1 on
  https://claude.ai/artifact/Awj2cGJ91zv9N4RMtL4CBN (db doc
  `decisions/beta-dev2-test`). (dev.1 was answered: D-046.)

- **Round 2, the tools in detail (asked 2026-12-07):** K1, P1–P4, M1–M3,
  PH1, PH2, F1, S1, FM8, FM11, C1, FS1 on
  https://claude.ai/artifact/Hi4gvWN4sUf86hk3N8ynzB (db doc
  `decisions/round2`); background in `dev/TOOLS-SPEC.md`. Answers become
  D-057.

## Resolved (product direction, answered 2026-12-07)

- Round 1 (https://claude.ai/artifact/Cmfon5x947Eav5HGCcVorP) → D-055;
  round 1b, the base (https://claude.ai/artifact/D6xgjj5js5knN6Fvjrz3te)
  → D-056.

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
