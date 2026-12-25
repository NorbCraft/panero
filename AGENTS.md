# Panero — agent / contributor entry point

Panero is an independent fork of Krusader (GPL-2.0-or-later). It is not
affiliated with or endorsed by KDE or the Krusader maintainers.

If you are an agent (or a human) picking this work up, read in this order:

1. `README.md` — what Panero is, installing, building.
2. `dev/PLAN.md` — where things stand, priorities, the current phase,
   known problems and the backlog. Source of truth for "what is next".
3. `dev/ARCHITECTURE.md` — processes, modules (Krusader's and Panero's),
   the rules every module follows, where to add things.
4. `CONTRIBUTING.md` — build, test, package; code conventions; branches,
   commits and releases; keeping the records.
5. `dev/DECISIONS.md` — decisions and why, with a status index. Read the
   index and the entries the plan names, not the whole file. Do not
   silently reverse one; add a new entry that supersedes it.
6. `dev/LOG.md` — chronological work log (newest at the bottom). Read the
   latest entries and append to it; older ones are in
   `dev/archive/LOG-history.md`.
7. `dev/OPEN-QUESTIONS.md` — questions for the owner and their answers.

Current work: the first public beta 0.4.0 (Phase 22, D-045, D-050) is
released from `main` (tag `v0.4.0`); Print Photos (Phase 23) is merged
into `main`. The product direction is decided (Phase 24, D-055–D-057): a
file manager with a family of tools (Photos, PDF, Player, later Text). The
master plan, phases 25–31 with a "How to work" handoff, is in
`dev/PLAN.md`; the specification is `dev/TOOLS-SPEC.md`. Now: Phases
25A–29 are accepted (D-064–D-066; Import and Convert & Resize taken out,
D-065); Phase 30 (with the owner's 0.11.0~dev.1 fixes, D-067) and
Phase 31, Panero Text, are built and merged into `main` (D-068). The
fixes of the owner's 0.12.0~dev.1 test (D-069: Panero Text the only
viewer and editor, the Open and Save dialog like Panero itself) are on
`feature/fixes-0.12-dev2`; the owner accepted 0.12.0~dev.2. The full review
of that branch (2026-12-23, `dev/REVIEW-2026-12-0.12-dev2.md`, 182
findings) is answered (D-070), and all its fixes are in one test build,
0.12.0~dev.3 (D-071, D-072), on the same branch. Now: the owner tests that
build (page `p31-dev3`); then a short second review by a fresh agent and the
merge into `main`; what is next is in `dev/PLAN.md`, Priorities 2. The next
public release is 0.5.0 (D-073). The branch is not pushed; ask the owner first. Phase 31 was the
last phase of the master plan: after it only fixes and the release (the owner, 2026-12-22); Qt 6 waits. What
stays open for later is the short list at the top of
`dev/IMPROVEMENTS.md`.
Window tests run on Xvfb (X11), all of them with
`dev/scripts/window-suite.sh`; the `gui-wayland-*` tests check video, full
screen, the taskbar, windows coming to the front and the portal's dialog
on Wayland in a private GNOME Shell.
Every branch built in advance is integrated; the map:
`dev/ADVANCE-WORK.md`.
Writing and design rules: `dev/STYLE.md`.
Later work: `dev/IMPROVEMENTS.md`.
Machine baseline and GitHub access:
`dev/ENVIRONMENT.md`. Historical material (the original brief, completed
plans): `dev/archive/`.

## Development principles (owner, 2026-12-01, D-035)

Every plan, change and review is measured against these. When two conflict,
say so and let the owner decide.

- **Intuitive:** functions are discoverable, predictable and understandable
  without documentation.
- **Modern:** Panero feels like a contemporary desktop application, not a
  modified legacy one.
- **Responsive:** interactions feel immediate. Never block the GUI thread;
  avoid unnecessary processing, visible delays and stutter. Measure.
- **Consistent:** one design language, interaction pattern, terminology and
  architecture across Panero.
- **Reliable:** file integrity, safe operations, predictable behaviour and
  stability come before new features. Never report success before an
  operation has succeeded.
- **Maintainable:** clean, modular, understandable code over quick patches
  and unnecessary complexity. Prefer fewer well-built features.
- **Cross-distribution:** Zorin OS is the primary environment, but do not
  depend on its specific appearance or desktop behaviour.

Panero is meant to grow as an open-source project: write code and documents
so another developer or agent can continue without the chat history.

## Working rules

- Keep `dev/PLAN.md` and `dev/LOG.md` current at the end of every work
  session (and before any long-running step), so another machine or agent can
  continue without the chat history.
- Never commit credentials, tokens, private keys, or personal paths/data.
- Never touch the owner's real Krusader configuration (`~/.config/krusaderrc`,
  `~/.local/share/krusader`) or real files/Trash. Tests use temporary
  `HOME`/`XDG_*` directories.
- Do not open PRs or issues against upstream KDE/Krusader. Only the owner's
  repository (`NorbCraft/panero`) is in scope.
- GitHub account boundary (owner instruction, 2026-11-17): use the `NorbCraft`
  account only to create and work in `NorbCraft/panero` (code, branches, PRs,
  issues, Actions, releases, repo settings needed for those). Do not modify
  anything else on the account: profile, e-mails, SSH/GPG keys, tokens/apps,
  other repositories, stars/follows, organizations or account settings.
- Preserve upstream history, copyright notices and license texts. Upstream
  remote is named `upstream` (https://invent.kde.org/utilities/krusader.git).
- Commit identity for this repository is set per-repository (see
  `dev/ENVIRONMENT.md`), never globally.
- Cloud drives (the owner's real OneDrive etc.): never delete or change the
  owner's files. Tests may only copy files into a `test-panero` folder at
  the top of a drive and must delete exactly those files afterwards.
- No secrets on command lines, in environment variables or in readable
  files (D-016 R3); cloud sign-ins stay in rclone's own protected config.
- Stop only processes a test started itself (by PID); never a broad
  `pkill`/`killall` that could hit the owner's running Panero or Krusader.
- Do not touch `~/.local/share/kservices5/ServiceMenus/copy-path.desktop`
  (the owner's own). Never commit the owner's untracked notes
  `docs/prompts_history.md` and `docs/windows preview build response`.
- Linux only until the owner asks for a "Windows round"; the Windows VM
  rules are in the header of `dev/windows/vm.sh`.
- Sessions (owner, 2026-12-02): planning sessions (architecture, reviews,
  decisions) and implementation sessions (one per phase or fix round) are
  separate and each starts fresh (`/clear`). Keep `dev/PLAN.md` and
  `dev/LOG.md` current so the next session needs nothing from the chat. At
  each switch point (phase done, decision page or test build delivered,
  topic change) tell the owner and give a ready-to-paste prompt for the
  next session.
- Questions for the owner: a short list of options with one recommendation
  each (the owner likes a page or file to tick the answers in).
