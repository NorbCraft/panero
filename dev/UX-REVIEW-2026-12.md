<!--
SPDX-FileCopyrightText: 2026 Panero contributors
SPDX-License-Identifier: GPL-2.0-or-later
-->

# Panero as an everyday file manager

**Product and usability review · Linux · 2 December 2026**

**Aim the initial public release at people who routinely organize files across two folders and already know Total Commander or Krusader.** Panero earns its place when a user can build a batch, inspect an exception without losing the batch, send the marked files to a visible destination and check the result. Someone who mostly opens downloads has much less reason to change file managers.

The largest opportunity is making that workflow understandable on the first attempt. Two small details illustrate the stakes. The blue frame can sit on the only file a copy will *exclude*. Search can find exactly the right files and display two apparently identical names. Both deserve attention ahead of another integrated application.

## What the walkthrough established

The reviewed checkout was `effdde66f` on `feature/viewer-redesign`. Linux **0.1.2** is the published baseline. The live checks used the staged **0.3.0-dev.2** preview on a private 1400 × 900 X11 virtual display, with disposable profiles, a private session bus and generated files. **Observed** means a window or file result checked during this review. **Recorded** means existing project tests or implementation. Switching predictions and priorities are product judgments. [Release and phase status](PLAN.md) · [Earlier functional and packaging checks](TEST-REPORT.md)

| Task | Observed outcome | What it costs the user |
|---|---|---|
| Copy a report in one panel | With Classic mouse selection, Ctrl+C, navigation to the destination and Ctrl+V produced a byte-identical copy. F5 also copied to a chosen folder in the panel suite. | Clipboard habits transfer. F5 offers a shorter route for a pinned or recent destination. |
| Copy a batch and keep inspecting | Marked two text files with Space, moved the cursor to a source file, pressed F5 and confirmed. Both text files arrived in the opposite panel. The source file stayed behind. Ctrl+Q then showed its highlighted code. | Once both folders are open, the transfer needs one command and one confirmation. The user must know which rows that command targets. |
| Rename a delivery | Ctrl+A, Ctrl+M and the pattern `release-[C]` previewed three new names with their extensions. Start applied all three. Undo Last Rename restored the original names on disk. | One preview replaces three individual renames. The visible old/new pairs make the pattern safe to learn. |
| Find and compare | Ctrl+S with `*.txt` found both expected matches. Ctrl+Y opened Synchronize Folders with both panel paths filled in. Compare listed the two common and two one-sided files before any synchronization. | The search needed no advanced options. Exiting the comparison warned that “this data will be lost” after a read-only comparison. An occasional user could reasonably interpret that as their files. |
| Migrate grouped bookmarks | Imported a synthetic Krusader profile containing Client A → Reports and Client B → Reports. Pinned displayed two entries named “Reports”. Both destination URLs survived, and hashes of the original settings and bookmark files matched after import. | Someone using bookmarks by client loses the distinguishing group names at the moment they need to choose. |
| Change working layout | One panel replaced Copy/Move with clipboard actions on the bottom bar. Quick View opened alongside it, closed back to one list and the layout survived restart. The light/dark panel suite passed **63/63** checks, including Trash and destination cancellation. | A single panel is viable for daily work. A user can try two panels or preview without rebuilding their workspace. [Panel checks](scripts/gui-panel-test.sh) |

**Actual screenshot, cropped.** The frame is on `config.cpp`. The two red rows, `notes.txt` and `report.txt`, were the files copied to Release. The bottom status elsewhere in the window said “2 out of 3”. A check beside each marked name and the words “2 marked” would make the same result easier to predict without relying on colour.

![Incoming and Release panels with the cursor on config.cpp and marks on two different files](screenshots/ux-review-2026-12/marked-files.png)

**Actual screenshot, cropped.** Search returned `notes.txt` and `report.txt`. At the initial dialog width the common path used the entire Name column. Showing the filename first would answer “which document?” immediately. A separate location can still distinguish identically named files.

![Two results with identical truncated path prefixes in the Name column and different file sizes](screenshots/ux-review-2026-12/search-results.png)

