<!--
SPDX-FileCopyrightText: 2026 Panero contributors
SPDX-License-Identifier: GPL-2.0-or-later
-->

# Panero public beta readiness review — December 2026

**Status:** assessment done, waiting for the owner's decisions (B01–B27).
Nothing in this document is implemented yet.

| | |
|---|---|
| Assessed | `main` at `093277821` = the published **0.3.0** (2026-12-03) plus records |
| Build | RelWithDebInfo build of that commit, stage install (`build/stage`) |
| Machine | Zorin OS 18.1, Qt 5.15.13, KDE Frameworks 5.115 |
| Live checks | private Xvfb display 1440×900 **without a window manager**, disposable profile in `build/review-home`, private D-Bus session, generated files |
| Companion files | [Wording catalogue](BETA-REVIEW-2026-12-wording.md) · [screenshots](screenshots/beta-review-2026-12/) · [earlier UX review (kept as it is)](UX-REVIEW-2026-12.md) |
| Decision page | link in `dev/OPEN-QUESTIONS.md` (db doc `decisions/beta-readiness`) |

**Evidence labels:** **O** observed in the running app · **C** read in the
code · **R** recorded by earlier tests or documents · **A** assumption ·
**N** not verified. Screenshots are actual screenshots unless the caption
says *concept*.

---

## 1. Executive summary

**Verdict: not ready today; ready for a public beta after one short fix
round.** The file engine (Krusader 2.8.1), the image viewer and editor, the
packaging and the test suites are in good shape. What is missing is mostly
the *first ten minutes*: the first window, the first-start assistant, the
wording and the icons still show their Krusader origin, and two delete
paths can surprise a user. None of this needs new features.

**Calling it a public beta is appropriate** once the P0 items below are
fixed and the P1 items are done or listed as known limitations. Panero is
feature-complete for its scope, stable in the tests, and needs outside
feedback more than more features.

**Most important findings**

1. **The first window is small and hides the file names** (FS-1, P0). On
   the first start Linux skips the default window size (840×600 here); at
   that width the Name column collapses to nothing.
   ![First window after the assistant: 840×600, the Name column is collapsed](screenshots/beta-review-2026-12/first-start-window.png)
2. **"Trash" (F8) silently becomes permanent deletion** wherever there is
   no Trash (SFTP, SMB, FTP, WebDAV, archives) (RL-1, P0). The question
   then reads like the Trash question, and with confirmations switched off
   there is no question at all.
3. **The first-start assistant asks five questions in the wrong order**
   (FS-3/FS-4, P1): look and drives first, the decisive layout and mouse
   choices last, and the defaults (two panels + right-click marks) surprise
   anyone who just clicks Next.
4. **Wording is inconsistent and partly inherited** (WD-1…WD-4, P1): one
   action has three names (Delete / Trash / Move to Trash), "Pack" and
   "Compress" both exist, "Panero::Search", "Feed to listbox",
   "0 out of 11, 0 B out of 0 B", "Colour" next to "Color".
5. **Panero's own strings are not translated** (WD-7, P1): about 1,040
   Panero strings, 45 of them in the German catalogue. Any non-English
   desktop shows a mixed-language interface.
6. **The default toolbar mixes icon styles** (IC-1, P1) although Panero
   ships a consistent "Panero Line" set; it is just not the default.
7. **Packaging is solid for Ubuntu 24.04 bases, but there is no AppImage
   yet** (PK-1) and no README section for beta users, issue templates or
   known limitations (PR-1…PR-3).

**Recommended scope for the first public beta** (details in sections 12–13)

- P0 fixes and the bug list (B07), the first-start redesign (B08–B10), the
  terminology and wording pass (B11–B17), the icon default and toolbar
  clean-up (B18–B21), an AppImage next to the .deb (B03–B05), verified
  cloud and distribution tests (B22–B23), README and feedback channels (B24).
- **Not** in scope: new viewers, Settings restructuring, Windows,
  Flatpak/Snap, explanations of cloud states (wait for feedback).
- **Version:** `0.4.0`, published as "Panero 0.4.0 — Public Beta" (B01).

**What works well and should be kept:** persistent marks with a visible
destination, the labelled function-key bar, Undo for file operations and
rotations, the safe write sequence in the viewer, Quick View, one-panel
mode, the image viewer and editor (all owner checks passed, D-044), fast
start (0.33 s) and fast listing (20,000 files in about 0.3 s).

---

## 2. First start (3.1)

The assistant (actual screenshots, five pages):

![The five pages of the first-start assistant](screenshots/beta-review-2026-12/first-start-assistant.png)

**FS-1 — First window too small; file names hidden** · P0 · Low · O, C · B07
- *Now:* on Linux the first start does not apply the default size
  (`app/krusader.cpp:399-408`; Windows already does). Under Xvfb the window
  opened at 840×600, the Name column was 0 px wide and the status bar read
  "0 out of 11, 0 B out of 0 B". Panero then saves that small size.
- *Proposal:* apply `_StartSize` (about 1280×800, at most 90 % of the
  screen) on the first start on Linux too; give the Name column a minimum
  width (UX-1). *Risk:* none known; the Windows path is the same code.

**FS-2 — Enter on "Start Panero" also opens ".." in the right panel** ·
P1 · Low · O (Xvfb, needs a desktop check, X2) · B07
- Finishing the assistant with Enter left the right panel in the *parent*
  of the home folder (twice); a mouse click did not. A new user then sees
  `/home` with one folder in it. *Proposal:* swallow the key that closes
  the assistant (create or focus the panels after it closes).

**FS-3 — The assistant asks in the wrong order and too much** · P1 ·
Medium · O · B08
- *Now:* 1 Look (theme, "Panero style", icon theme) → 2 Drives and cloud →
  3 One or two panels → 4 Mouse selection → 5 Ready. No sentence says what
  Panero is. Hints are light grey on light grey; buttons read "< Back" and
  "Next >"; page 5 has a different layout. The Krusader import offer is a
  separate message box before it.
- *Problem:* the two choices that decide whether the first click does what
  the user expects (layout, mouse) come last; drives, cloud and icon theme
  are not decisions a newcomer can make yet.
