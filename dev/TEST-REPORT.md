# Panero test report

Living document; every entry states where and how it was verified. "Xvfb" means
an X11 virtual framebuffer on the build host (Zorin OS 18.1), with an isolated
profile (`dev/scripts/run-dev.sh`), driven by xdotool. "Host desktop" means the
owner's real Zorin OS 18.1 GNOME Wayland session. Packaging/clean-system results
are in `dev/archive/TEST-REPORT-packaging.md`.

## Environments

| Environment | Details |
|---|---|
| Build/test host | Zorin OS 18.1 (Ubuntu 24.04 base), x86_64, Qt 5.15.13, KF 5.115, GNOME Wayland session |
| CI | GitHub Actions `ubuntu-24.04` runner, build + ctest (offscreen/Xvfb) |
| Clean container | `ubuntu:24.04` Docker image (packaging, KDiff3 install flow, screenshots) |

## Automated tests (ctest)

| Suite | Covers | Result |
|---|---|---|
| `commandergesturetest` | right-button state machine: short click toggles on release, hold opens menu without toggle, no double trigger after hold, background menu, sweep marking, cancel on focus loss, release without press; operation/context-menu target selection (marks win, current fallback, `..` never, background never targets files) | pass (local + CI) |
| `panerothemetest` | appearance settings persistence: defaults, row height clamp 16–48, never-clip rule, light/dark colour overrides (`#rrggbb` and `r,g,b`), default scheme contrast, classic colour switch | pass (local + CI) |
| `paneroimporttest` | Krusader settings import: originals untouched (hash compare), copies + data files, backups of replaced Panero files, pending import runs once | pass (local + CI) |
| `appstreamtest` (ECM) | metainfo validity | pass |

## Functional checks

| Area | Check | Where | Result |
|---|---|---|---|
| Cursor/marks | left click moves cursor, keeps marks; arrows keep marks; old row loses blue treatment | Xvfb | pass |
| Cursor/marks | short right click toggles; Space, Insert toggle; mark shown red + check badge; marked cursor row shows both | Xvfb | pass |
| Hold menu | hold 600 ms opens native Krusader menu (Open With, User Actions, KDiff3 service menu, Trash, Delete, ...) for the marked set with "Marked: N items"; held row not toggled | Xvfb | pass |
| Hold menu | Escape closes menu, release after menu does not toggle | Xvfb | pass |
| Column chooser | header right-click opens upstream column chooser immediately (upstream code path, unchanged) | code review + Xvfb | pass |
| Details view | Ext column: folders/dotfiles/no-extension not split, `.tar.gz` kept, unicode names | Xvfb | pass |
| Thumbnails | grid with real KIO previews for JPEG, PNG, PDF, text; marks/cursor; Up/Down by row | Xvfb | pass |
| Appearance | light, dark (forced), dark following the host desktop via portal | Xvfb, host desktop | pass |
| Appearance | dark mode toolbar icons visible (Breeze Dark fallback) | Xvfb | pass |
| Density | compact/comfortable rows; text/icons never clipped; 2x scale factor | Xvfb (QT_SCALE_FACTOR=2) | pass |
| View & Colors | Density → Compact applied live from the dialog: rows 20 px, icons 16 px, config written (`Row Height=20`, `IconSize=16`); existing marks and cursor kept | Xvfb | pass |
| Toolbar | Up, Home, Refresh, Compare, Pack, Unpack, Search, Trash; view strip; no Copy/Move/New Folder/Sync | Xvfb | pass |
| Sidebar | pins (Home default), tree follows active panel incl. after show; "Opens in" indicator | Xvfb | pass |
| Drive selector | "System (/)" label + device menu per panel | Xvfb | pass |
| Archives | browse zip via Panero's own krarc worker (process maps show the private plugin) while distro Krusader is installed | Xvfb | pass |
| KDiff3 | Compare launches kdiff3 with argument array, names with spaces/unicode, left panel first | Xvfb | pass |
| KDiff3 | kdiff3 hidden from PATH: "Install KDiff3?" offered; Install performs a real PackageKit resolve (system journal) and shows guidance + Retry | Xvfb + host PackageKit | pass |
| File operations | `dev/scripts/gui-fileops-test.sh` (real files, names with spaces/unicode, symlink): F5 copy; second copy → "File Already Exists" → Cancel closes it and keeps the target; F7 new folder; F2 inline rename; F6 move of a folder with a space; F8 → trash confirmation lists the target → symlink in Trash (isolated profile), target kept; Pack → tar archive whose contents were checked; Unpack into a chosen folder → byte-identical file; Toolbar Trash → context menu Restore brings the symlink back (pointing to its target); Ctrl+S search found 2 matches. Result: **17/17 pass** | Xvfb | pass |
| KDiff3 install (isolated) | `dev/scripts/test-kdiff3-install.sh` in clean ubuntu:24.04 with own system bus, polkitd, packagekitd, Panero from the .deb: **allow** → kdiff3 installed from the Ubuntu archive, comparison resumed (`kdiff3 .../A/same name ü.txt .../B/same name ü.txt`); **deny** → nothing installed, no error (cancel); **broken sources** → "package not found" guidance with Retry | container | pass |
| ISO images | after backport (kio_iso QCoreApplication + vnd.efi.iso): genisoimage test image listed and read via Panero's worker | backport agent, host | pass |
| Backports | 39 upstream fixes; rebuild warning-clean, ctest 4/4, GUI file-operation test 17/17 on the combined branch | host | pass |
| Packaging | see `dev/archive/TEST-REPORT-packaging.md`: lintian clean (justified overrides only); install, coexistence with krusader both orders, upgrade, remove/purge: 83 pass / 0 fail / 1 known (ISO, fixed by the backport) | container | pass |
| Wayland | starts via XWayland (Qt 5 default on GNOME) and natively (`QT_QPA_PLATFORM=wayland`) | host desktop | pass |