With Quick View already open, ten arrow-key moves alternating between two small local text files took **151–162 ms, median 152 ms**, from key injection to the app selecting the populated text page. That includes the short wait for the cursor to settle. Keeping rapid navigation free of unnecessary previews is worth preserving. The measurement ends before display repaint. [Quick View controller](../app/QuickView/paneroquickviewcontroller.cpp)

Live provider sign-in, SFTP write-back, native Wayland, fractional scaling, screen-reader use and large-directory latency remain unverified here. Earlier project checks cover archive extraction, overwrite cancellation, local Undo and simulated cloud transfers. Adoption predictions would benefit from watching newcomers attempt the same tasks without prompts. [Functional checks](TEST-REPORT.md) · [Outstanding desktop and cloud checks](PLAN.md)

## Five switching decisions

### 1 · Linux beginner coming from Windows

**Unlikely to switch unaided.** The strongest draw is a familiar clipboard workflow with a preview beside the file. The strongest deterrent is pressing the right button for Properties and unexpectedly changing which file the next operation will affect.

| | Assessment |
|---|---|
| Excellent | One-panel mode puts Copy, Cut, Paste, New Folder and Trash in words along the bottom. A mouse user can discover the verbs before learning the keys. |
| Good | Classic selection gives an immediate context menu. A graphical installer is available for the target distribution, and the assistant explains that choices can be changed later. |
| Could be improved | The five-page assistant asks about appearance and drives before layout and mouse behaviour. The explanations that distinguish marking from opening a menu use faint secondary text. |
| Missing | An immediately usable starter choice combining one list and ordinary right-click, plus familiar entry points for the user's existing Downloads and Documents folders. |
| Potential adoption barriers | Finding the correct amd64 package on GitHub and installing later updates manually both take initiative. A browser sign-in may feel familiar, but the optional Google client-ID setup is a poor first task for this audience. |

**Top three changes** — offer the one-panel/Classic start, seed familiar places and show the graphical install/update route beside the download.

### 2 · Intermediate dual-panel user

**Likely to switch today.** The strongest draw is preserving a working set while inspecting another file and copying to the other side. The strongest deterrent for someone who organizes cloud files daily is uncertainty about when a transfer has reached the provider.

| | Assessment |
|---|---|
| Excellent | Persistent marks, F5/F6 and reversible batch rename work together. The destination stays in view and the next batch can use the same folder pair. |
| Good | Quick View previews a file in place. The panel outline makes the active side legible in light and dark. Jobs brings local and cloud transfers together, and Quick Settings puts density and appearance within reach. |
| Could be improved | The active-panel border and cursor are distinct, but the count “2 out of 3” leaves its meaning implicit. “Jobs” is also where one checks the recent outcome of a transfer that has already finished. |
| Missing | A short, visible explanation of the difference between a local offline copy, an upload in progress and a provider-confirmed result, at the point where a user checks a file. |
| Potential adoption barriers | Real-account recovery and performance on this user's own drive remain a bigger switching question than the length of the feature list. |

**Top three changes** — clarify the marked target, explain cloud states where they appear and exercise reconnect and upload confirmation with a disposable provider account.

### 3 · Regular Linux user new to two panels

