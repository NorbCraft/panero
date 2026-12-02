# Work log

Append newest entries at the bottom. Each entry: date, who/what agent, what was
done, outcome, next step.

## 2026-11-17 — Claude Code (Opus 5.5) — pre-flight

- Read `START-HERE.md`, `PANERO_AGENT_PROMPT.md`, `references/REFERENCE-NOTES.md`.
- Host inspection: Zorin OS 18.1 / noble / x86_64 / Wayland GNOME. Distro
  Krusader 2.8.1 installed with a real user config (do not touch).
- Upstream tags: latest `v2.9.0` (KF6), `v2.8.1` (KF5). Noble has no KF6 dev
  packages → proposed base `v2.8.1` (D-001).
- Cloned `https://invent.kde.org/utilities/krusader.git` into
  `~/Projects/panero/panero` with remote name `upstream`
  (checked out `master` @ `fe91f0d47`; no branches created yet).
- GitHub: `NorbCraft` exists; `NorbCraft/panero` and
  `NorbCraft/panero-file-manager` return 404 publicly.
- Found missing tooling (no compiler, cmake, gh, Qt/KF dev packages), no
  passwordless sudo, no docker socket access → owner input needed.
- Created `AGENTS.md`, `CLAUDE.md`, `dev/{PLAN,LOG,DECISIONS,ENVIRONMENT,OPEN-QUESTIONS}.md`
  (not committed yet — git identity not configured).
- Next: owner answers Q1–Q7; then toolchain install, gh auth, baseline build.

## 2026-11-17 — Claude Code (Opus 5.5) — owner answers, repo restructure

- Owner answered Q1–Q7 (see `dev/OPEN-QUESTIONS.md` Resolved).
- Moved the clone so the git root is `~/Projects/panero`;
  moved `panero-handoff/` → `dev/handoff/`; redacted gmail in START-HERE copy.
- `git switch -c main v2.8.1`; deleted local `master`.
- Set per-repo identity (Norbert Szabo, GitHub no-reply e-mail).
- Confirmed v2.8.1 has no autotests (D-005); recorded D-004..D-006.
- Wrote `dev/scripts/bootstrap-host.sh` (all packages verified to have
  candidates in the configured noble/Zorin archives).
- Committed dev docs + handoff on `main` (local only; nothing pushed).
- Waiting on owner: run bootstrap script, re-login, `gh auth login`.

## 2026-11-17 — Claude Code (Opus 5.5) — GitHub access check

- Owner is logged in to GitHub in Firefox. Agent cannot use a browser session
  (no browser-control tool; reading Firefox cookies/credentials is off-limits).
- `gh` not installed yet (bootstrap script not run) → access not yet working.
- Recorded owner's account boundary rule in `AGENTS.md`.
- Waiting on owner: bootstrap script, then `gh auth login --web` (Firefox
  session makes approval a single click + one-time code).

## 2026-11-17 — Claude Code (Opus 5.5) — identity merged, commander input

- Owner asked to base on the latest Krusader; re-checked 2.9.0/master need
  KF6 (+Qt 6.7 for master), unavailable on noble. Owner chose 2.8.1 + backports
  (D-007). Backport analysis running in a background subagent (result to be
  written to dev/BACKPORTS.md).
- feature/identity: identity, coexistence (private KIO plugin dir, verified at
  runtime with distro Krusader installed), icon, settings import + test,
  rebranded strings/catalogs, handbook/man, CI. PR #1 merged (CI green).
- feature/commander-input: Panero Commander mode, CommanderGesture state
  machine + unit tests, background menu, marked-target header, Menu/Shift+F10,
  Panero colour scheme (light/dark defaults, stripes, red marks + check badge,
  blue cursor-row frame with accent bar, grey in inactive panel), no dotted
  focus rect, default window ~1280x800.
- Verified headless (Xvfb + xdotool): left click keeps marks, short right click
  toggles, hold opens native menu w/o toggling, Escape + release no double
  trigger, arrows keep marks.
- Found: katepart missing on a clean system triggers a startup warning → the
  .deb must depend on ktexteditor-katepart.

## 2026-11-17 — Claude Code (Opus 5.5) — appearance, thumbnails, sidebar, KDiff3

- Appearance: PaneroAppearance (Fusion + light/dark Panero palette following
  the GNOME colour scheme via the XDG portal, non-blocking 300 ms call without
  auto-start — an earlier QDBusInterface version stalled startup in headless
  sessions; gsettings fallback). Fixed invisible icons in dark mode: KIconThemes
  sets light Breeze as Qt's fallback theme → now set to the matching Breeze
  variant; Icon lookup prefers Breeze fallbacks over KIconLoader.
- View & Colors dialog; row height 16–48 (never clipping); compact preset.
- Thumbnails view type (QListView icon mode, KIO previews, custom tile paint).
  Verified real previews for JPEG, PNG, PDF, text.
- Toolbars per spec; job toolbar hidden by default; navigation dock (pins +
  KIO tree, follows active panel); drive label on media button.
- KDiff3: install offer via PackageKit D-Bus (enum values verified via
  PackageKitGlib GI); verified real kdiff3 launch and a real PackageKit resolve
  with kdiff3 hidden from PATH.
- Test tooling: xdotool window offsets — `xdotool getwindowgeometry` reports
  0,0 for undecorated Xvfb windows; use dev/scripts/xwin.sh.

## 2026-11-17 — Claude Code (Opus 5.5) — Debian packaging, licensing, release workflow

Branch `feature/packaging` (rebased on `main` `bfa10f64b`).

- Licensing audit with `reuse lint`, `licensecheck -r`, SPDX headers and Git
  history: added `LICENSES/FSFAP.txt` (metainfo) and
  `LICENSES/LGPL-3.0-or-later.txt` (`app/icons/icon-missing.svgz` is
  Breeze-derived per upstream commit 86115e3b6), extended `.reuse/dep5`
  (translations, Krusader artwork/data/build files, packaging) → tree is
  REUSE 3.0 compliant (891/891 files). Wrote `LICENSING.md` and
  `dev/PROVENANCE.md`; open items there (libisofs headers "From the linux
  kernel" may be GPL-2.0-only; Breeze icon status rests on a commit message;
  files without notices attributed to the project license).
- `debian/`: debhelper 13, `dh --buildsystem=cmake+ninja`, RelWithDebInfo,
  hardening, ctest via dh_auto_test, `3.0 (quilt)` (Debian revision, D-010),
  DEP-5 copyright, docs + LICENSES in `/usr/share/doc/panero`, handbook
  docbooks excluded from `dh_compress` (help:/panero), justified lintian
  overrides. Depends kio, kinit, ktexteditor-katepart, breeze-icon-theme +
  shlibs; Recommends kio-extras, kdegraphics-thumbnailers, ffmpegthumbs,
  kimageformat-plugins, kde-cli-tools, packagekit; Suggests kdiff3,
  qt5-gtk-platformtheme and krusader's archiver/tool list. No
  Conflicts/Replaces.
- `dev/scripts/build-deb.sh` (clean ubuntu:24.04 container build, lintian as
  non-root, outputs + BUILD-INFO in dist/) and `dev/scripts/test-deb.sh`
  (install, coexistence both orders, upgrade, remove/purge, KIO workers, GUI
  smoke) — both re-exec under `sg docker` when needed.
- `.github/workflows/release.yml`: tags `v*` + manual dispatch, read-only
  build job (build, ctest, lintian, container tests, `git archive` source
  archive + SOURCE-INFO.txt, licenses archive, SHA256SUMS, notes), publish
  job with `contents: write` only (`gh release create --prerelease` for
  preview versions, re-download + checksum verify). Actions pinned by SHA
  (checkout v7.0.1, upload-artifact v7.0.2, download-artifact v8.0.2).
  GitHub rewrites `~` in asset names to `.` → asset uploaded as
  `panero_0.1.0.preview.1-1_amd64.deb` (D-010).
- Results (`dev/TEST-REPORT-packaging.md`): build from commit 1f417981d,
  ctest 3/3, lintian only overridden tags, container tests PASS 83 /
  FAIL 0 / KNOWN 1 (kio_iso cannot open ISO images on noble — upstream bug,
  same in distro krusader; backport 4c85272cd + c6945e68e).
- Not done: desktop GUI install test on Zorin/VM; release notes file
  `dev/release-notes/v0.1.0-preview.1.md`; first real run of release.yml.

## 2026-11-17 (evening) — Claude Code (Opus 5.5) — packaging merged, verification

- Hit the account's usage limit once (agents and main session paused until
  20:20); resumed. The scratchpad (/tmp) had been cleared meanwhile; nothing in
  the repository was lost.
- PR #3 (appearance, thumbnails, toolbars, sidebar, KDiff3) and PR #4
  (packaging by a worktree agent: debian/, REUSE 891/891, LICENSING.md,
  PROVENANCE.md, build/test scripts, release workflow) merged.
- Backports running in a worktree agent (branch feature/backports); asked it to
  also port the kio_iso QCoreApplication fix (4c85272cd) because ISO images hang
  on noble (found by the packaging tests; distro Krusader has the same bug).
- Verified with real operations: dev/scripts/gui-fileops-test.sh 17/17 (copy,
  overwrite cancel, new folder, rename, move, trash, restore, pack/unpack,
  search). Found and fixed: Restore/Empty Trash missing for trash:/ items
  (upstream bug), empty pack type list without first-run setup.
- KDiff3 install flow in a clean container (own system bus, polkitd,
  packagekitd): allow → kdiff3 installed from the Ubuntu archive and the
  comparison resumed; deny → nothing installed, no error. Broken-sources run
  pending at time of writing.