## Release v0.1.0-preview.1 (published 2026-11-17)

- Release workflow run 44174692541: build + ctest + lintian + package tests, publish,
  re-download and checksum verification — success.
- Independent check of the published assets: `sha256sum -c SHA256SUMS` OK for the .deb,
  source and licenses archives; package `Version: 0.1.0~preview.1-1`; source archive
  `SOURCE-INFO.txt` commit `13106ed09946a6382309c15c081267ec420704d5` = tag commit.
- Downloaded .deb in fresh ubuntu:24.04 containers: install scenario 57/57 pass,
  coexistence with the distro krusader package 13/13 pass.

## Preview 3 (2026-11-19, before release)

- ctest 5/5 (new: paneropathstest; accent colour case in panerothemetest).
- GUI file-ops test 17/17 under Xvfb with the new toolbar (Trash menu moved).
- Interactive checks in the staged build under Xvfb: Space on a folder shows its
  size and marks it; tree click unfolds, second click folds; tree stays rooted at
  Home in ~/Documents/Invoices; pins highlight only for the exact folder; Ctrl+wheel
  Details -> Thumbnails 48 -> 64 -> 48 -> Details with the toggle following; menu
  button lists all menus; View & Colors shows the accent and selection options;
  "Use Panero's look" off removes the style sheet; preview 1 local toolbar file
  with a custom shortcut is migrated (backup, new toolbar, shortcut kept).
- Container build (dpkg-buildpackage, ctest 4/4 in the build, lintian: only the
  documented overrides) and package tests: install, coexist, upgrade from
  preview 2, remove/purge — 85 pass, 0 fail.
- Host: the owner's preview 2 install showed the stale-toolbar problem that the
  migration fixes; preview 3 host install not yet confirmed.

## Release v0.1.0-preview.3 (published 2026-11-19)

- Release workflow run 44598245833 (build, ctest, lintian, package tests, publish) — success.
- Downloaded assets: `sha256sum -c SHA256SUMS` OK; package `Version: 0.1.0~preview.3-1`;
  source archive commit `ba26852269b4ec98a3e981bc39bf099adcbe24fe` = tag commit.

## Preview 4 (2026-11-20, before release)

- ctest 6/6 (new panerocloudtest; paneropathstest empty-URL case; theme test
  badge default), GUI file-ops 17/17 under Xvfb.
- Interactive under Xvfb: progress row in the destination panel during a 1.6 GB
  copy (no KIO window); text-under-icon toolbar; rename field; Quick Settings
  (all new options); theme change -> restart prompt -> restart (new process,
  settings kept, fully dark); Panero Line icons + folder colours (light/dark,
  system icons too); toolbar unlock grip; F9 opens the desktop terminal; new tab
  without error; F7 cursor on the new folder; Cloud section: rclone alias
  remote mounted by click, opened in the panel, unmounted on exit (rclone
  1.60.1 from the noble archive, extracted locally).
- Container build (ctest 5/5 in the build, lintian only documented overrides)
  and package tests incl. upgrade from preview 3: 85 pass, 0 fail.
- Not verified: real cloud sign-ins (no accounts); PackageKit install of
  rclone/fuse3 (needs authorisation; same code path as KDiff3).

## Release v0.1.0-preview.4 (published 2026-11-20)

- Release workflow run 44802311531 — success. Downloaded assets: checksums OK,
  `Version: 0.1.0~preview.4-1`, source commit b0e89cc95 = tag commit.