- *Proposal (concept below):* one page: "How do you want to work?" with
  three cards (Two panels · Two panels, commander · One panel) and
  Appearance (System/Light/Dark); "More options…" leads to the current
  details; the Krusader import becomes a checkbox on this page when a
  Krusader configuration exists. The same three-way choice goes into Quick
  Settings so it can be changed later (today the mouse mode is only in
  Settings › Mouse & Keys).
- *Alternatives:* keep five pages but reorder (layout + mouse first) and
  reword; or keep as is.
- *Benefit:* every new user; the most important choice is made knowingly.
- *Risk:* settings import order, the Help › First-Start Assistant entry
  (re-run) must keep working. *Depends on:* B09.

![Concept: one-page welcome with three cards](screenshots/beta-review-2026-12/concept-first-start.svg)

*Concept, not a screenshot. The blue frame shows a chosen card. A real-build
prototype with screenshots comes before implementation is final.*

**FS-4 — Default way of working** · P1 · Low · C (D-009) · B09
- New profiles get two panels and the commander mouse (short right click
  marks, hold for the menu). That is Panero's identity (D-009), but a user
  from Files or Explorer who clicks Next finds that right-click does not
  open a menu. *Recommendation:* no preselected card; the Start button
  becomes active after one click. *Alternatives:* keep the commander
  default (D-009 unchanged) or default to two panels with the classic click.

**FS-5 — Pinned has only Home on Linux** · P1 · Low · C · B10
- Windows pins Desktop, Documents and Downloads; Linux pins Home only.
  *Proposal:* also pin the XDG Documents, Downloads and Pictures folders
  when they exist (translated names come from `user-dirs.dirs`).
  (UX review, profiles 1 and 3.)