- kde-cli-tools moved to Suggests (D-011).
- Next: merge backports; rebuild the .deb from final main; screenshots via
  dev/scripts/make-screenshots.sh; ask the owner once to install the .deb on the
  host (needs sudo) for the launcher/coexistence check; tag v0.1.0-preview.1.

## 2026-11-17 — Claude Code (Opus 5.5) — upstream backports (Phase 1b)

- Branch `feature/backports` from origin/main: 39 `Backport:` commits (one per
  upstream commit; the BookMan crash series as one set), each with
  `Upstream:` and `Original-Author:` lines. Full table, skips with reasons and
  the owner-decision list: `dev/BACKPORTS.md`.
- ISO images did not open at all on noble: kio_iso's `kdemain()` had no
  `QCoreApplication`, so the worker crashed in `SlaveBase::SlaveBase()`
  (distro Krusader too), and noble's ISO mime type `application/vnd.efi.iso`
  was not listed. Took the kdemain hunk of 4c85272cd (was on the skip list;
  taken at the coordinator's request) plus c6945e68e; verified with a genisoimage ISO via
  kioclient5 and the staged Panero (`--left=iso:/…`).
- KCrash (03fe3ae39) adds `KF5::Crash`: `libkf5crash-dev` added to
  dev/build-deps.txt, dev/scripts/bootstrap-host.sh and README. The host has
  no sudo, so the build was verified against the noble .deb extracted into the
  scratchpad (`-DKF5Crash_DIR=…`); the owner must
  `sudo apt install libkf5crash-dev` before the next local configure.
- Verified with kioclient5 against the built workers: .tar.bz2 mapping, .jar,
  reading inside a .deb, krarc on single .xz/.bz2/.lzma (crashed before),
  krarc→krarc copy error. Offscreen Panero runs with an isolated HOME:
  SIGTERM/SIGINT/SIGSEGV save panerorc; duplicate bookmarks + reloads, no crash.
- Clean rebuild: no new warnings (45 vs 47 at baseline); ctest 4/4.
- Owner decisions pending (not applied): cfae74772, 3ff36af32, 6713c4132,
  4a0d063a3+c7a4ac114, e78991813. Also note b89d6643d now shows a message when
  Enter is pressed in inline rename without changing the name.

## 2026-11-17 (night) — Claude Code (Opus 5.5) — release candidate

- PR #5 (release prep, trash/pack fixes, test tooling) and PR #6 (39 backports
  incl. kio_iso, rename-message revert, KCrash build dep, thumbnail tile fix,
  sidebar tree default "start from place", README screenshots) merged.
- KDiff3 isolated container tests: allow / deny / broken sources all as designed.
- RC .deb built in a clean container; test-deb: all scenarios pass, ISO check
  passes after correcting the test's ISO path.
- Next: tag v0.1.0-preview.1 → release workflow; verify assets/checksums; owner
  installs the .deb on the host (sudo) for the desktop launcher/coexistence check.

## 2026-11-18 — Claude Code (Opus 5.5) — v0.1.0-preview.1 published

- Tagged v0.1.0-preview.1 (13106ed09); release workflow succeeded and published
  the prerelease with .deb, source and licenses archives, SHA256SUMS.
- Verified the published assets independently (checksums, version, source commit,
  install 57/57 and coexistence 13/13 in fresh containers).
- Waiting on owner: host install with sudo for the desktop launcher/coexistence check.

## 2026-11-18 — Claude Code (Opus 5.5) — owner UI requests, v0.1.0-preview.2

- Owner requests (D-012): tree start Home / whole file system; Trash menu
  (Open / Empty); sidebar toggle at the far left, icon-only; one Details |
  Thumbnails toggle; resizable Pinned / Folders; drop folders onto Pinned.
  PR #7 merged (ctest 4/4, GUI file-ops 17/17, Xvfb checks of each control).
- Released v0.1.0-preview.2 (release workflow incl. upgrade test from preview 1);
  downloaded asset checksum verified.

## 2026-11-19 — preview 3 requests, toolbar fix, look mockups

- Owner host install of preview 2 showed the preview 1 toolbar: KXMLGUI kept the
  toolbars from the local `~/.local/share/kxmlgui5/panero/paneroui.rc` (written
  after a toolbar setting change). Owner fix: move that file away. Product fix:
  `PaneroToolBar::migrateLayout()` (app/panerotoolbar.cpp) backs it up as `.bak`,
  drops its `<ToolBar>` elements (shortcuts stay), forgets the saved toolbar style
  and window state when the layout version (gui version 32) changes.
- Owner preview 3 request list recorded in dev/PLAN.md (Phase 10).
- Toolbar (decided): main and view toolbars merged into one, icons only, 22 px,
  spacer action pushes "View & Colors" to the right; Details/Thumbnails control
  follows the toolbar icon size/style; sidebar icon back to view-list-tree.
- Prototypes for the owner's look decision (all real code, screenshots with
  dev/scripts/make-mockups.sh, styles in dev/mockups/):
  - `PANERO_DEV_STYLESHEET` (dev only) loads a style sheet at startup.
  - Panel layout "panero:modern" (app/layout.xml): drive chip + path in one row,
    totals + free space in the bottom row.
  - Settings > Show Menubar (no shortcut: Ctrl+M stays Media) + KHamburgerMenu
    button at the end of the toolbar (Breeze ☰ icon in the matching variant).
  - Sidebar button action with style "icon" or "header" (Panero Appearance /
    Sidebar Button): the header spans the sidebar width ("Places «" / "»").
  - ListPanelFrame exposes an `active` property for style sheets.