## Image viewer redesign: V0 decoder baseline (2026-12-01)

Phase V0 of `dev/REVIEW-2026-12.md` (findings C1, H5, M10). Measured with
`imageviewer-harness --bench build/fixtures-large` (photos generated by
`--generate-large`: JPEG quality 90, photo-like noise, 6.3 MB at 24 MP,
12 MB at 45 MP, 26 MB at 100 MP). Host: i7-11850H, 16 threads, Zorin OS
18.1, `QT_QPA_PLATFORM=offscreen`, warm page cache. Times are the median
of three decodes (full resolution: one). Memory is the peak resident
growth during the decode. "Wait" is the time from showing a photo until
its frame arrives; the series is shown one after another, as fast as
the frames arrive or after a pause.

Before (`feature/0.3.0-image-editor` decoder plus a decode counter):

| Photo | Pixels | Preview 1920×1080 | Preview 3840×1600 | Full resolution |
|---|---|---|---|---|
| orient6-24mp.jpg | 24.0 MP | 134 ms (720×1080, +8 MiB) | 149 ms (1066×1600, +18 MiB) | 310 ms (4000×6000, +182 MiB) |
| p3-12mp.jpg | 12.0 MP | 74 ms (1440×1080, +12 MiB) | 100 ms (2048×1536, +29 MiB) | 97 ms (4000×3000, +45 MiB) |
| photo-100mp.jpg | 99.9 MP | too large | too large | too large |
| photo-24mp.jpg | 24.0 MP | 112 ms (1620×1080, +19 MiB) | 114 ms (2048×1365, +23 MiB) | 171 ms (6000×4000, +91 MiB) |
| photo-45mp.jpg | 45.4 MP | too large | too large | too large |

| Browsing 12 photos at 3840×1600 | Decodes | Decodes per photo | Median wait | Longest wait |
|---|---|---|---|---|
| next photo as soon as shown | 23 | 1.92 | 257 ms | 274 ms |
| next photo after 150 ms | 12 | 1.00 | 0 ms | 122 ms |
| next photo after 400 ms | 12 | 1.00 | 0 ms | 119 ms |

After (memory budget instead of the 33.5 MP limit, previews up to 4096 px
in device pixels, prefetch reuse):

| Photo | Pixels | Preview 1920×1080 | Preview 3840×1600 | Full resolution |
|---|---|---|---|---|
| orient6-24mp.jpg | 24.0 MP | 137 ms (720×1080, +8 MiB) | 148 ms (1066×1600, +19 MiB) | 273 ms (4000×6000, +182 MiB) |
| p3-12mp.jpg | 12.0 MP | 71 ms (1440×1080, +12 MiB) | 88 ms (2133×1600, +30 MiB) | 97 ms (4000×3000, +45 MiB) |
| photo-100mp.jpg | 99.9 MP | 405 ms (1620×1080, +29 MiB) | 400 ms (2400×1600, +38 MiB) | 729 ms (12240×8160, +381 MiB) |
| photo-24mp.jpg | 24.0 MP | 113 ms (1620×1080, +19 MiB) | 117 ms (2400×1600, +37 MiB) | 176 ms (6000×4000, +91 MiB) |
| photo-45mp.jpg | 45.4 MP | 184 ms (1620×1080, +17 MiB) | 220 ms (2400×1600, +39 MiB) | 328 ms (8256×5504, +173 MiB) |

| Browsing 12 photos at 3840×1600 | Decodes | Decodes per photo | Median wait | Longest wait |
|---|---|---|---|---|
| next photo as soon as shown | 12 | 1.00 | 139 ms | 150 ms |
| next photo after 150 ms | 12 | 1.00 | 0 ms | 136 ms |
| next photo after 400 ms | 12 | 1.00 | 0 ms | 117 ms |

- C1 fixed: 45 and 100 MP photos open. The preview of a 100 MP JPEG
  takes about 0.4 s and 38 MiB; full resolution (shown when zooming in)
  0.73 s and 381 MiB.
- H5 fixed: browsing as fast as photos appear needs one decode per photo
  instead of 1.92, and the wait drops from 257 ms to 139 ms.
- Previews on a 3840×1600 photo area are 2400 px instead of 2048 px at the
  same cost; on HiDPI screens they follow the scale factor.

## Image viewer redesign: V3 View mode (2026-12-02)

Build `0.2.0-dev.2` on the development machine (`dev/ENVIRONMENT.md`).

Direct rotation (`imageviewer-harness --bench`, a copy of each fixture
turned right and back with the whole safe write sequence: transform,
metadata, fsync, read-back check, rename, folder fsync; the panel window
tests were running at the same time):