**FS-6 — Hidden files are shown by default on Linux** · P2 · Low · C · B10
- `_ShowHidden` is `true` on Linux (Krusader's default), `false` on
  Windows. A new user's home shows every dot-folder. *Proposal:* off for
  new profiles (Alt+. and Quick Settings switch it); imported Krusader
  settings keep their value.

Other first-start notes: changing choices later is possible (Quick
Settings, Settings, Help › First-Start Assistant), but nothing on the
assistant explains the gear button visually. The import message box comes
before the assistant and replaces the settings — wording in the catalogue.

---

## 3. Wording and terminology (3.2)

The full list (about 90 rows: current wording, proposal, reason) is in the
[wording catalogue](BETA-REVIEW-2026-12-wording.md). The main problems:

| ID | Problem | Examples (current) | Proposal | Prio · decision |
|---|---|---|---|---|
| WD-1 | One concept, several names | F8 is "Delete" (Edit menu), "Trash" (key bar), "Move to Trash" (context menu); "Pack…" (File menu, toolbar) vs "Compress…" (context menu); "New Net Connection…" (Tools) vs "Connect to Server…" (sidebar); "Navigation" (View) vs "folder tree and pinned folders" (tooltip); "Jobs" vs "transfer activity" | one term per concept (list in the catalogue §1) | P1 · B11 |
| WD-2 | Marks vs selection | "Select Group…", "Unselect Group…", "Select All", "Clear All Marks", "Invert Selection", "Restore Selection" | "Mark" everywhere, as D-009 and the guide do | P1 · B12 |
| WD-3 | Status bar is hard to read | "0 out of 11, 0 B out of 0 B"; with marks "2 out of 4, 57 B out of 19,6 KiB" | "11 items · 19.6 KiB"; "2 of 11 marked · 57 B" | P1 · B13 |
| WD-4 | Spelling, case and punctuation mixed | "Colour" ×12 vs "Color"; "..." ×42 vs "…" ×14 in Panero's strings; "Save settings as default", "Find in folder..." in Title Case menus; "Show Menubar", "Show FN Keys Bar" | US English, "…", Title Case for menu items and buttons, sentence case for labels; a writing guide | P1 · B14 |
| WD-5 | Internal or doubled window titles | "Panero::Search — Panero", "Panero Settings — Panero" | "Search — Panero", "Settings — Panero" | P1 · B07 |
| WD-6 | Dialogs that do not say what happens | "Do you really want to delete these 2 items?" (it is permanent); "Folder's name:"; Copy dialog "F2 Queue" / "OK"; Synchronizer: "If you exit, this data will be lost" (it means the comparison) | name the action and the consequence | P1 · B11, B15, B16 |
| WD-7 | Translations incomplete | ~1,040 Panero strings, 45 in `po/de`; German desktop shows "Copy to Other Panel", "Compress...", "Copy Path", the key bar and the sidebar in English | English UI for the beta, translations after it | P1 · B06 |
| WD-8 | Strings created before the catalogue is loaded | "No jobs" (static, `jobman.cpp:251`) logs "Using an empty domain" and is never translated | create the text at runtime | P3 · B07 |
| WD-9 | Krusader names in ordinary settings | "Classic (like Windows Explorer and Krusader)", "Krusader: click selects…", "Use the classic Krusader color settings instead", sort method "Krusader", "Krusader's original settings" | "Classic"; keep "Krusader" only for import and About | P2 · B11 |
| WD-10 | Inherited jargon in Advanced pages | "Fine-Tuning", "Atomic extensions", "Embedded Terminal sends Chdir…", "Temp Folder: /tmp/krusader.tmp", "Popular URLs…", "Calculate Occupied Space", "Start Root Mode Panero" | plain names; the Advanced pages themselves after the beta | P2/P3 · B11, B25 |

![German desktop: half the context menu, the key bar and the sidebar stay English](screenshots/beta-review-2026-12/german-mixed-language.png)

**Do the terms work for both audiences?** Commander users know F-keys,
panels, marks; Linux beginners know Trash, Copy, Paste, Folder, Extract.
The proposed set keeps the commander words where they carry meaning
(panel, mark, function keys) and uses everyday words elsewhere (Compress,
Extract, Connect to Server, Activity, Sidebar, Folder).

---

## 4. Icons and visual consistency (3.3)

Actual toolbars, light and dark: the default system icons (rows 1 and 3)
and the bundled Panero Line set (rows 2 and 4):

![Default toolbar icons vs Panero Line, light and dark](screenshots/beta-review-2026-12/toolbar-icons.png)

| ID | Finding | Proposal | Prio · decision |
|---|---|---|---|
| IC-1 | The default toolbar mixes four styles: thin line arrows, a filled house, a two-colour "compare" icon, grey 3D trash, a red-cross "one panel" icon; in dark mode Up and Home turn light blue. Panero Line (Lucide, ISC) is consistent in both themes, but D-014 made "System" the default. | Panero Line as the default for toolbar, sidebar and menus; "System" stays an option (supersedes D-014 I1's default) | P1 · B18 |
| IC-2 | Compare by Content, Pack and Unpack sit on the default toolbar with icons that do not say what they do (Pack/Unpack are a page with an arrow); Up comes before Back/Forward, unlike every other file manager | Toolbar: Sidebar · Back · Forward · Up · Home · Reload │ Search │ Trash │ Hidden · View · One panel · Quick View … Activity · Quick Settings · Menu. Compare, Compress, Extract stay in menus, context menu and keys | P2 · B19 |
| IC-3 | Menus mix monochrome and multicolour icons (Compare by Content, Disk Usage, Root Mode, Select/Unselect Group); Pack, Unpack and Test Archive share one icon; many items have none | menus follow the icon setting; distinct icons for Compress/Extract/Test | P2 · B18 |
| IC-4 | The sidebar button is wider and framed; "Hidden files" shows a crossed eye while hidden files *are* shown | same size as the others; eye = shown, crossed eye = hidden | P2 · B25 |
| IC-5 | Sidebar: horizontal scroll bars under Pinned and Cloud, cut text "Add a cloud drive or ser…" | no horizontal scroll bar; wrap or shorten ("Add a cloud drive") | P2 · B07 |
| IC-6 | Marked rows differ only by colour (red text, pink row); a check badge exists but is off | check badge on by default (accessibility, colour-blind users) | P2 · B20 |
| IC-7 | Default columns show "rwx" and "<DIR>" (Krusader look); at small widths they take the Name column's space | hide "rwx" for new profiles; keep "<DIR>" (commander users read it) | P2 · B21 |
| IC-8 | Viewer/editor: zoom −/+ are filled squares among line icons; trash is filled; Quick Settings' "System" icon is multicolour | line versions | P2 · B25 |
| IC-9 | No written UI/icon rules | short design guide with the writing guide (B14): icon set, sizes (toolbar 22 px, menus 16 px), one icon per action, labels, spacing, both themes | P2 · B14 |

![Toolbar tooltips: the One Panel tooltip repeats its shortcut](screenshots/beta-review-2026-12/toolbar-tooltips.png)

Layout and hierarchy are otherwise good: the active panel's blue status bar,
the framed cursor row, the labelled key bar and the compact path bar read
well in both themes. No interface needs a redesign; the image viewer's
header bar is the most modern part and is the model for the main window's
details (flat buttons, one icon style, labels where they help).

---

## 5. Usability and workflow (3.4)

Main window at a normal size, the menus and the context menu (actual):

![Main window, two panels](screenshots/beta-review-2026-12/main-window.png)
![File, Edit, Go and View menus](screenshots/beta-review-2026-12/menus-file-edit-go-view.png)
![Tools, Window, Settings and Help menus](screenshots/beta-review-2026-12/menus-tools-window-settings-help.png)

| ID | Finding | Proposal | Prio · decision |
|---|---|---|---|
| UX-1 | The Name column has no minimum width (FS-1 screenshot) | minimum width; narrower columns give way first | P1 · B07 |
| UX-2 | Search: window title "Panero::Search"; the button that opens the results in a panel is "Feed to listbox"; result names start with the full path, so similar files look identical (UX review screenshot) | "Show in Panel" (or "Open Results in New Tab"); file name first, folder in its own column | P1 wording · B11; P2 columns · B25 |
| UX-3 | Compare by Content, Compare Folders and Synchronize Folders answer different questions without saying so; closing the Synchronizer warns that "this data will be lost" | tooltips that say what each does; "Close the comparison? Your files are not changed." | P2 · B11 |
| UX-4 | Copy/Move dialog: "Copy 2 files to:" also for folders, buttons "F2 Queue" and "OK" | "Copy 2 items to:", buttons "Queue (F2)" and "Copy"/"Move" | P2 · B11 |
| UX-5 | New Folder: "Folder's name:" pre-filled with the name of the file under the cursor | "New folder name:" with an empty field (history stays in the drop-down) | P2 · B25 |
| UX-6 | Settings asked "The current page has been changed. Do you want to apply changes?" while only browsing pages (twice, each time on leaving Advanced › Panel during the first walk through the pages; not reproduced in two later tries) | find the widget that marks the page changed on first load | P1 · B07 |
| UX-7 | Settings: Advanced holds Krusader's original pages, with overlaps (Panel vs Panels, Colors vs Appearance) and jargon | after the beta: fold the useful options into Panero's pages | P3 |
| UX-8 | The One Panel tooltip shows its shortcut twice: "(Ctrl+Alt+O) (Ctrl+Alt+O)" | drop the shortcut from the text (KDE adds it) | P1 · B07 |
| UX-9 | Help › "Panero Handbook" opens Krusader 2.8's DocBook handbook through KDE's help system (not installed on GNOME-based desktops; behaviour there N, check X4); Settings' Help buttons do the same | "User Guide" opens `USER-GUIDE.md` online | P1 · B17 |
| UX-10 | Tools › "Start Root Mode Panero" needs `kdesu` (only suggested; missing on Zorin) and then shows an error | show it only when `kdesu` exists; call it "Open as Administrator…" | P2 · B25 |
| UX-11 | Settings shows "External Terminal: konsole --separate" although F9 falls back to `x-terminal-emulator` on GNOME | show the terminal that will really start | P2 · B25 |
| UX-12 | Krusader users meet different keys (F1 = shortcut list, Shift+F10 = menu, Alt+/ Mount Manager not in a menu) | a "Coming from Krusader" table in the guide | P3 |
| UX-13 | Imported grouped bookmarks lose their group: two pins named "Reports" (UX review) | label "Client A / Reports" | P2 · B25 |
| UX-14 | The import does not say what was copied or left out (UX review) | short summary after import | P3 |
| UX-15 | One-panel users are not shown what the second panel is for (UX review) | covered by the B08 cards; a tooltip example later | P3 |
| UX-16 | F5/F6 tooltips do not name the destination (UX review) | "Copy 2 marked items to …/Release (F5)" | P2 · B25 |
| UX-17 | Pinned "+" pins the current folder at once, without a visible result | brief notice "Pinned: Documents" | P3 |
| UX-18 | Search dialog is dense (two path lists, RegExp, "Query to clipboard"); fine for experts, heavy for beginners (Ctrl+F filter exists) | after the beta, with feedback | P3 |

![Copy dialog (path redacted) and New Folder dialog](screenshots/beta-review-2026-12/copy-dialog.png)
![New Folder dialog](screenshots/beta-review-2026-12/new-folder-dialog.png)
![Settings showing an unexpected "page has been changed" question](screenshots/beta-review-2026-12/settings-unexpected-prompt.png)

Everyday workflows checked live: browsing, marking with Insert/Space,
F5 copy to the other panel with the overwrite dialog, F8, Shift+Del, F7,
Quick View on photos, one-panel mode, Settings pages, Search, the image
viewer and Edit mode. Drag and drop, archives, batch rename, tabs and the
Synchronizer were checked by the existing suites and the UX review (R).
Keyboard use is strong; mouse use depends on the mode (FS-4). Accessibility
(screen readers, keyboard-only dialogs) was not tested (N).

---

## 6. Image viewer (3.5)

![Viewer](screenshots/beta-review-2026-12/image-viewer.png)
![Editor](screenshots/beta-review-2026-12/image-editor.png)

The viewer and editor were reviewed and tested in six owner rounds
(D-037 to D-044); all owner checks passed for 0.3.0. This review found few
new items:

| ID | Finding | Proposal | Prio · decision |
|---|---|---|---|
| IV-1 | British spelling in the editor ("Colour", "Auto Colour", "Colour Noise", "folder colour") while the rest uses "Color" | US English (B14) | P1 · B14 |
| IV-2 | Edit header: zoom −/+ as filled squares, Paste edits as a clipboard icon without label | line icons; label or tooltip "Paste Edits" | P2 · B25 |
| IV-3 | Wide-gamut photos (Display P3, Adobe RGB; iPhone photos) are converted to sRGB and back when saved, so colours outside sRGB are clipped, also for a crop-only edit (REVIEW-2026-12 M15, still open) | known limitation for the beta; fix after it | P3 |
| IV-4 | Owner checks waiting for sample files (T4 RAW, T12 large photos) | as planned | R |
| IV-5 | The viewer establishes reusable conventions: header bar with grouped commands, notices over the content, floating controls in full screen, safe write sequence, one Undo | write them into the design guide (IC-9) for later PDF/media viewers | P2 · B14 |

Integration: the viewer feels like part of Panero (same colours, Panero's
icon setting, Undo, marks shared with the panel). Its look is more modern
than the main window, which is the argument for IC-1 and IC-3.

---

## 7. Reliability and user confidence (3.6)

![Trash question (left) and permanent delete question (right)](screenshots/beta-review-2026-12/trash-vs-delete.png)

**RL-1 — Trash silently becomes permanent delete** · P0 · Low · C · B16
- *Now:* `ListPanelFunc::deleteFiles` sets
  `moveToTrash = moveToTrash && files()->canMoveToTrash(...)`, and
  `canMoveToTrash()` is `isLocal()`. On SFTP, SMB, FTP, WebDAV and inside
  archives F8 ("Trash" on the key bar) deletes permanently. The question is
  "Do you really want to delete these items?" — nearly the same as the
  Trash question — and with Settings › "Confirm Delete" off there is no
  question. (The image viewer already asks "Trash is unavailable here.
  Delete … permanently?".)
- *Proposal:* when the Trash is not available, always ask, whatever the
  confirmation setting: "The Trash is not available on this location.
  Delete 2 items permanently? This cannot be undone." with "Delete
  Permanently" and Cancel as the default; the key bar shows "Delete" on
  such locations. *Alternative:* F8 refuses there and points to Shift+Del.

**RL-2 — The permanent delete question does not say "permanently"** · P1 ·
Low · O · B15
- Both questions use the same warning triangle and "Do you really want…".
  *Proposal:* Trash: "Move 2 items to the Trash?" (or no question, B15);
  permanent: "Delete 2 items permanently? This cannot be undone." with
  "Delete Permanently".

| ID | Finding | Proposal | Prio · decision |
|---|---|---|---|
| RL-3 | Trash on a cloud drive (rclone FUSE mount, a local path) was never checked: KIO may create `.Trash-1000` inside the cloud drive, or download the file into the home Trash (N) | test with an rclone local remote and one real drive; then decide (refuse, or delete with the provider's own trash) | P1 · B22 |
| RL-4 | Cloud sign-in, browsing, offline files and reconnect were tested only with simulated remotes, never with a real account (R) | one disposable OneDrive and one Google account signed in by the owner, the existing `test-panero` folder rule | P1 · B22 |
| RL-5 | Temp folder default `/tmp/krusader.tmp`, shared with Krusader | `/tmp/panero-<user>` or the XDG runtime/cache folder | P2 · B07 |
| RL-6 | Report a Problem replaces the home folder with "~", but log lines can contain other paths (`/media/<user>/…`), file names and drive names | also mask `/media`, `/run/media`, `/run/user/<id>`; say in the dialog that the text can be edited before sending | P2 · B25 |
| RL-7 | F4 on an SFTP file: whether a local-only editor's save reaches the server is unverified (UX review) | test with a local sshd; document the result | P1 · B23 |
| RL-8 | Failure paths not verified in this review: disk full, USB unplugged during copy, network drop, read-only target, permission denied (KIO handles them; tests exist for some, R) | one scripted round with tmpfs, a loop device and a local sshd before the RC | P1 · B23 |
| RL-9 | Upgrade 0.1.2/0.3.0 → beta is tested (test-deb, R); .deb and AppImage on the same system are not (shared settings, shared D-Bus name: the second start hands its files to the first, even if it is the other package) | test and document | P1 · B23 |
| RL-10 | No crash dialog on GNOME (DrKonqi missing; Panero saves settings on a signal, R) | README: how to get a backtrace (`coredumpctl`, run from a terminal) | P1 · B24 |

Good and to keep: overwrite questions show both files with dates and the
size difference; Undo covers copy, move, rename, trash and rotations; the
viewer's saves are atomic and verified (D-038); the cloud key is in the
desktop keyring, not in files (D-016); no telemetry.

---

## 8. Performance and responsiveness (3.7)

Measured on the stage build under Xvfb (single runs, same machine as the
earlier reports):

| What | Result | Note |
|---|---|---|
| Start to main window mapped (warm, existing profile) | 325–328 ms (3 runs) | O |
| Start to first-start assistant (new profile) | about 340 ms | O |
| Open a folder with 20,000 files (details view) | about 0.3 s until the status bar settled | O; includes the polling interval |
| Memory | 178 MB idle; 198 MB with the 20,000-file folder | O, RSS |
| Quick View text preview while moving the cursor | 152 ms median | R, UX review |
| Viewer: 24 MP export 0.4 s, tone step 16 ms at 4K, 100 MP save 2.1 s | | R, LOG V4/V5.1 |

No blocking or stutter was seen. Nothing needs optimising before the beta.

| ID | Finding | Prio |
|---|---|---|
| PF-1 | Google Drive with rclone's shared client takes 17–35 s per listing (D-017); the "own client ID" option exists | known limitation text · P2 · B24 |
| PF-2 | REVIEW-2026-12 M14 (one global thread pool for I/O and CPU work) and L5 (5 s cloud polling) are still open | P3 |
| PF-3 | Not measured: thumbnails of a large photo folder, cloud listings, fractional scaling, a cold start after reboot | measure in the RC round (B23) |

---

## 9. Packaging and distribution (4.1)

### 9.1 The Debian package today (R, C)

- 35.7 MB, 43,876 files; built in a clean `ubuntu:24.04` container,
  lintian clean; `test-deb.sh` 118 pass / 1 skip: install, coexistence with
  the distro `krusader`, upgrade from 0.1.2, purge without leftovers.
- Depends on noble's Qt 5.15 and KF 5.115; Recommends kio-extras,
  thumbnailers, GStreamer, fuse3, a keyring; rclone is bundled (pinned).
- Works on Ubuntu 24.04 and its derivatives only (Zorin OS 18, Linux Mint
  22, Pop!_OS 24.04, elementary OS 8, KDE neon 24.04 *expected*). Verified:
  Ubuntu 24.04 containers and the owner's Zorin 18.1 desktop.
- Settings are separate from Krusader (`~/.config/panerorc`,
  `~/.local/share/panero/`); both can be installed together.

### 9.2 Plan for an AppImage (PK-1, P1, B03–B05)

| Step | What | Done when |
|---|---|---|
| 1 Spike | `linuxdeploy` + `linuxdeploy-plugin-qt` in an `ubuntu:24.04` container from the same CMake install as the .deb; static type-2 runtime (no libfuse2 needed) | Panero starts from the AppImage on a clean Ubuntu 24.04 VM and lists the home folder |
| 2 KDE parts | bundle the KIO worker launcher and workers (file, trash, sftp/smb/fish from kio-extras, thumbnail and its creators), `krarc`/`iso`, KTextEditor KPart and syntax data, KImageFormats, Poppler, Exiv2, TurboJPEG (static already), Breeze icons (or an icon `.rcc`), Panero's Papirus subset, Inter, Panero Line; `AppRun` sets `XDG_DATA_DIRS`, `QT_PLUGIN_PATH`, `PANERO_PLUGIN_DIR` | F3/F4 viewer and editor, archives, thumbnails, SFTP with a password prompt, Trash, Quick View text/PDF/image work |
| 3 Risky parts | KIO services found through D-Bus activation (`kiod5`, password server) are not available from inside an AppImage; GStreamer plugins (Quick View media) do not mix well between bundle and system | decide per part: bundle, use the system, or switch off with a clear message; list it |
| 4 Integration | `.desktop`, icons, MIME types and the viewer launcher inside; menu integration through Gear Lever or AppImageLauncher (documented, not built in); update information `gh-releases-zsync` for `appimageupdatetool`/Gear Lever | the AppImage appears in the menu after integration and opens images with the viewer |
| 5 CI and release | job in `release.yml` after the .deb; `Panero-0.4.0-x86_64.AppImage` + `.zsync` + `SHA256SUMS`; licence texts and a source list inside | release assets complete, checksums verified |
| 6 Test | the smoke test (start, browse, copy/move/trash/undo, archive, search, Quick View, viewer edit and save, SFTP to a local sshd, rclone local remote) on the matrix in 9.3 | all rows marked verified or listed as limitations |

Choices for the owner: **base system** — Ubuntu 24.04 (glibc 2.39: Ubuntu
24.04+, Mint 22+, Zorin 18, Debian 13, Fedora 40+; recommended, same code
as the .deb) or Ubuntu 22.04 (also Zorin 17/Mint 21, but older Exiv2,
Poppler and KF5 than the code is tested with) (B04). **Updates** — embedded
zsync update information, release notes and What's New; no in-app update
check for the beta (B05). Expected size 120–180 MB (A).

**Licence obligations (PK-3, P1):** the AppImage redistributes LGPL (Qt,
KF5) and GPL (Poppler, kio-extras, Papirus) binaries. Ship their licence
texts and a list of the exact source packages and versions (or a source
archive) with each release; keep `SHA256SUMS`; `LICENSING.md` gets an
AppImage section. Optional: sign `SHA256SUMS` (B05).

**Other formats:** Flatpak needs the KDE 5.15 runtime, which is end of life;
Snap, a PPA or AUR add maintenance without a clear gain now. A .deb plus an
AppImage is enough for the first beta (PK-7, rejected for now).

**Coexistence:** .deb and AppImage share `~/.config/panerorc` (intended);
removing the AppImage is deleting the file, settings stay; Krusader is not
touched by either. Users get updates through the GitHub release page, the
.deb through a manual download (no apt repository, D-025), the AppImage
through its update information.

### 9.3 Environments to test (PK-4, B23)

| Environment | Session | Package | Today |
|---|---|---|---|
| Zorin OS 18.1 (GNOME based) | X11/XWayland (Panero uses xcb on Zorin, D-031) | .deb, AppImage | .deb verified by the owner (0.3.0); AppImage not built |
| Ubuntu 24.04 GNOME | Wayland | .deb, AppImage | container install only (no desktop test) |
| Linux Mint 22 Cinnamon | X11 | .deb, AppImage | not tested |
| Kubuntu 24.04 (Plasma 5.27) | X11 and Wayland | .deb | not tested |
| Fedora 41/42 KDE Plasma 6 | Wayland | AppImage | not tested |
| Fedora Workstation (GNOME) | Wayland | AppImage | not tested |
| Debian 13 GNOME | Wayland | AppImage | optional |

Only the first row may be called verified today. The release notes list
the environments that pass the smoke test and nothing else.

---

## 10. Public-facing presentation (4.2)

| ID | Finding | Proposal | Prio · decision |
|---|---|---|---|
| PR-1 | README explains the Krusader relationship well but not *why* Panero exists, who it is for, what is different, what a beta means, or how to give feedback; install covers the .deb only; screenshots predate the viewer | sections: what and why (3 sentences), highlights with 4–6 current screenshots (panels light/dark, one panel, Quick View, viewer, editor), install (.deb, AppImage), supported and tested environments, beta limitations, feedback, Krusader relationship, licence | P1 · B24 |
| PR-2 | No issue templates; Discussions off | templates "Problem" (asks for Help › Report a Problem text) and "Idea"; Discussions for questions and feedback | P1 · B24 |
| PR-3 | No known-limitations list; release notes live in `dev/release-notes/` | beta release notes with "What's new since 0.1.2", "Known limitations", "How to report" | P1 · B24 |
| PR-4 | Screenshots are from 0.1.x | regenerate with `make-screenshots.sh` (container, demo user) after B08–B21 | P1 · B24 |
| PR-5 | Repository description says "tuned for Zorin OS / Ubuntu 24.04"; no topics, no social preview | "A modern twin-panel file manager for Linux, based on Krusader" + topics (file-manager, qt, kde, linux, twin-panel) + preview image | P2 · B24 |
| PR-6 | The user guide is a Markdown file in the repository only | link it from Help (B17) and the README | P2 · B17 |
| PR-7 | The name is not trademark-cleared (README says so) | the owner may want a quick search before announcing widely | P2 · info |
| PR-8 | No privacy/security note | short `SECURITY.md`: how cloud sign-ins are stored, no telemetry, how to report a vulnerability | P2 · B24 |

---

## 11. Release strategy and versioning (4.3)

**History:** `0.1.0~preview.1`–`13` (GitHub pre-releases), 0.1.1, 0.1.2,
0.3.0 (published 2026-12-03, "Latest"); 0.2.0 exists as a tag only; test
builds `X.Y.Z~dev.N` (local, tagged `vX.Y.Z-dev.N`).

**Recommendation (B01, B02):**

- The first public beta is **0.4.0**, published as a normal GitHub release
  titled **"Panero 0.4.0 — Public Beta"** and marked Latest (a GitHub
  pre-release would leave 0.3.0 as "Latest" on the landing page).
- Test builds before it: `0.4.0~dev.N` (owner pages), release candidates
  `0.4.0~rc.N` (both packages, the test matrix). Fixes during the beta:
  0.4.1, 0.4.2; larger steps 0.5.0. **1.0.0** is the first stable release,
  with its own criteria later.
- The About dialog and What's New show "Beta" (a build setting, so 1.0 drops
  it without code changes).
- Why not `1.0.0-beta.1`: it promises the 1.0 feature set and turns every
  later change into "beta.N". Why not 0.3.1: the scope is more than small
  fixes, and the first public beta deserves its own number.

**Release acceptance criteria (B27):**

1. All P0 items closed; every approved P1 item done or listed as a known
   limitation.
2. `ctest` and all window suites pass on the release candidate;
   `test-deb.sh` passes (install, upgrade from 0.1.2 and 0.3.0,
   coexistence, purge).
3. The AppImage smoke test passes on at least four rows of 9.3, including
   Zorin 18 (owner), one KDE Plasma and one Wayland session.
4. A fresh profile on Zorin: from the assistant to a usable window with
   visible file names in under a minute (owner).
5. Delete paths verified: Trash, permanent delete, Trash unavailable;
   failure round (RL-8) gives clear messages and no false success.
6. Cloud verified with at least one disposable account, or the Cloud
   section is labelled "beta" in the app and the notes (B22).
7. No new GUI freeze above 250 ms in the freeze tests; start under 1 s.
8. README, release notes, known limitations, install instructions for both
   formats, issue templates, `SHA256SUMS`, licence and source notices.
9. The owner's final check of the release candidate packages on Zorin.

**Can ship as known limitations:** Linux x86_64 only (no Windows build in
the beta); English interface (B06); Google Drive slow without an own
client ID; wide-gamut photos clipped when edited (IV-3); Krusader 2.9
(Qt 6) changes not included; native Wayland outside Zorin less tested;
screen readers not tested; the Advanced settings pages are Krusader's.

---

## 12. Consolidated priorities

IDs link to the sections above; "UXR" items are from the earlier UX review
(section 13). Complexity: L low, M medium, H high.

**P0 — release blockers**

| ID | Item | Cx | Decision |
|---|---|---|---|
| FS-1 | First window size on Linux; Name column collapsed | L | B07 |
| RL-1 | F8 Trash → silent permanent delete where there is no Trash | L | B16 |

**P1 — before the public beta**

| ID | Item | Cx | Decision |
|---|---|---|---|
| FS-2 | Enter on "Start Panero" opens ".." (desktop check X2) | L | B07 |
| FS-3 | One-page assistant with three ways of working; same choice in Quick Settings | M | B08 |
| FS-4 | Default way of working | L | B09 |
| FS-5 | Pin Documents, Downloads, Pictures | L | B10 |
| WD-1 | One term per concept | L–M | B11 |
| WD-2 | "Mark" everywhere | L | B12 |
| WD-3 | Status bar counts | L | B13 |
| WD-4, IV-1 | US English, "…", capitalisation, writing guide | L | B14 |
| WD-5 | Window titles | L | B07 |
| WD-6, RL-2 | Delete and Trash questions | L | B15 |
| WD-7 | Language of the beta | L | B06 |
| IC-1 | Panero Line as default icons | L | B18 |
| UX-1 | Name column minimum width | L | B07 |
| UX-2 | "Feed to listbox" and Search title | L | B11 |
| UX-6 | Unexpected "page has been changed" | M | B07 |
| UX-8 | Doubled shortcut in tooltip | L | B07 |
| UX-9 | Help › User Guide | L | B17 |
| RL-3, RL-4 | Cloud: Trash on a drive, real-account round | M | B22 |
| RL-7, RL-8, RL-9 | Remote edit, failure round, deb+AppImage coexistence | M | B23 |
| RL-10 | How to report a crash | L | B24 |
| PK-1…PK-5 | AppImage, updates, licences, test matrix, .deb statement | H | B03–B05, B23 |
| PR-1…PR-4 | README, templates, notes, screenshots | M | B24 |

**P2 — recommended polish (if it fits; B25 bundles the ones without their
own decision)**

FS-6 hidden files (B10) · WD-9 Krusader names · WD-10 jargon (defaults
part) · IC-2 toolbar contents (B19) · IC-3 menu icons (B18) · IC-4 sidebar
and hidden-files buttons · IC-5 sidebar scroll bars (B07) · IC-6 check
badge (B20) · IC-7 rwx column (B21) · IC-8 viewer icons · IC-9 design
guide (B14) · UX-2 search result columns · UX-3 comparison texts · UX-4
copy dialog · UX-5 New Folder · UX-10 root mode · UX-11 terminal shown ·
UX-13 bookmark groups · UX-16 destination in F5/F6 tooltips · IV-2 edit
header icons · IV-5 viewer conventions in the guide · RL-5 temp folder
(B07) · RL-6 report privacy · PF-1 Google note · PR-5 repository page ·
PR-6 guide link · PR-7 name check · PR-8 SECURITY.md.

**P3 — after the beta, with feedback**

UX-7 Settings restructuring · UX-12 Krusader key table · UX-14 import
summary · UX-15 teach the second panel · UX-17 pin notice · UX-18 simpler
search · WD-8 "No jobs" (fixed with B07 if trivial) · IV-3 wide gamut ·
PF-2 thread pools and polling · translations (German first, then a
translation workflow) · cloud state explanations (UXR-6) · accessibility
round with Orca.

**P4 — long-term or optional**

Formatted Markdown in Quick View (UXR-10) · PDF and media viewers with the
viewer's conventions (IV-5) · histogram and print sizes
(`IMPROVEMENTS.md`) · Photo view per panel (M10) · a move to Qt 6/KF6 when
the target distribution ships KF6 · Windows round.

**Rejected or not recommended**

| Item | Why |
|---|---|
| F5 = Reload like Dolphin (UXR profile 3) | F5/F6 copy/move is the commander convention Panero is built on; Ctrl+R reloads |
| Automatic previews of remote or cloud files (UXR boundaries) | conflicts with D-018 and the cloud rule (never read cloud files automatically) |
| A toolbar button per file type, a beginner settings system, a "Krusader compatible" preset (UXR boundaries) | clutter, duplicated settings, hidden differences — agreed with the UX review |
| Flatpak, Snap, PPA, AUR now | KF5 Flatpak runtime is end of life; extra maintenance without a clear gain |
| Rewriting Krusader's DocBook handbook | the user guide replaces it (B17) |
| An in-app updater that downloads and installs | security and maintenance cost; package and AppImage tools do this |
| Removing the Ext column or the function-key bar | proven commander features; they cost little space |
| Settings redesign before the beta | too large for the beta; P3 |
| Renaming F8 to "Delete" in the normal case | Trash is the safe default; only where there is no Trash (RL-1) |

**Quick wins** (small change, large effect): FS-1 window size · FS-5 pins
· IC-1 Panero Line default · WD-3 status bar · WD-5 titles · UX-2 "Show in
Panel" · UX-8 tooltip · RL-2 delete wording · IV-1 spelling · IC-5 sidebar
scroll bars · RL-5 temp folder · UX-11 terminal shown · PR-2 issue
templates.

---

## 13. The earlier UX review, item by item

`UX-REVIEW-2026-12.md` (another agent, 2 December, on `0.3.0-dev.2`) is
kept unchanged as a historical assessment. Every recommendation is mapped
here. Its observations were accurate for the build it used and still apply
to 0.3.0 unless noted.

| UXR | Recommendation (source) | Still accurate? | Verdict | Here |
|---|---|---|---|---|
| 1 | Shorten first start: two previews, Start here, Customize (P1) | yes | **Agree, different design:** three cards (two panels classic, two panels commander, one panel) on one page, no preselection; drives/cloud out of the assistant | FS-3, FS-4 · B08, B09 |
| 2 | Make transfer targets legible: "2 marked", destination in Copy/Move tooltip, check badge (P1) | yes | **Agree, split:** status wording P1; tooltip destination and check badge P2 | WD-3, UX-16, IC-6 · B13, B20 |
| 3 | File names first in search results; "Feed to listbox" → "Open Results in New Tab" (P1) | yes | **Agree:** wording P1 ("Show in Panel"), columns P2 | UX-2 · B11 |
| 4 | Prove critical failure paths: failed Trash, F4 on SFTP (P1) | yes, and worse: Trash *silently* turns into permanent delete on remote places | **Agree, raised to P0** for the delete path; remote edit P1 test | RL-1, RL-7, RL-8 · B16, B23 |
| 5 | Explain comparison outcomes; fix the Synchronizer exit warning (P2) | yes | **Agree** | UX-3 · B11 |
| 6 | Explain and verify cloud status: badge help, disposable account (P2) | yes | **Verification P1, explanations P3** (after feedback) | RL-3, RL-4 · B22 |
| 7 | Make a Linux trial easy: install/update steps beside the download, XDG pins (P2) | yes | **Agree, raised to P1** with the AppImage and README | FS-5, PR-1, PK-1 · B10, B24, B03 |
| 8 | Explain migration at import; keep parent label for grouped pins (P2) | yes | **Label P2, summary P3** | UX-13, UX-14 |
| 9 | Teach the second panel ("Show second panel") (P3) | yes | **Mostly solved by the cards;** rest P3 | UX-15 |
| 10 | Formatted Markdown in Quick View (P4) | — | **P4**, unchanged | P4 list |
| 11 | Avoid: toolbar button per format, beginner settings, auto remote previews, "Krusader compatible" preset | — | **Agree** | Rejected list |
| 12 | Release message: one-minute demo of mark–inspect–copy; single-panel example | — | **Agree as an option** for the announcement (a short GIF in the README) | B24 note |
| 13 | First audience: experienced dual-panel users | — | **Agree with a nuance:** the Zorin forum is mostly Windows switchers; the cards and the classic option make Panero usable for them too | FS-3 |
| 14 | Faint secondary text in the assistant (profile 1) | yes | **Agree** | FS-3 |
| 15 | Google client-ID setup is a poor first task (profile 1) | partly: the own client ID is optional | **Reject as stated;** keep it optional, add a known-limitation note on speed | PF-1 |
| 16 | "Jobs" is where finished transfers are checked (profile 2) | yes | **Agree:** call it "Activity" everywhere | WD-1 · B11 |
| 17 | F5 means Reload in Dolphin (profile 3) | — | **Reject** | Rejected list |
| 18 | Icon-only toolbar gives Compare and Pack equal weight (profile 3) | yes | **Agree** | IC-2 · B19 |
| 19 | Krusader retraining: F1, Shift+F10, Alt+/ Mount Manager (profile 4) | yes | **P3** guide table | UX-12 |
| 20 | Krusader 2.9 users should check features vs the 2.8.1 base (profile 4) | yes | **Agree:** known limitation | Section 11 |
| 21 | Direct SFTP URLs get only listing info in Quick View (profile 5) | yes | **Keep the behaviour** (no automatic remote reads); document | Rejected list |
| 22 | Compare by Content, Compare Folders, Synchronize differ (profile 5) | yes | same as UXR-5 | UX-3 |
| 23 | Unverified: live providers, SFTP write-back, Wayland, fractional scaling, screen reader, large folders | yes | **Large folders measured** (0.3 s for 20,000 files); the rest goes into B22/B23 or P3 | PF, RL, 9.3 |

---

## 14. Decisions for the owner

The page groups them; the IDs are the same here, on the page and in the
implementation plan. Recommended option first.

| ID | Decision | Recommended |
|---|---|---|
| B01 | Version and name | 0.4.0 "Public Beta" |
| B02 | Kind of GitHub release | normal release, marked Latest, "Beta" in the title |
| B03 | Formats | .deb + AppImage |
| B04 | AppImage base | Ubuntu 24.04 |
| B05 | Updates | AppImage update information + release notes; no in-app check yet |
| B06 | Language | English interface for the beta |
| B07 | Bug and blocker list (FS-1, FS-2, UX-1, UX-6, UX-8, WD-5, WD-8, IC-5, RL-5) | fix all |
| B08 | First-start assistant | one page, three cards, appearance, More options |
| B09 | Preselected way of working | none, the user picks |
| B10 | New-profile defaults | pins Documents/Downloads/Pictures + hidden files off |
| B11 | Terminology and dialog wording (catalogue) | adopt |
| B12 | Mark or select | "Mark" |
| B13 | Status bar | "2 of 11 marked · 57 B" |
| B14 | Spelling, punctuation, writing and design guide | US English, "…", guide |
| B15 | Trash and delete questions | no question for Trash (Undo); explicit permanent question |
| B16 | When there is no Trash | always ask "Delete permanently?"; key bar says Delete |
| B17 | Help | "User Guide" opens the online guide |
| B18 | Default icons | Panero Line, menus included |
| B19 | Toolbar contents | without Compare/Pack/Unpack; Back, Forward, Up |
| B20 | Marked rows | check badge on |
| B21 | Columns for new profiles | hide "rwx" |
| B22 | Cloud before the beta | disposable accounts, owner signs in |
| B23 | Test round | the 9.3 matrix in VMs + failure round |
| B24 | README and GitHub | full rework, templates, Discussions |
| B25 | P2 polish | include what fits without delaying |
| B26 | P3/P4 and rejected items | record in `IMPROVEMENTS.md` as listed |
| B27 | Acceptance criteria (section 11) | approve |

**Desktop checks for the owner (X1–X6)** — on the page with one copy-paste
command that starts the installed Panero with a throw-away profile:
X1 first window size and visible names · X2 Enter on "Start Panero" ·
X3 F9 opens a terminal · X4 Help › Panero Handbook · X5 Settings ›
Advanced browsing without changes · X6 general first impression.

---

## 15. Implementation outline (after the answers)

1. **Stage A — blockers and bugs** (B07, B16): FS-1, FS-2, UX-1, UX-6,
   UX-8, WD-5, RL-1, RL-5, IC-5 with tests → `0.4.0~dev.1`.
2. **Stage B — first start, wording, look** (B08–B15, B17–B21): real-build
   prototype screenshots of the assistant first, then wording via the
   catalogue, icons, defaults → `0.4.0~dev.2` with an owner page.
3. **Stage C — AppImage** (B03–B05): spike, build script, CI job, licence
   files.
4. **Stage D — tests** (B22, B23): VMs, failure round, cloud accounts,
   deb/AppImage coexistence.
5. **Stage E — presentation** (B24): README, guide, templates,
   screenshots, release notes, known limitations.
6. **Stage F — release candidate** `0.4.0~rc.1`, acceptance criteria,
   owner check, publish when the owner says so.

Each stage updates `PLAN.md`, `LOG.md` and the decisions; nothing beyond
the approved decisions is added without asking.

---

## 16. Coverage checklist

| Area | Inspected (code/docs) | Tested live here | Not verified |
|---|---|---|---|
| First start, defaults | yes | yes (clean profile, Xvfb) | real window manager, Wayland |
| Menus, context menu, toolbar, tooltips | yes | yes | — |
| Dialogs: copy, overwrite, trash, delete, new folder | yes | yes | move between devices |
| Settings window, Quick Settings | partly (Panero pages, Advanced General/Panel) | yes | every Advanced option |
| Search | yes | dialog only (driving results without a window manager failed) | results view (R: UX review) |
| Quick View | partly | photo | text/PDF/media (R) |
| One panel, sidebar, pins | yes | yes | — |
| Image viewer and editor | earlier reviews (R) | view and edit opened | sample-file checks T4/T12 |
| Translations | catalogue counts | German locale | other languages |
| Trash/delete logic | yes | dialogs only | remote and cloud locations |
| Archives, batch rename, Synchronizer, tabs, drag and drop | — | — | R: suites and UX review |
| Cloud drives | docs only | — | real accounts (B22) |
| Remote (SFTP/SMB) | code for delete | — | everything else |
| Performance | — | start, large folder, memory | thumbnails, cloud, cold start |
| Packaging (.deb) | control file, logs | — (R: test-deb 118/0/1) | other distributions |
| AppImage | plan only | — | everything |
| Accessibility | — | — | screen reader, keyboard-only dialogs |
| README, guide, GitHub page | yes | — | — |