**Worth a trial as a second file manager.** A stable single list with Quick View and a destination picker is a credible everyday alternative. The strongest reason to stay with Files, Nemo, Dolphin or Thunar is that a routine open or copy already works with familiar gestures. Dolphin users can already split a view. [GNOME Files copy workflow](https://help.gnome.org/gnome-help/files-copy.html) · [Dolphin split view](https://docs.kde.org/stable_kf6/en/dolphin/dolphin/command-reference.html)

| | Assessment |
|---|---|
| Excellent | Hiding a panel preserves its location and tabs. Previewing a document, then returning to the same list, asks little of a single-panel user. |
| Good | Pins, editable paths, sorting and tabs support ordinary navigation. The one-panel destination picker includes recent and pinned folders. |
| Could be improved | “One Panel” names the current choice poorly as an invitation to *open a second folder*. One-panel layout and Classic selection are separate decisions. F5 also means Copy here and Reload in Dolphin. |
| Missing | An in-context example of placing Downloads on one side and an archive folder on the other, followed by a second copy without navigating again. |
| Potential adoption barriers | An icon-only toolbar gives Compare and Pack similar prominence to switching layouts. The user may never discover the workflow that justifies the extra controls. |

**Top three changes** — pair familiar startup choices, name the destination in the layout/copy hints and expose common Linux folders in Pinned.

### 4 · Experienced Krusader user

**A realistic side-by-side trial for a 2.8.1 user. Replacement depends on their bookmarks, shortcuts and remote editor.** The strongest draw is keeping search, archives, synchronization and user actions while gaining batch rename, cloud drives and unified activity. The strongest reason to stay is a daily workflow that fails to migrate intact.

| | Assessment |
|---|---|
| Excellent | The Synchronizer used both open locations and produced an inspectable comparison. Krusader and Panero can coexist with separate configurations, making a real trial feasible. |
| Good | Classic selection, the classic menu bar, advanced settings and configurable shortcuts are available. The project records archive round trips and KDiff3 handoff. SFTP connections and user actions have entry points. |
| Could be improved | Ctrl+D opens the flat Pinned list. After the test import, choosing between two entries named “Reports” meant remembering their order or checking their paths. F1 opens a shortcut list, Shift+F10 opens the context menu and Alt+/ opens the now-unlisted Mount Manager. These are concrete retraining costs. |
| Missing | An import summary saying what was copied, flattened or omitted, including separately stored Krusader toolbar/shortcut overrides. Show how to verify one custom action before depending on it. |
| Potential adoption barriers | F4 can pass a raw non-local URL to an external editor. A local-path-only editor may fail on SFTP or archive entries. The write-back backport awaits an owner decision. Krusader 2.9 users should also check their required features against the 2.8.1 base. [Importer](../app/paneroimport.cpp) · [Bookmark handling](../app/paneronavigation.cpp) · [Backport decisions](BACKPORTS.md) |

**Top three changes** — disclose migration differences, disambiguate imported bookmarks and verify a remote edit through save, disconnect and reopen. A working connection dialog alone cannot establish replacement parity.

### 5 · Technical user new to commander workflows

**Likely to adopt for release preparation or triage before making it the default.** The strongest draw is seeing two inputs, previewing a config file and comparing folders without repeatedly supplying paths to other tools. The strongest reason to stay with a terminal and a conventional file manager is that scripts already win on repeatability.

| | Assessment |
|---|---|
| Excellent | Quick View showed highlighted source at the cursor. The Synchronizer picked up both folder roots and showed what differed in a single comparison. |
| Good | Copy Path, Open Terminal Here and external comparison give useful exits to existing tools. Search can open its matches as a new virtual tab for subsequent work. |
| Could be improved | Search hides the distinguishing filename on long paths. Its “Feed to listbox” button gives little indication that it opens results in a tab. Compare by Content, Compare Folders and Synchronize Folders answer different questions. [Search result action](../app/Search/krsearchdialog.cpp) |
| Missing | Clear action wording for taking a search result set back to a panel and a short explanation of which comparison previews changes before applying them. |
| Potential adoption barriers | The local code-preview workflow has a real boundary. Direct SFTP URLs only get listing information in Quick View. A mounted cloud path can instead offer an explicit Load action. Remote editing also needs verification. [Preview handling](../app/QuickView/paneroquickview.cpp) |

**Top three changes** — make search results identifiable and actionable, distinguish the comparison commands and verify remote editing with a local-path-only editor.

## What to build first

These are proposals for file-manager planning. The approved viewer/editor phase retains its place. Complexity estimates cover the proposed scope, including verification. The user numbers refer to the five profiles above.

| Priority | Improvement and status | User value and a practical acceptance check | Users | Complexity |
|---|---|---|---|---|
| P1 | **Shorten first start** · improve existing assistant | Lead with two previews, “One list, right-click for menu” and “Two lists, right-click to mark”. Offer Start here and keep independent controls under Customize. Check whether a newcomer can open Properties on the first attempt. | 1, 2, 3, 5 | Medium |
| P1 | **Make transfer targets legible** · improve existing marks and F-key hints | Say “2 marked”, name the destination in the Copy/Move tooltip and try the existing check badge with first-time users. Test in both themes and with keyboard or screen reader. Can the user predict which two files move while a third has focus? Keep the expert gesture and existing preferences. | All | Medium |
| P1 | **Show filenames first in search results** · improve existing results | Put the basename in Name and the parent in Location, with the full path available. Rename “Feed to listbox” to “Open Results in New Tab”. Test long shared prefixes and identical basenames in different folders. | 2, 3, 4, 5 | Medium |
| P1 | **Prove critical failure paths before advertising parity** · existing backlog | Narrow the first pass to failed Trash on a read-only location and external F4 on SFTP. Verify the visible error, original bytes and saved remote contents after reconnect. If a combination needs a particular editor, say so. Decisions on the pending backports stay with the owner. | 2, 4, 5 | High |
| P2 | **Explain comparison outcomes** · improve existing commands | Distinguish “compare file contents”, “mark folder differences” and “preview synchronization” in tooltips. On closing a comparison, name the unsaved comparison results and explain that closing leaves the files intact. | 2, 4, 5 | Low |
| P2 | **Explain and verify cloud status** · existing Jobs and planned account tests | Put “Available here” and “Upload confirmed” in badge help, linked to the drive's existing activity. Test offline copy, interrupted upload and reconnect against one disposable account before extending to others. | 1, 2, 4, 5 | Medium |
| P2 | **Make a Linux trial easy** · improve install guidance and pins | Put the supported distribution, architecture, graphical update steps and coexistence note together beside the package. Offer existing XDG Downloads and Documents as first-run pins, respecting translated paths and saved lists. | 1, 2, 3 | Low |
| P2 | **Explain migration at import** · new summary on existing importer | List what transferred and which customizations need checking. Preserve the parent label for ambiguous pins, for example “Client A / Reports”. Verify against a nested bookmark fixture and an external shortcut override. | 4 | Medium |
| P3 | **Teach the second panel at the point of use** · improve existing layout switch | Use “Show second panel” when one list is visible. Its help can illustrate one repeated copy between two named folders. Check whether someone can return to their original layout unaided. | 1, 3, 5 | Low |
| P4 | **Try formatted Markdown in Quick View** · new experiment within the longer-term preview vision | For folders of release notes, test an optional rendered view beside the source. Keep preview local and cheap. Pursue it only if readers can identify the right document faster than in today's text view. | 2, 5 | Medium |

## Product boundaries and release position

**Protect the parts that reinforce each other.** Keep persistent marks, a visible destination, reversible local operations, preview on demand and a way back to the same folder and cursor. The labelled bottom bar teaches shortcuts while doing real work. The single-panel layout, advanced settings behind one entry point and F1's searchable shortcut list already support learning in stages. The five-page welcome sequence currently asks people to make the most unfamiliar choices before experiencing their benefit. [User guide](../USER-GUIDE.md) · [First-start assistant](../app/Dialogs/panerofirststart.cpp)

**Keep the integrated tools close to a file decision.** Quick View already has image, text/code, archive, PDF and media paths. PDF paging and media controls exist. The separate image viewer and lightweight editor are present in local development builds. The crop rework, further adjustments and the later per-panel Photo view have an existing plan. Dedicated audio/video and PDF applications are longer-term intentions. A good test for each is whether it helps the user identify, select or safely change a file and return to the same working set. [Quick View](../app/QuickView/paneroquickview.cpp) · [Viewer plan](IMAGE-VIEWER-PLAN.md) · [Current phase](PLAN.md)

**Deliberately avoid** a permanent toolbar button for every format, a second settings system for beginners, automatic remote preview downloads and a universal “Krusader compatible” preset that conceals migration differences. Each would add clutter, duplicate settings, consume bandwidth or invite reliance on unverified behaviour. Keep Open With, the terminal and specialist editors easy to reach. Defer more package formats until demand on a specific distribution justifies maintaining them.

**Release message.** A one-minute demonstration can show someone marking two files, inspecting a third, copying the marked pair and verifying the result. Pair that with a single-panel example for people coming from Explorer or Files. Experienced dual-panel organizers are the best initial audience. Beginners need a shorter path to familiar controls, and Krusader specialists need evidence that their specific workflow survives the move. Those two groups are underserved for different reasons.