| Photo | Rotate right (saved) | Rotate back | Method |
|---|---|---|---|
| photo-24mp.jpg | 324 ms | 397 ms | lossless pixels |
| orient6-24mp.jpg | 378 ms | 434 ms | lossless pixels |
| photo-45mp.jpg | 595 ms | 676 ms | lossless pixels |
| photo-100mp.jpg | 1272 ms | 1467 ms | lossless pixels |
| p3-12mp.jpg | 65 ms | 65 ms | Orientation tag (not block-aligned) |

The turn is shown at once; "Rotated and saved" appears when the file is
committed. Before V3, Rotate opened Edit and needed the save dialog.

Unit tests (ctest 22/22): rotation round trips give identical pixels,
four turns return the original, the unaligned fallback leaves the
compressed data untouched, metadata and the Display P3 profile survive,
16-bit PNG turns exactly, lossy WebP, RAW and read-only folders go to
Edit, a changed photo is refused, a failed or late commit leaves the
original intact, permissions and `user.xdg.tags` survive Replace
original, the shared thumbnail is invalidated by a rotation.

Window tests (Xvfb): `gui-imageviewer-view-test.sh` (8 checks: shared
thumbnail cache, lossless rotation verified with ImageMagick, Ctrl+Z to
identical pixels, quick queued turns without leftovers, Edit for lossy
WebP, photo menu, full-screen controls hiding after 2 s, double-click
leaving full screen); the four existing viewer tests and Date Taken.
`gui-imageviewer-activation-test.sh` runs GNOME Shell 46 (Mutter) as the
X11 window manager of a private Xvfb display: the launcher without a photo
opens "Pictures — Panero", and a photo opened from another focused
application comes to the front. A control run without the startup id was
also focused by Mutter in this setup, so the test confirms activation but
cannot show the token is required there; the token matters for stricter
focus-stealing prevention (KWin) and Wayland clients.

TurboJPEG: `nm -D` on `panero` lists no `jpeg_`/`tj` symbols (126 local),
so the static copy cannot clash with the system libjpeg Qt loads.

Package `panero_0.2.0~dev.2-1_amd64.deb` (`build-deb.sh`, clean
ubuntu:24.04 container): 21/21 unit tests during the build, lintian clean
(the embedded libjpeg has an override with the reason). Its Depends name
no TurboJPEG package; libjpeg-turbo's copyright file is installed.
`test-deb.sh` with 0.1.2 as the old package: 118 passed, 0 failed, 1
skipped (install, coexistence with krusader, upgrade 0.1.2 → 0.2.0~dev.2
keeping the user configuration, remove and purge). The owner's path
0.3.0~dev.1 → 0.2.0~dev.2 with `--allow-downgrades` installs and runs.
Window regression suites: gui-panel 63, gui-quickview 40, gui-jobs 18.

## Image viewer redesign: V3.1 fixes (2026-12-02)

Build `0.2.0-dev.3` (D-038) on the development machine.

Window tests (Xvfb): `gui-imageviewer-view-test.sh` 10/10 (Ctrl+R/Ctrl+L
rotation, a double-click in the window enters full screen and a middle
click leaves it, Edit stays in full screen with its panel, Esc leaves full
screen and then Edit); `gui-imageviewer-editor-test.sh` 10/10 with the CR2
and HEIC fixtures (leaving Edit opens the save window, Save a Copy through
the GTK file dialog keeps PNG as PNG, Replace Original keeps the original in
the Trash, the save window remembers Replace Original, RAW Save Edit and
Export a Copy, HEIC export); `gui-imageviewer-test.sh`, the panel and Open
With viewer tests, and `gui-settings-test.sh` 17/17 (the middle-click
option on Mouse & keys). Unit tests: ctest 22/22.

Package `panero_0.2.0~dev.3-1_amd64.deb` (`build-deb.sh`, clean
ubuntu:24.04 container, built from 2aefc9950): 21/21 unit tests during the
build, lintian without errors or warnings. `test-deb.sh` with 0.1.2 as the
old package: 118 passed, 0 failed, 1 skipped (install, coexistence with
krusader, upgrade 0.1.2 → 0.2.0~dev.3 keeping the configuration, remove
and purge).

## Not yet verified (open)

- Preview 3 installed on the owner's Zorin host (owner installed preview 2; launcher and About worked, toolbar issue fixed in preview 3).
- Unmounted/removable drive behaviour of pins and the drive selector (no removable media attached on the build host).
- Native X11 (Xorg) session: only XWayland and Xvfb are covered (owner decision Q7).
- V3 on the owner's desktop: window activation from Nautilus Open With and the dock, the viewer launcher, full screen on a real monitor, HiDPI 100%.