- Safety: dev scripts no longer use broad `pkill -x panero` / gnome-text-edit
  (would hit the owner's real instance now that Panero is installed).
- Mockup page for the owner (private artifact):
  https://claude.ai/artifact/CbNEyX8fJkTx7V4bwPV1bF — decisions S1/S2 and A/B/C.
- Next: owner decision → plan update → implement the rest of Phase 10.

## 2026-11-19 (evening) — preview 3 implementation

- Owner decisions (D-013): sidebar button S1 at double width, look B with the ☰
  menu button, no "Opens in" label.
- Implemented all Phase 10 items (see dev/PLAN.md); notable findings:
  - "Start at Home" was unreliable because upstream's start-from-place uses the
    closest KDE place (Documents, Downloads, ... are places). Now
    PaneroPaths::homeOrDriveRoot (unit-tested).
  - KXMLGUI keeps an older local file's toolbars even when they were stripped;
    the migration now rebuilds the local paneroui.rc from the installed one and
    keeps only ActionProperties (shortcuts). Tested with a preview 1 file plus a
    custom shortcut.
  - Global style sheet: toolbar toggles needed an explicit :checked style.
  - Ctrl+M is upstream's Media shortcut: Show Menubar has no shortcut.
  - System Qt highlight on the owner's Zorin session (no Qt platform theme) is
    Fusion's #308cc6 — the default accent ("Krusader colour").
- Interactive checks under Xvfb (short /tmp runtime dir: long XDG_RUNTIME_DIR
  paths break KIO worker sockets): Space size, tree unfold/fold, Home root in
  ~/Documents/Invoices, pin highlight, zoom + toggle, menu button, dialog
  options, Panero look off, layout migration.
- ctest 5/5, GUI file-ops 17/17 (Trash menu coordinates updated).
- Released v0.1.0-preview.3 (PR #8 merged, tag on ba2685226, release run
  44598245833); assets verified (checksums, version, source commit). The .deb
  was copied to the owner's ~/Downloads for installation.

## 2026-11-20 — preview 4 proposals

- Owner request list recorded in dev/PLAN.md (Phase 11).
- Prototypes (real code, kept): hold indicator (app/Panel/PanelView/
  paneroholdindicator.*, Look&Feel / Hold Indicator = pie|ring|bar|none,
  PANERO_DEV_HOLD_FREEZE for screenshots), Panero Appearance / Icon Theme
  (system or a chosen theme, -Dark variant in dark mode), symbolic icon
  recolouring (PaneroAppearance::symbolicIcon) for the gear (emblem-system-
  symbolic) and the menu button (open-menu-symbolic).
- Finding: live light/dark switch leaves missing toolbar icons and white list
  bases -> restart prompt planned.
- Cloud research: dev/CLOUD-RESEARCH.md.
- Proposal page (private artifact): https://claude.ai/artifact/4ZhX9vcCC9vc657gKXKhcL
  Decisions H (hold), N (settings name), I (icons), C (cloud), R1–R12.
- Next: owner decisions -> plan -> implement all Phase 11 items -> preview 4.

## 2026-11-20 (evening) — preview 4 implementation

- Owner decisions D-014. Implemented Phase 11 (see PLAN). Cloud backend built
  by a helper agent in a worktree (app/Cloud, commit d7985a979 after
  cherry-pick), integrated into the sidebar by me.
- Findings: F9 failed because konsole is the default terminal; the new-tab
  error came from an empty URL reaching PaneroPaths (preview 3 regression);
  F7 focus stayed on a clicked F-key button; KIO progress windows appear
  because no KUiServer runs on GNOME (now HideProgressInfo + panel row).
- Live light/dark switch is unreliable -> restart prompt; restart waits for the
  old process (single-instance safe). Verified under Xvfb.
- Folder colours: recoloured copies of the provider theme's folder icons in a
  generated theme under ~/.cache/panero/icon-themes (PNG pixel / SVG hex
  recolouring, sizes up to 256 px). Panero Line: Lucide 0.460.0 (ISC), installed
  to /usr/share/panero/icons, layered via a generated index.theme.
- Tests: ctest 6/6, GUI file-ops 17/17 (context menu navigation updated for
  Copy Path), interactive checks listed in the release notes.
- Released v0.1.0-preview.4 (PR #9, tag on b0e89cc95, run 44802311531); assets verified; .deb copied to ~/Downloads.

## 2026-11-21 — main back at preview 4; cloud security audit

- Owner was not happy with another agent's work on main. main/origin/main are
  at 62d024dd9 ("dev: preview 4 released and verified"); that agent's commit
  467b264f5 ("Use read-only desktop cloud mounts on Linux") is kept on the
  local branch experiment/linux-desktop-cloud (not pushed, not merged).
  experiment/windows (Windows preview) stays in its worktree, not merged.
- Owner request: audit the rclone cloud sign-in before signing in with real
  accounts (rclone version and distro patches, OAuth permissions/callbacks,
  credential storage, logs/argv exposure, provider-side revocation, encrypted
  config + keyring, pCloud CVE-2026-116194); recommendations first.
- Audit: dev/CLOUD-SECURITY-AUDIT.md. Main points: noble's rclone 1.60.1 is
  affected by CVE-2026-116194 (pCloud OAuth CSRF, fixed upstream in 1.75.2;
  confirmed on cve.org and in the 1.60.1 source) and other 2026 advisories;
  tokens/passwords are plain text in ~/.config/rclone/rclone.conf; MEGA/WebDAV
  obscured passwords appear in world-readable /proc/<pid>/cmdline; "Remove"
  does not revoke the token; the VFS cache keeps file contents after removal;
  Ubuntu disables rclone's mega backend.
- Recommendations R1–R9 (pinned rclone 1.76.0 in the .deb, Panero-owned
  encrypted config unlocked through the keyring via --password-command, no
  secrets in argv, hardened sign-in, real revocation, cache/log hygiene, drop
  guided MEGA) plus R10 offline files ("Files On-Demand"-style, owner request).
- Next: owner decisions on the recommendations, then implementation and tests
  with disposable accounts created by the owner.

## 2026-11-21 (afternoon) — preview 5: safe cloud sign-in (R1–R10)

- Owner: "implement all the requirements, from R1 to R10 and create a new
  preview", then re-inspect and say whether signing in to OneDrive is safe.
  Unanswered choices taken as recommended: rclone bundled in the .deb, MEGA
  removed from the guided list, offline copies deleted on sign-out by default
  (setting per cloud). D-016.
- rclone 1.76.0 pinned: SHA256SUMS signature checked (key FBF737EC…54FA, as on
  rclone.org/release_signing and keyserver.ubuntu.com), equal to GitHub's asset
  digests. Verified against 1.76.0: CVE-2026-116194 fixed (stateless callback ->
  400 and sign-in aborted; foreign pCloud host -> "invalid hostname").
- New code in app/Cloud: panerosecretstore (Secret Service over QtDBus, no new
  library, works without sudo), panerorclone (runner, encrypted store),
  panerocloudkey (helper), panerocloudrevoke (revocation + account identity),
  panerocloudsetup (WebDAV via stdin, import, port checks), panerooffline +
  dialog (offline files). Panel integration: badges, redirect, context menu.
- Tests: panerocloudtest 41 unit tests; panerocloudsecuritytest 15 tests via
  dev/scripts/cloud-security-test.sh (private dbus-run-session + gnome-keyring,
  temp HOME; never the owner's keyring), incl. a /proc scanner with positive
  control, at-rest scan, local WebDAV server, pCloud CSRF regression, mount,
  offline sync, repair, import. CI runs it on every push.
- Independent review (subagent, fresh eyes): no account-takeover path; fixed
  1 high (automatic --resync could overwrite local edits), 2 medium (cache with
  pending uploads deleted; offline folder/settings reused by a new account of
  the same name) and 5 low items; added account-identity confirmation after
  sign-in against a leaked OAuth state on multi-user machines.
- Package: 27.5 MB .deb (rclone 85 MB uncompressed), lintian clean (no E/W),
  test-deb checks the installed rclone is byte-identical to the pinned release.
- Re-review: 2 new medium issues (use-after-free in the upload wait, deletion
  of a folder kept from an earlier account) and 1 gap (plain resync after a
  broken first download) fixed; OneDrive account check shows the account id.
- CI fix: cloud-security-test.sh returned 1 from its cleanup trap.
- Released v0.1.0-preview.5: PR #10, tag on 9efc0eb7f, release run
  44899039001; assets verified (SHA256SUMS, rclone byte-identical to upstream
  1.76.0, licenses archive with rclone); .deb copied to ~/Downloads.
- Re-audit summary: dev/CLOUD-SECURITY-AUDIT.md section 6.

## 2026-11-21 (evening) — preview 6: OneDrive sign-in fix, provider icons

- Owner report: OneDrive sign-in in preview 5 stays at "Waiting for the
  sign-in to finish" after the browser showed rclone's "Success"; the sign-in
  link then fails (helper closed). Asked for real Google Drive / OneDrive icons
  if a fix is needed.
- Cause (reproduced with rclone 1.76 and a fake OAuth server): after the token,
  `config create` answers rclone's own questions with defaults; when OneDrive's
  drive listing fails, the backend returns ConfigError("choose_type") and rclone
  loops forever, printing the error to stdout, which Panero discarded. Likely
  trigger for a real account: OneDrive not provisioned yet, or a Graph error.
- Also found: `disable_site_permission=true` makes rclone replace access_scopes
  by Files.*.All (onedrive.go makeOauthConfig), so preview 5 asked for more
  than the dialog said. Removed.
- Fix: SetupOutputWatcher reads rclone's stdout (failure lines only, buffer
  wiped), stops after a repeated failure and shows the redacted message + a
  OneDrive hint; 3-minute limit after "Got code"; status "Signed in. Finishing
  the setup..."; ensureOneDriveMainDrive (/me/drive) after setup.
- Icons: own SVG drawings of the Google Drive and OneDrive marks
  (app/Cloud/icons, Qt resource), used in Add Cloud and the sidebar.
- Tests: new oauthSetupFinishesOrStops (fake OAuth server + fake browser:
  Drive completes, OneDrive loop detected); 42 unit / 16 security tests pass.
- Owner: keep the icons of the other clouds; only Google Drive and OneDrive
  change (sidebar keeps Panero's folder-cloud icon for the rest).
- Released v0.1.0-preview.6: PR #11, tag on 3e1b45dd9; assets verified
  (SHA256SUMS, bundled rclone unchanged 1.76.0); .deb copied to ~/Downloads.

## 2026-11-22 — preview 7: OneDrive "ObjectHandle is Invalid"

- Owner's preview 6 test showed the real error: after sign-in, rclone's wizard
  picked the first drive from /me/drives ("b!…") and GET /drives/{id}/root
  failed with 400 invalidRequest "ObjectHandle is Invalid". Known Microsoft
  change for some personal accounts (forum.rclone.org/t/54170: /me/drive works,
  set the drive id manually).
- Verified with rclone 1.76 + fake OAuth: the token is already in the config
  when the drive step loops, and `config update <r> drive_id=… drive_type=…
  config_refresh_token=false --non-interactive` stores values without running
  the wizard. Preview 6's ensureOneDriveMainDrive used a plain `config update`
  (would loop): fixed via PaneroCloudRevoke::setOneDriveDrive.
- SignInDialog: a stuck OneDrive setup after "Got code" is handed back for
  recovery (main drive from /me/drive), else revoke + delete with both errors.
- Tests: 42 unit, 16 security (new: drive set without loop after the stuck
  setup).
- Released v0.1.0-preview.7: PR #12, tag on 9775192b8; assets verified;
  .deb copied to ~/Downloads.

## 2026-11-22 (midday) — preview 8: fast cloud browsing, offline per file

- Owner: browsing is laggy; wants Make Available Offline / Free Up Space for
  files and folders, explanation of 0 B Google files, a progress window after
  adding a drive. Tests allowed only in <drive>:test-panero, files removed after.
- Measured (read-only, live mounts): Google root 8.6 s first / 0.45 s again,
  statfs 0.3 s each; fresh rclone listing 0.7 s. Panero on a temp read-only
  mount opened 48 files (QMimeDatabase content sniffing) per listing -> each
  open starts a download in --vfs-cache-mode full.
- Fixes: extension-only MIME on cloud/gvfs paths (app/FileSystem/
  paneroslowpaths), cached async free space, prefetch of the next level,
  --dir-cache-time 1h + --poll-interval 30s for notifying backends (5m others),
  --vfs-fast-fingerprint, Ctrl+R -> SIGHUP flush, badge state cache.
  After: 0 file opens while listing.
- 0 B Google files: native Docs/Sheets/Slides (rclone "Limitations of Google
  Docs": size unknown, unreadable via mount). Now opened in the browser
  (lsjson --metadata content-type + ID), Save a Copy via rclone copyto.
- Offline per file/folder: Make Available Offline (background read through
  the mount into the VFS cache, progress), Free Up Space (remove non-dirty cache
  files; rclone re-downloads, vfscache item.open checks existence).
- Progress windows: Add Cloud setup steps, "Connecting to ..." on mount;
  PaneroRclone::run keeps the GUI painted.
- Real-drive test (GoogleDrive + OneDrive, test-panero only): upload, free-up,
  identical read-back; cleaned up without trash; folder removed.
- rclone warns: the shared Google Drive client id is being retired during 2026
  -> owner decision needed (own client id).
- Released v0.1.0-preview.8: PR #13, tag on 36b51f366; assets verified; .deb copied to ~/Downloads.

## 2026-11-22 (afternoon) — preview 9: smooth cloud browsing

- Owner: still slower than OneDrive on Windows; never freeze; folder badge;
  rename clouds; navigation must not leave the cloud's top folder.
- Checked rclone 1.76 (vfs/dir.go): readDirTree walks without holding the
  directory lock, so a background recursive refresh does not block browsing;
  vfs/refresh dir=X forces a re-read (tested on a local mount); rc methods
  need auth -> random user/pass via RCLONE_RC_USER/PASS environment, socket in
  the 0700 mount base folder.
- Measured read-only on the owner's drives (separate --read-only mount with
  the new flags, own cache in the scratch folder, removed afterwards):
  Google Drive (7 folders, 240 items) whole tree 33 s, single folder 17–35 s:
  rclone -vv shows Google 403 "Quota exceeded ... rateLimitExceeded" for
  rclone's shared client id -> root cause of the Google slowness; own client
  id support added. OneDrive: recursive refresh failed on "Personal Vault"
  (ObjectHandle is Invalid) -> read per top folder (4.7 s, 1 of 9 failed).
  After warm-up, walking every folder: 6 ms (GD) / 6 ms (OD, vault excluded).
- Implemented: async cloud listing (DefaultFileSystem::refreshSlow), shown
  folder revalidation, parallel prefetch, rc client (app/Cloud/panerorcclient),
  folder badges (PaneroCloudUtils::folderCacheState), places + isCloudRoot,
  media button shows the drive name, tree root without QStorageInfo (statfs),
  Rename..., own Google client id (Add Cloud + sidebar), D-017.
- Bugs found while testing: rclone wants recursive="true" as a string; the
  test dialog check failed because KIOFileWidgets in the Cloud library turns
  on KDE's automatic accelerators ("&Read-only") - test made tolerant.
- First version passed rc credentials / client secret through environment
  variables; the security test's process scanner flagged it (D-016 R3) ->
  htpasswd hash file and secret only via rclone rcd socket.
- Tests: ctest 7/7 (46 cloud unit tests), security suite 16/16, new GUI test
  dev/scripts/gui-cloud-test.sh (Xvfb, stand-in alias drive): path bar,
  no "..", Up stops, Rename, folder badge - all as expected (screenshots
  build/cloud-shots, not committed).
- Released v0.1.0-preview.9: PR #14, tag on ef284a136, release run 45028537532;
  assets verified (SHA256SUMS); .deb copied to ~/Downloads.

## 2026-11-22 — Preview 10: cloud freeze

- Owner: Panero froze, force quit. Journal: Evince opened three PDFs from
  OneDrive (16:45:06–16:45:29), a second Panero start at 16:45:59 (window
  already unresponsive), scope killed 16:46:51. rclone stderr is only kept in
  memory, no coredump (SIGKILL); OneDrive mount left "Transport endpoint is
  not connected" (Panero lazily unmounts it at the next mount). BambuStudio
  messages in the same journal stream belong to VS Code's scope.
- Cleaned my own leftovers from the preview 9 GUI test: a dead TestDrive
  mount under build/dev-cloud and six at-spi dbus-daemons (gui-cloud-test.sh
  now kills its accessibility bus).
- Stopped-rclone hunt (scratch script, now dev/scripts/gui-cloud-freeze-test.sh):
  "up" froze in chdir (ListPanelFunc::doRefresh -> QDir::setCurrent); after
  that fix the sidebar repaint froze in KFileItem::iconName (KDirModel).
- A fully stopped rclone never finishes a listing, so code after a listing
  (startWatching) is invisible to that hunt -> strace -f -b execve -k of a
  normal session (-b execve: a traced setuid fusermount3 cannot mount).
  163 GUI-thread accesses: FileItem::getMime reading .directory per folder
  (panel icons, status bar), tree KDirLister (realpath, KDirWatch inotify,
  KFileSystemType statfs, .hidden), context menu.
- Fixed (D-018); 5 accesses left. Revalidation no longer forces vfs/refresh
  on polling providers (rclone holds the folder lock during the listing).
- Tests: ctest 7/7, security 16/16, gui-cloud-test 2/2, freeze test passed.
- Released v0.1.0-preview.10: PR #15 (CI green), tag on 1099ea025, release
  run 45044078622; SHA256SUMS verified, Version 0.1.0~preview.10-1; .deb
  copied to ~/Downloads.

## 2026-11-22 — Preview 11 planning

- Owner plan: remove legacy sidebar, cloud selection, drive buttons, TC-like
  Multi-Rename (Ctrl+M), Windows version up to date, duplicate Copy path.
- Done on feature/preview11 (not released): per-panel sidebar unreachable
  (button, Alt+Down, restore); cloud highlight follows the active panel
  (GUI test screenshots 09/10).
- Facts gathered: Krusader's HideSquashFS is off by default (snaps listed);
  KRename 5.0.2 (Ubuntu, not installed) features read from its binary (no
  handbook shipped, docs.kde.org pages 404); experiment/windows is 21 ahead,
  27 behind main; Windows CI screenshot shows "?" + grey close (dialog flags).
- Waiting for the owner's decisions before implementing the rest.
- Owner decisions (D-019): all recommendations; plus sort arrow ^/v.
- Done on feature/preview11: sort arrow drawn by KrStyleProxy (Fusion/Breeze
  drew v for ascending, Windows ^); Copy Path duplicates hidden; Ctrl+M =
  Multi-Rename, Alt+F1/F2 = drive lists (GNOME binds Alt+F1 panel-main-menu
  and Alt+F2 panel-run-dialog on this desktop: they reach Panero only when
  freed); drive buttons (no file access in the GUI thread, mountinfo
  notifier, Solid); Multi-Rename (TC rules, KIO renames, swap-safe plan,
  rollback on error, undo, presets). Tests: 9 suites incl. panerodrivestest
  and paneromultirenametest (2 real bugs found: literal brackets, plain
  replace doubled backslashes); gui-rename-test.sh rename+undo on disk.
- Windows merge running in a separate worktree (feature/windows-main).
- Windows merge done by a helper session on feature/windows-main (CI
  45059382401 Windows, 45059382411 Linux, both green); fast-forwarded
  feature/preview11 to it; local ctest 9/9. Fixed my drive bar building
  QIcons in a worker thread on Windows; AA_DisableWindowContextHelpButton on
  Windows. Open: the owner's "right panel without outline" was not
  reproduced on the runner (fixed what differed: 0 px to the window edge).
- Released v0.1.0-preview.11: PR #16 (Linux + Windows checks green), tag on
  6e82a2bfe, release run 45061474829; assets .deb, Windows ZIP, source,
  licenses; SHA256SUMS verified; .deb and ZIP copied to ~/Downloads.

## 2026-11-23 — Preview 12

- Drive bar label option and Network button (f3d4f49fa); Win11 icon theme
  for Linux (26532ddcc; grey outlined folders at panel sizes fixed by linking
  places/devices and inode-directory to the coloured artwork).
- Windows helper (feature/preview12-windows, d33ba1f4e): icons, no hydration,
  Cloud section, installer; Windows run 45161131550 and CI 45161110498 green.
  Merged into feature/preview12 (f66d0a8e2). Screenshots reviewed.
- Explorer menu not done; moved to preview 13 (D-021), helper started on
  feature/explorer-menu.
- Version bumped to 0.1.0-preview.12; release notes written.
- Explorer menu helper finished early (feature/explorer-menu, 7081d0aec);
  merged into preview 12 (D-021 superseded). Package: icon files were
  executable (lintian), fixed in fetch-win11-icons.sh; test-deb accepts the
  compressed licence; .deb lintian-clean, test-deb 96 checks incl. upgrade
  from preview 11.
- Released v0.1.0-preview.12: PR #18 merged (e98c4f8b7), tag pushed, release
  run 45177457275 green (Windows build + GUI test, .deb build + test-deb,
  publish). Assets: .deb, Windows ZIP, setup.exe, source, licences;
  SHA256SUMS verified after download.

## 2026-11-23 — Preview 13 planning

- Owner feedback after preview 12 (drag & drop, Windows cloud, drive
  right-click, icons, selection, app icon, splitter, back/forward, menu
  choice, viewer, colours, thumbnails, copy progress, Windows workflow,
  ideas, settings). Causes found:
  - Drag & drop: Firefox is a Flatpak (filesystem=xdg-download only); Qt 5
    drags pass plain paths, GTK file managers use the document portal
    (application/vnd.portal.filetransfer). Fix: offer the portal key too.
  - Windows Cloud section hidden: preview 11 Quick Settings wrote
    "Show Cloud=false" (hidden checkbox, default false on Windows).
  - OneDrive ticks on all folders: stateFromAttributes treats folders
    without flags as Available; use PKEY_StorageProviderState instead.
  - Special folder icons: only KDirModel (tree) maps XDG user dirs.
  - Folder colour recolours the active theme's folders (Win11 shape kept);
    a previously chosen colour persists across icon theme changes.
- Proposal page with 12 decisions given to the owner (private artifact):
  https://claude.ai/artifact/P3K5pkJobatqem4De4Uyoc. Waiting for decisions.

## 2026-11-23/24 — Preview 13 implementation (branch feature/preview13)

- Owner decisions recorded as D-022. VM set up: OpenSSH (host-only firewall
  rule, key auth), MSYS2 + pinned KF5, Python 3.12 + pywinauto, Inno Setup;
  GUI runs on the VM desktop via a scheduled task (/it) — dev/windows/vm.sh.
  The CI GUI test is not VM-safe (renames C:\msys64, real profile, Recycle
  Bin, fake sync root): VM mode is being added by a helper.
- Owner findings: "krarc:/ does not exist" (folder tree root inside an
  archive) fixed; parentless dialogs reparented to the main window on Polish
  (centred; Wayland transient). gui-dialog-test.sh (fails on the old code).
- Drag & drop: FileTransfer portal key (paneroportaldrag), verified that the
  Flatpak Firefox sandbox reads a file through the key while the plain path
  is "not found" there.
- Done by the main session: special folder icons, Windows Show Cloud
  migration, Linux drive menu, 50/50 double-click, Back/Forward, bigger icon
  (+ .ico), even thumbnail frame, startup (KMountMan allDevices/Block scans
  removed), thumbnails on cloud drives off, cloud listing cache, context
  menu freeze on cloud files (KFileItemListProperties stat).
- Four helpers in worktrees: p13-windows, p13-quickview, p13-jobs,
  p13-settings. All stopped at the 5-hour usage limit and were resumed.

## 2026-11-24/25 — Preview 13 integration

- Helpers stopped twice at the usage limit; their branches were merged by
  the main session (conflicts: kractions includes, autotests CMake, the old
  Quick Settings dialog deleted by p13-settings while p13-windows edited
  it — the right-click choice lives in panerosettings/paneroquicksettings,
  same key Look&Feel/Explorer Menu). Toolbar layout version 34.
- Linux: 14 suites, 87/87 window checks (gui-fileops-test opened the Trash
  by toolbar position, which became Unpack: now via the location bar).
- Windows VM: build + 11 suites (qt5-multimedia added to the VM). VM GUI
  runs failed: Panero's windows stay behind the owner's foreground app
  (Firefox) — a task-started process cannot take the foreground. Added
  dev/windows/fgguard.py (PANERO_VM_GUARD=1): input only while Panero is in
  front, else the test stops; nothing reached Firefox. The focused tests
  (quickview, jobs) now also run on the GitHub runner after gui-test.py.
- GitHub runner: Quick View test and jobs test pass, installer passes;
  gui-test.py's p13 checks failed already on feature/p13-windows: packing
  (UIA select() did not change QComboBox; archive jobs passed "/C:/..."
  paths to tar.exe) and Quick Settings checks (old dialog) — fixed.
- Package: lintian clean, 96 checks incl. upgrade from preview 12
  (knotifications5/panero.notifyrc allowed).
- Released v0.1.0-preview.13: PR #20 merged (3c882dd80), tag pushed,
  release run 45587307079 green after one re-run of the Windows GUI job
  ("Ctrl+Q opens Quick View" checked after 1 s on a slow runner; the test now
  waits up to 6 s). Assets: .deb, Windows ZIP, setup.exe, source, licences;
  SHA256SUMS verified after download. The image viewer continues on
  `feature/image-viewer` (D-023; next versions 0.2.0 / 0.3.0).

## 2026-11-28 — 0.1.1 planned (D-024)

- Owner's list after preview 13 checked; decision page answered → D-024.
  Causes: cloud folder reopened before the drive reconnects; path bar
  "Navigator Full Path" off; tab bar and "+" hidden with one tab;
  active-panel outline is the QSS ":focus" rule (gone when the window is
  inactive — reproduced). Drag & drop: the FileTransfer portal works for
  local files and for files on an rclone FUSE mount (also under
  /run/user/1000, tested with Zen's sandbox), yet the owner's OneDrive drop
  reached Zen only as text/x-moz-url → Panero's synchronous AddFiles (5 s
  timeout in the GUI thread) or the "service registered" check most likely
  skipped the key. Papirus trimmed (2 themes, 3 contexts, ≤64 px): ≈ 1.6 MB
  compressed, ≈ 28 MB installed. Linux only from now on.

## 2026-11-28/29 — 0.1.1 helpers done, handoff

- feature/0.1.1-look, -panel, -help finished and pushed (Linux CI green;
  panel and help also Windows CI green). The look helper stopped at the
  usage limit before its final package build; its last uncommitted change
  (gui-dialog-test drive button below the tabs) committed by the main
  session. Not merged yet.
- Owner asked to stop the parallel helpers (usage limit reached twice) and
  continue with another model: step-by-step plan in
  dev/handoff/NEXT-STEPS-0.1.1.md (merge, conflicts, the owner's new
  "delete defaults to Cancel" fix, tests, test .deb, release, viewer, open
  questions).
- Owner's answers → D-025: no apt repository, keep plan/image-viewer,
  Windows stays at preview 13 (release.yml to skip Windows for 0.1.1),
  Delete + Enter must move the file to the Trash (Krusader's default; to be
  checked by a window test).

## 2026-11-29 — 0.1.1 step 1: helper integration

- Verified the NorbCraft login, origin, and all three live helper branch
  tips. The tracked worktree was clean. Merged look, panel, then help,
  preserving their features in the user guide, icon map, toolbar and tests.
  KXMLGUI and its migration now both use layout version 36.
- Audited the GUI scripts for What's New. Seeded profiles record the build
  version, the look/settings/panel/qt5ct scripts suppress the dialog, and
  the help script still exercises it. Test cleanup now targets its own
  process IDs. The qt5ct wrapper preserves the test's Docker exit status.
- All GUI shell scripts passed syntax checks. Verified the merged XML's
  version, Quick View separator, Help menu and import/export actions.
  Merged GUI behavior, including the top tabs in one-panel mode, is
  pending the Linux test round.
- Host prerequisites: Docker and FUSE are available on the Zorin host.
  The default sandbox cannot reach GitHub or Docker and hides /dev/fuse.

## 2026-11-29 — 0.1.1 step 2: Trash confirmation

- The first build was interrupted. Resumed it with the checksum-pinned
  assets and staged the app. Linux CI passed on the merge (run 46243479070).
- Added isolated image cases for Delete then Enter in Details and
  Thumbnails, checking the source is gone and the Trash file has the
  original contents. Both reproduced the bug: the KDE warning focused
  Cancel under Fusion. The fix keeps the standard KDE warning and sets
  “Move to Trash” explicitly as the default and keyboard focus.
- Retested successfully in both views. The original images arrived intact
  in the isolated Trash and disappeared from their panels. Shift+Del asked
  before deleting and left the Trash untouched. Verified tabs above the
  path bar in the one-panel screenshot. The panel test resets the name
  order before scenarios that select files by row.

## 2026-11-29 — 0.1.1 step 3: Linux verification started

- The panel screenshot showed the stock Quick View icon when the toolbar
  used desktop icons. The bundled eye and other-panel artwork now have a
  light/dark fallback in the existing icon loader for that configuration.
- Running the staged GUI checks under Xvfb and the cloud security suite
  with an isolated keyring. The qt5ct script takes a .deb, so it will run
  against the exact Step 4 package before the package is handed over.
- The host CMake build lacks the optional development packages for
  Poppler, Qt Multimedia and KF5 Syntax Highlighting. Its Quick View
  run verified PDF and WAV file-information fallbacks. The package build
  installs those development packages, so Quick View will be retested
  against the extracted package to exercise the PDF and media pages.
- Staged Linux results so far: 17/17 CTest suites. Xvfb passed Quick
  View (29), File Operations (17), Jobs (15), Dialogs (4), Rename (2),
  Cloud (2), Cloud Restart (4), Look (24), Panel (63), and Help (34).
  The cloud freeze test passed with rclone paused, and the cloud security
  suite passed 16 checks with no skips.
- Fixed two GUI test assumptions found on the first run. Settings now goes
  through the one-panel page in the first-start assistant and focuses windows
  without a window manager. Help now dismisses the export confirmation before
  importing and checks that Panero relaunches with a different PID.
- The final Settings run passed 17/17. The staged Xvfb total was 212
  checks, including the freeze check, with no failures. The earlier
  merge and Trash commits both passed Linux CI (46243479070 and
  46245067574).
- Linux CI also passed on the candidate source c5f831480 (46247248989).

## 2026-11-29 — 0.1.1 step 4: candidate build started

- Build amd64 from the committed tree in a clean Ubuntu 24.04 container,
  keeping the application version bump for the release step. The handoff
  now shows the scripts' actual `--version`, `--deb` and `--old-deb` flags.
  The package checks will cover upgrade from preview 13. The candidate
  will go to Downloads after the package and qt5ct checks.

## 2026-11-29 — 0.1.1 step 4: candidate ready for manual testing

- The Ubuntu 24.04 amd64 build from c5f831480 passed 16/16 CTest suites.
  The host's additional AppStream test also passed, and the clean
  install separately passed desktop entry and AppStream validation.
  Lintian reported no errors or warnings with the repository overrides.
- The package passed 113 clean-container checks with no failures or
  skips. These covered install, coexistence with Krusader in both
  orders, upgrade from preview 13 with configuration preserved, removal
  and purge. The standalone qt5ct test passed 3/3. Quick View passed
  29/29 against the extracted package, including its PDF and WAV pages.
- Copied `panero_0.1.1~test.1-1_amd64.deb` to Downloads and verified
  byte-for-byte equality. SHA-256
  `35def80d82fda371c9e91c5bf3d10df1fef87afd13f8f3ca924cb402a9c09108`.
  The app version string still shows preview 13 until step 5.
- Waiting for the owner's manual tests and approval, especially OneDrive
  drag and drop into Zen. Release work resumes after that checkpoint.

## 2026-11-29 — 0.1.1 step 5: release authorized

- The owner reported that the drop worked for them and asked to publish
  0.1.1. The accompanying Zen diagnostic shows `text/x-moz-url` and
  `files: 0`. This confirms URL delivery. A readable file drop in that
  scenario remains unverified, so the diagnostic page is retained.
- Prepared stable application and Debian versions (0.1.1 and 0.1.1-1),
  AppStream metadata, What's New and Linux release notes. The release
  workflow skips Windows for tag pushes. A build-only dispatch can
  validate the selected ref before creating the release tag.

## 2026-11-29 — Panero 0.1.1 published

- Build-only run 46252935460 passed with Windows skipped. Both Linux
  checks on PR #22 passed. The merge commit 5cb5abcab was tagged v0.1.1.
- Tagged run 46254404038 built and tested the stable Ubuntu 24.04 package.
  GitHub skipped the publish job because it inherited a skipped Windows
  dependency. Published the same tagged artifacts with `gh release create`
  after verifying the checksums, package metadata and source commit.
  The workflow now checks the Linux build result explicitly and permits a
  skipped Windows job.
- Downloaded all four assets from the published release and verified the
  checksums again. Copied `panero_0.1.1-1_amd64.deb` to Downloads and
  compared it byte for byte. SHA-256
  `4324fdd76dab00efb2374c9baaf107a64bbeef7f46ab5079132655b1f13b160e`.
  Release: https://github.com/NorbCraft/panero/releases/tag/v0.1.1

## 2026-11-29 — Default Papirus folder colour for future releases

- The owner chose Papirus with yellow folders (D-026). The packaging script
  now uses Papirus' yellow artwork in both variants. The regular 16 px
  folder uses its supplied yellow variant, including at @2x. Theme and
  custom-colour settings still use the existing configuration.
- Verified the pinned archive, yellow folder aliases at all shipped sizes
  in both themes, the Home alias, and the absence of broken links.

## 2026-11-29 — Image Viewer M0 foundation

- Brought the 0.1.1 release baseline onto `feature/image-viewer`. The new
  image module shares its canvas with Quick View and decodes on workers.
  The current image is queued before its neighbours. Older selections
  discard their remaining work and ignore an in-flight result.
- The decoder applies EXIF orientation and converts embedded profiles to
  sRGB for display. Qt 5 lacks the planned allocation-limit API, so the
  decoder checks the declared dimensions before reading pixels. Recognized
  cloud paths, including symlink targets, require an explicit load.
- Verified against an isolated copy of the tagged Linux source.
  CTest passed 18/18, including all eight EXIF orientations, the size
  guard, explicit remote reads and stale selections. Quick View passed
  29/29. The Xvfb harness decoded 499 synthetic fixtures and rejected
  the deliberately truncated JPEG, with a longest GUI timer gap of
  6.70 ms in that run. The repeatable test saves a screenshot in build/.

## 2026-11-29 — Image Viewer M1 panel integration

- Added the first read-only viewer window. Double-click, Enter and F3
  open supported local images in the panel's current sort and filter
  order. The window has a bounded thumbnail cache, zoom, full screen
  and the approved teal icon. Closing restores the source panel cursor.
  The create-time Wayland app ID and X11 window class are set separately.
- The isolated build passed the initial Xvfb checks for both panels,
  Quick View enabled, filtered browsing, keyboard wrap, full screen,
  cursor return and the distinct X11 window class.
- M1 remains in progress. Multi-frame decoding, touch gestures, the
  remaining panel return cases and the live Wayland taskbar check still
  need work. Marks and Trash remain M2.

## 2026-11-29 — Linux 0.1.2 test build

- The owner reported that the cloud panel opens after restart but its folder
  tree is missing. They asked for drive-button size and text in the right-click
  menu and for full-document PDF preview.
- Prepare a test package from the 0.1.1 release baseline with the yellow
  Papirus default. Keep the in-progress image viewer on its feature branch.
- The owner subsequently chose blue and asked to keep the icon designs.
  The package will use blue in light and dark at every folder icon size.
  Quick View stays on the right from either panel (D-028).
- Reproduced an empty tree with the old build by restoring a disconnected
  rclone alias from the saved tab configuration. The corrected build loaded
  the tree and opened a sibling folder from it (5/5).
- The first host CTest run found two assertions for the old Papirus cache
  name, plus AppStream URL and KIO socket errors in the restricted session.
  Updated the assertions and ran in an isolated D-Bus session with a short
  runtime path. All 17 host suites passed. The package build will also
  exercise Poppler, which the host development build lacks.
- The first package passed all 16 container suites and rendered all three
  pages of a mixed-orientation PDF in Xvfb. The layout test exposed a
  separate issue when closing Quick View in one-panel mode. The hidden
  panel reported a size of zero, which made it collapse on restoration.
  Save and restore the splitter's full state to preserve the hidden side.
- The staged fix kept Quick View on the right in two-panel, one-panel
  and vertical layouts. The drive-menu test also verified both bars and
  saved settings using clicks on the submenu choices. Rebuild the
  candidate as `0.1.2~test.2-1` with the splitter correction.
- The cloud freeze test completed without a main-thread FUSE wait. An
  initial panel suite lost its Xvfb display at restart. A fresh run on the
  corrected staged build passed all 63 checks. The PDF and splitter
  changes are also on `feature/image-viewer` (merge 5a7dbd46c).
- Built `0.1.2~test.2-1` from ce2ef1e2c on Ubuntu 24.04 amd64.
  All 16 container CTest suites passed. Lintian had no errors or warnings
  with the repository overrides. The exact package passed 36/36 Quick
  View checks, including PDF wheel scrolling and its last page, and 5/5
  cloud-restart checks. The staged appearance suite passed 29/29 and the
  dedicated cloud security suite passed 16/16.
- The existing GitHub release title is `0.1.1`, as requested. The
  0.1.2 candidate is for manual testing before any publication.

## 2026-11-29 — Image Viewer picks up Linux test-build fixes

- The combined pre-merge viewer build passed 18 CTest suites and all seven
  viewer panel checks. The 500-image harness decoded 499 and rejected the
  deliberately truncated fixture, with a longest GUI timer gap of 7.80 ms.
  Linux CI run 46294183798 passed.
- The viewer branch picks up the 0.1.2 candidate changes. The shared image
  canvas remains in the image module, and Quick View uses the new PDF view.
  See Phase 20 for the stable test package and Phase 18 for viewer work.

## 2026-11-30 — 0.1.2 Linux candidate ready for manual testing

- The exact package passed all 114 clean-container checks with zero
  failures, known exceptions or skips. These covered installation,
  coexistence with Krusader in both orders, upgrade from released 0.1.1
  with configuration preserved, removal and purge. The separate qt5ct
  appearance suite passed 3/3.
- Copied `panero_0.1.2~test.2-1_amd64.deb` to Downloads and verified
  byte-for-byte equality. SHA-256
  `69dbf9d71a997ba9a358a3417d33b4191c7e2ce09b2e941afbdc469f4ec071a8`.
  The Debian package reports the test version and the app reports 0.1.1.
- Linux CI passed for the packaged commit ce2ef1e2c (run 46297279343)
  and its integration into the viewer branch, 5a7dbd46c (run 46297465065).
  The separate image viewer remains in development on that branch.
- Owner checks: reconnect a real cloud folder at startup and browse its
  sidebar tree, set drive icon size and text and restart, scroll a
  multipage PDF from either source panel, and check blue Papirus
  folders including the small special icons. Wait for owner approval
  before publishing 0.1.2.

## 2026-11-30 — Owner's test.2 results and follow-up proposal

- The owner passed the restart, drive menu and PDF checks. They want the
  file panels' folder artwork in the tree and a file-theme Home icon in
  the pins and panels. The toolbar Home control has its own artwork.
- The next test round also covers toolbar icon size, a thin window frame,
  returning from path edit to breadcrumbs when clicking a list, a slimmer
  totals bar and drive context actions. Proposed hiding the separate hover
  status row by default and offering it in View.
- Proposed one Cloud Transfers button for all providers, grouped by
  provider, with upload queue and progress from rclone's private mount
  control socket. Use separate states for local availability and confirmed
  upload. Show per-file queue and progress for Make Available Offline,
  with a short session-only list of recent results. Keep Jobs reachable
  when idle and retain Keep in Background for local operations.
- The drive menu already delegates eligible local actions to the system
  disk tools. Verify Properties and safe removal on real USB devices in
  the follow-up, and show cached connection details for cloud drives.
- Google Drive fails in the owner's use. The local journal had no
  matching error category. rclone documents the shared Google client
  ID retirement. Confirm the actual mount or sign-in failure before
  choosing the recovery path.
- Discuss the proposal first. The owner wants to retest the follow-up
  package before continuing the viewer.

## 2026-11-30 — Follow-up approved, title-bar proposal requested

- The owner approved the Cloud Transfers, Jobs and other proposed UI
  changes. For Home, the file panel's existing Home-folder artwork is
  the reference for the tree, pins and other folder surfaces. The
  toolbar Home action keeps its own artwork.
- The owner reports a slow Google Drive connection and suspects the
  timeout. Panero has a 15-second mount deadline. Earlier Google folder
  reads took 17–35 seconds, so slow startup is plausible. Separate mount
  time from initial listing, report a specific rclone failure if one is
  available, and test a longer cancellable wait for a slow connection.
- The owner requested a title-bar proposal before implementation. The
  current Zorin Wayland session advertises neither server decoration
  protocol used by Qt 5. GNOME is set to toggle maximize on double-click.
  Panero loads Qt 5's Bradient decoration, whose title area starts a
  move and has no double-click handler. Propose testing the distro's
  GNOME-style Qt 5 decoration for Panero on this desktop. Keep the thin
  in-window border separate. XWayland is an alternative for a title bar
  drawn by the desktop.

## 2026-11-30 — Follow-up implementation

- The owner approved the title-bar recommendation and asked for all the
  follow-up fixes. Work stays on `feature/0.1.2`. Their manual retest is
  the checkpoint before starting the next viewer work.
- The first staged build will verify file-list artwork in the sidebar,
  toolbar icon size, path focus, slimmer status rows, drive properties,
  Jobs history, and slow Google mount handling. A synthetic rclone mount
  will check that upload completion comes from rclone's transfer result.
- The staged build passed 17/17 CTest suites, the cloud restart test
  (5/5), and the isolated cloud window test. The test wrote a file to the
  FUSE cache, watched it queue and reach `Uploaded`, then verified the
  stand-in backend's contents. The path editor and toolbar sizing
  regression passed all three checks. Build the next candidate as
  `0.1.2~test.3-1`.

## 2026-11-30 — 0.1.2 test.3 Linux candidate

- Built from `7c74083bc`. GitHub Linux CI passed (run `46370235824`),
  Ubuntu packaging passed all 16 CTest suites, and Lintian reported
  no errors or warnings with the repository overrides.
- The extracted package passed the path and toolbar checks (3/3),
  the Jobs regression (16/16), Quick View including multi-page PDF
  scrolling (36/36), and five cloud checks with a local rclone alias.
  The cloud checks verified the backend's uploaded contents and a
  completed Make Available Offline download. The first Jobs run hit
  the edge of the menu in the test harness. The script now clicks
  inside the action and exits nonzero on failures.
- A simulated Google Drive mount took 17.2 seconds and passed all
  six tests, including restoration of the cloud tree. The private
  mount namespace attempt rejected FUSE. The successful run used a
  local development binary with a disposable rclone fixture. Actual
  Google Drive connectivity is pending the owner's retest.
- In a private GNOME Wayland session Panero selected the GNOME
  decoration, and two title-bar double-clicks issued maximize and
  restore requests. Real USB removal awaits the owner's retest.
- The exact package passed all 114 Ubuntu package checks with zero
  failures, exceptions or skips. Clean installation, coexistence with
  Krusader, upgrade from test.2 with settings preserved, removal and
  purge all passed. The qt5ct appearance checks passed 3/3.
- Copied `panero_0.1.2~test.3-1_amd64.deb` to Downloads and verified
  byte-for-byte equality. SHA-256
  `e47c060840351da2aeef478eaee7ddfca03879929394ed92c2722ef3bc4a32d6`.
  The package version identifies test.3. The About dialog still says
  0.1.1 during the test round. The photo-viewer checkpoint is pending.

## 2026-11-30 — Review of test.3 feedback

- The owner confirmed title-bar double-click maximize and reported that the
  border controls still differ from the Zorin reference and the Panero logo
  is absent. Panero already supplies its window icon. Appearance and icon
  visibility in the system frame still need testing on Zorin.
- The Home drive button enlarges a 16 px pixmap for Medium and Large. Pins
  resolve Home through the toolbar's active icon theme. The follow-up must
  request the drive artwork at its rendered size and resolve pinned Home
  through the selected file icon theme.
- The cloud status currently opens a dialog and offline prefetch has a
  separate progress window. Job Queue Mode defaults off and controls
  whether ordinary file jobs start immediately or wait their turn. The
  cloud backend manages its own queue. Record the unified Jobs proposal.
- The cloud image thumbnail gap is the explicit slow-path exclusion in the
  preview scheduler. The folder tree reads a separate hidden-folder setting.
  The follow-up plan covers both changes, alongside tabs, toolbar sizing,
  path controls, tree background and folder preview overlays.
- Updated Phase 20 and D-030 for review. This turn changed documentation.
  The next package and photo-viewer implementation await the owner.

## 2026-11-30 — First test.3 follow-up checkpoint

- At the owner's request, started a small implementation pass before their
  usage reset. Added named toolbar sizes, hid the tab strip in single-tab
  panels, kept the path-row New Tab action and made tabs slightly taller.
  Reduced the totals bar's vertical padding.
- The incremental Linux build and four isolated GUI checks passed. The
  tab check verified that each strip starts hidden, appears for two tabs,
  and hides again upon closing the second tab. The older GUI look test
  still assumes visible single-tab strips and needs path-row coordinates
  updated as part of the next pass. No package was produced for this checkpoint.

- Started the navigation pass. Hidden folders now use the main Hidden Files
  action and immediately reapply the directory lister's filter. The folder
  tree uses the normal row background. The left Places button and the Up,
  Root and Folder History controls are hidden from the path row.
- The navigation build and all four isolated GUI checks passed. In a
  disposable Home tree, the hidden folder disappeared and reappeared on
  successive Hidden Files toggles while the selected folder stayed put.
  The cloud-tree variant and current-crumb click still need a test.

## 2026-11-30 — Remaining test.3 follow-up

- The owner requested the remaining fixes and a Linux test package before any
  release. The photo viewer remains on hold. The Home artwork, path editor,
  Jobs and thumbnail changes are being checked in the staged build. Compare
  the native and system title bars before settling the candidate behavior.
- The Zorin XWayland frame has the reference round controls and the expected
  rounded corners. It omits the app icon despite the X11 icon metadata.
  Use that system frame for the Zorin candidate and preserve an explicit
  native Wayland platform choice. The disposable cloud fixture displayed
  its image thumbnail and confirmed the backend upload contents.
- The first candidate build was stopped while compiling so it would include
  two GUI corrections. The Jobs popover now waits for the confirmation dialog
  to close, and the final breadcrumb filter matches the actual KF5 button.
  All six focused GUI checks passed, including last-crumb editing and the
  folder overlay. Build test.4 from the corrected commit.

## 2026-11-30 — Test.4 candidate verification

- Built the Linux candidate from `06ce9593c`. All 16 container CTest suites
  passed. GitHub CI passed for the same commit (run `46409039843`).
- Jobs passed 18 checks. The automatic Jobs popover opened once and the
  separate details window opened on demand. The cloud fixture confirmed
  upload contents, a visible image thumbnail, and a background offline
  download. The cloud submenu appeared inside Jobs. The reconnect suite
  passed seven checks, including immediate show/hide of a cloud folder.
- The layout regression required new click positions after the single-tab
  changes. Twenty assertions passed in the recalibrated run, followed by
  all ten path and other-panel assertions in the corrected phase rerun.
- Test.4 passed the six focused GUI checks and all 36 Quick View checks,
  including multipage PDF, in the extracted package. The live Zorin test
  used the default system frame and maximized and restored on double-click.
- The extracted package also passed the cloud reconnect suite (7/7) and
  cloud image and upload checks (5/5). Lintian reported no errors or warnings.
- Copied `panero_0.1.2~test.4-1_amd64.deb` to Downloads and verified it
  byte for byte. SHA-256
  `504b168ebd1ff39d70f7349b76e234f2e412b89335b2388ebfb34fb9f98571cf`.
- All 114 Ubuntu package checks passed with zero failures or skips. Clean
  installation, coexistence with Krusader, upgrade from test.3 with settings
  preserved, removal and purge passed. The owner's manual check is the
  remaining checkpoint for publication and photo-viewer work.

## 2026-11-30 — Folder previews and Jobs follow-up

- The owner approved the Zorin frame appearance, reported that Jobs stayed
  closed after a copy or move, and asked for larger photo-only folder
  previews and cloud status mockups. The previous Jobs path excluded file
  transfers involving a cloud mount. Remove that exclusion for user file
  operations and open through the toolbar button's normal menu path.
- Adding the copy/move rate to the existing job row. The proposed cloud
  redesign and cloud speeds await the owner's choice in D-032. The title-bar
  helper in the active system has no icon slot. Running staged Linux checks.
- The Linux build passed. The focused GUI checks passed (6/6), the large
  thumbnail smoke test displayed two photos, and the Jobs suite passed
  (18/18). The disposable cloud fixture passed (7/7), including opening
  Jobs and checking the copied contents for a file from the cloud.
- Rendered the three cloud-status mockups and checked tab switching,
  pause/resume, drive and activity filters, the separate Cloud button,
  and a 340 px layout in an isolated browser. The design selection remains
  open. The folder and file-job fixes are in the staged development build.

## 2026-11-30 — Combined activity and release authorized

- The owner chose the combined Jobs view and authorized the Linux release.
  They also requested a clean reinstall experience after release. Keep
  the photo viewer for their next prompt. Implement the common progress
  rows, filters, cloud measurements and recent results before testing.
- Reproduced the owner's Detailed View crash with the installed test.4
  build and the mockup directory under GDB. The GUI thread faults in
  `QTextBlock::position()` from a queued `rehighlightBlock()` call after
  previewing an HTML file and then replacing the text with a log file.
  Destroy the old syntax highlighter before replacing the text so its queued
  callbacks are discarded. Attach a new highlighter to code previews.
  [KDE bug 528753](https://bugs.kde.org/show_bug.cgi?id=528753) describes the
  same stale-block mechanism. Run the reproducer and the GUI suites with
  syntax highlighting enabled before release.
- Paused at the owner's request. The combined Jobs changes and Quick View
  fix are in the working tree. CMake can find KF5 Syntax Highlighting in
  the extracted development packages. The patched binary has not been
  built or tested. Resume by enabling the packaged viewer dependencies,
  repeating the arrow-key reproducer, and running the Jobs, cloud, Quick
  View and first-start checks. Release and profile reset are still pending.
- Resumed with KF5 Syntax Highlighting, Poppler-Qt5 and Qt Multimedia
  enabled. The patched build survived 128 arrow presses through the same
  mockup directory under GDB. Added a separate fixture for the transition
  from HTML to an image to a short log. All 17 CTest suites passed using
  an isolated offscreen display and AppStream URL access. The first run
  lacked a Qt display and network access for AppStream, and passed on
  retry with those prerequisites in place.
- The staged Quick View suite passed 40/40 (including PDF scrolling and
  cloud previews on demand). Navigation and folder thumbnails passed 6/6,
  file Jobs passed 18/18, and the disposable rclone drive passed 10/10.
  Jobs showed both histories together and filtered them by File jobs and
  drive. A fresh profile opened the Welcome to Panero assistant.
- GitHub rejected the saved NorbCraft CLI credential (HTTP 401). Asked
  the owner to restore the sign-in, as documented in the environment
  setup. Continue local package verification while publishing is pending.
- The cloud security suite passed 16/16 with the isolated keyring and local
  FUSE drive. Preparing the Ubuntu 24.04 package from committed source.
- The cloud rate check passed 5/5 with a disposable alias capped at
  1 MiB/s. Jobs displayed both upload and download speeds, the upload
  reached the backend, and Make Available Offline completed in the
  background. The earlier runs did not throttle the mount because the
  test wrapper missed rclone's leading options. The offline menu click
  was also corrected to use screen coordinates.
- NorbCraft authentication was restored. Pushed the release changes and
  opened PR #24. The live Jobs screenshot showed low contrast on the
  transferred-byte and drive labels, so use the theme's normal label
  colour for those details.
- The clean Ubuntu package from dbe55036d passed 16/16 build tests and
  Lintian had no errors or warnings. The extracted binary passed the
  128-arrow crash reproducer and the first-run assistant check.
- The combined build-and-test shell reached its session time limit.
  Reran the package scenarios in a separate session. All 114 checks
  passed with zero failures or skips, including clean installation,
  coexistence, upgrade from 0.1.1, removal, and purge.
- Rechecked live cloud transfer rows with the final label colour change
  c177fc5e5. Both Linux CI runs for PR #24 passed at that head. The tagged
  release will rebuild the merge commit and run its own package checks.
- Merged PR #24 into main at a7847cac5e and pushed the stable v0.1.2
  tag. GitHub release run 46462869182 is building and testing the tagged
  package. Profile reset follows verification of the published asset.
- Published stable release 0.1.2 from a7847cac5e. The tagged Linux build
  passed 16/16 CTest suites and the exact published package passed all
  114 clean Ubuntu checks, with no failures or skips. Verified the
  downloaded checksums, source commit, Debian version and architecture.
  The published binary also passed 128 arrow presses under GDB and
  opened Welcome to Panero with a fresh profile.
  Package SHA-256:
  `7ccb7666d1bf45c7dca6e9eaed4eb3e20d0dd093665c7163d230f428707dff67`.
  Release: https://github.com/NorbCraft/panero/releases/tag/v0.1.2
- Archived Panero's user settings, sessions, cache and old installers in
  a private state-directory backup. Verified that the active settings,
  application data and cache paths are clear. The system package purge
  is awaiting Linux administrator authorization.

## 2026-11-30 — Image Viewer resumes from released 0.1.2

- The owner requested a fresh branch from current Panero. Created
  `feature/0.2.0-image-viewer` from main at ebe930eb7 and integrated the
  original viewer foundation from ea5eccfab. Resolved documentation
  conflicts keeping both the released 0.1.2 and viewer records. Verify the
  merged baseline before continuing M1 and the remaining 0.2.0 milestones.
- The merged build passed 18 CTest suites and decoded 499 of 500 harness
  images, rejecting the deliberately truncated fixture. The longest
  harness timer gap was 6.96 ms. The initial GUI fixture used pre-0.1.2
  mouse coordinates for a double-click. Corrected the test for the
  released panel layout.
- The staged M1 update passed nine window checks, including visible GIF
  playback and switching between two TIFF pages. Quick View passed all
  40 GUI checks with the shared canvas. Native touch hardware and the
  live Wayland taskbar still need verification. Starting the isolated
  marks and Trash checks against the existing job path.
- The panel suite passed 14 checks after allowing the new source tab to
  finish loading. Closing that tab restores the folder and photo. Marks
  applied in the viewer drive the panel's copy selection. Cancelling Trash
  leaves the session unchanged, accepting moves only the displayed photo,
  and the file manager Undo restores it.
- The final marks and Trash checks also passed for a failed operation, the
  final photo and a slow path where permanent deletion defaults to Cancel.
  Set the X11 viewer class before the window is mapped so the window
  manager sees the distinct class from the start.
- Added asynchronous Image Properties and verified EXIF, IPTC, XMP and
  ICC against known fixture values. The test originally set its temporary
  runtime after the mount-path cache was initialized. Seeding it before
  the first metadata read corrected the fixture. The viewer's Info action
  stays unavailable until a remote image is explicitly loaded. The panel
  test passed all 18 checks.
- Started M8 on `feature/date-taken` from the viewer metadata milestone.
  The column and sort action use the directory model's cached file details
  for an asynchronous metadata scan. On slow paths, only photos already
  read with permission can supply capture times.
- The Date Taken GUI test passed. It covers conflicting offsets, subseconds,
  name ties, the undated tail in both directions and browsing a directory
  of 2,000 dated photos. The remote cache test verifies a slow path has no
  date until the user authorizes reading it. Open With integration follows.

## 2026-12-01 — Viewer launches from Open With

- Both Linux checks passed on Date Taken PR #26. Merged it into
  `feature/0.2.0-image-viewer` at d81a6e31b.
- Added the viewer desktop entry and an image-only startup path with
  D-Bus forwarding. Fixed a missing include and reran the launcher test
  outside the restricted D-Bus sandbox. GDB traced a crash after the last
  standalone window closed to Jobs widget actions being destroyed after
  Qt's widget style. Destroy Jobs before QApplication. Launch, folder
  order, multi-file order, process reuse and standalone exit now pass.
- Added a bounded APNG reader alongside GIF, WebP and multipage TIFF.
  Running the animation fixtures and remaining viewer-window tests, then
  building a Linux development package. Prepared six codec fixtures with
  generated images and the checksum-verified CC0 Raw.Pixls.US EOS 350D
  sample. The RAW fixture stays outside Git.
- The final stage passed all 19 CTest suites, including animated WebP and
  APNG disposal, and 19 viewer panel checks, including source tab
  reordering. The five Open With checks passed. Show in Panero restored
  the marked photo and the separate cursor photo in the active panel.
  Corrected the test expectation to accept either active panel's copy
  destination. Headless GNOME reported distinct app IDs for the manager
  and viewer in one process.
- Prepared `0.2.0~dev.1-1` for clean Ubuntu package checks and owner review.
  Version and release metadata identify this as a development build.

## 2026-12-01 — Linux image viewer development package

- Built `panero_0.2.0~dev.1-1_amd64.deb` from 4282dcf67 in Ubuntu 24.04.
  The build passed 18 CTest suites and Lintian reported no errors or warnings.
  [Linux CI](https://github.com/NorbCraft/panero/actions/runs/46551476335)
  passed for the same source commit.
- Ran the desktop tests against the extracted package: Open With (5),
  viewer and panel integration (19), Date Taken (3), Quick View (40) and
  general panel regression (63). The panel test accepts an explicit staging
  directory and expects Date Taken in the Sort By submenu.
- The clean Ubuntu install passed all 96 checks. The installed binary
  decoded HEIC, AVIF, JPEG XL, TIFF, WebP and a Canon CR2 RAW image.
  The Krusader coexistence test passed all 13 checks in both install orders.
- Upgrade from 0.1.2 passed all 7 checks, including preservation of user
  settings. Removal and purge passed all 8 checks. Across the four package
  scenarios, 124 checks passed with zero failures or skips.
- Copied the package to `~/Downloads/panero_0.2.0~dev.1-1_amd64.deb` and
  verified its SHA-256
  `e7bd4f03afeb27a71ad0312c2a21b0d92096c61b11de2d7e8ceb01eb6a537710`.
  The owner's Zorin review of taskbar switching, Alt+Tab and physical
  touch or trackpad gestures is the next checkpoint before stable 0.2.0.

## 2026-12-01 — Viewer review and editing

- Started D-034 from the Linux development build. The owner's feedback
  moves the strip control below the photos and makes Info a side pane.
  The viewer toolbar gets independent appearance and action settings.
  Continue with the editor milestones in Phase 18.
- Connected the Tone and Crop & Rotate tabs to a shared 16-bit recipe.
  Implemented the save dialog, staged output and read-back, local Trash
  replacement, and XMP sidecar round trips. The editor tests found that Qt
  dropped embedded ICC data during EXIF quarter-turns. Apply orientation
  while retaining the profile, then verify the profile after writing.
- The targeted editor test passed all cases. Running the isolated Linux
  test suites and desktop tests before building a review package.
- The Linux host passed 20 CTest suites and the ImageMagick Lanczos
  comparison. Open With (5), viewer panels (19), Date Taken (3) and
  Quick View (40) passed against the staged build.
- The viewer/editor desktop test passed seven checks. It verified the
  bottom toggle, live Info, Before, rotation with Undo/Redo, copy export,
  Paste Previous Edit, Trash replacement and persisted toolbar order.
  Fixed stale previews after replacing a photo and checked that the
  reloaded pixel dimensions are those of the edit.
- Started building `0.3.0~dev.1-1` from `feature/0.3.0-image-editor`.
  The earlier viewer test package stays available for comparison.

## 2026-12-01 — Editor package verification

- Built `panero_0.3.0~dev.1-1_amd64.deb` from 809c60947 in the pinned
  Ubuntu 24.04 image. All 19 container CTest suites passed and Lintian
  reported no errors or warnings. [Linux CI](https://github.com/NorbCraft/panero/actions/runs/46579218123)
  passed for the same source commit.
- All nine editor desktop checks passed against the extracted package.
  The Canon CR2 recipe was saved to XMP, restored on reopening, and
  exported to JPEG at the rotated dimensions. The HEIC fixture exported
  to JPEG. Both original files retained their checksums.
- Clean Ubuntu install passed 96 checks. Upgrade from `0.2.0~dev.1-1`
  passed 7 checks, including preservation of user settings.
- Tested the packaged editor against two private 64 KiB tmpfs mounts in
  a separate mount namespace. The full and read-only destinations both
  produced an error, retained the edit and original bytes, and left no
  partial output. The temporary mounts disappeared when the test ended.
- Copied the package to `~/Downloads/panero_0.3.0~dev.1-1_amd64.deb` and
  verified SHA-256
  `70978add3dc34a9a96726b629bb0074780cbfd5169e66d91e571620669194097`.
  Owner review is the next checkpoint before stable 0.3.0.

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
