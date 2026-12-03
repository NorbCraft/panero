<!--
SPDX-FileCopyrightText: 2026 Panero contributors
SPDX-License-Identifier: GPL-2.0-or-later
-->

# Wording catalogue for the public beta — December 2026

Companion to [BETA-REVIEW-2026-12.md](BETA-REVIEW-2026-12.md). Every row
is a proposal; nothing is changed until the owner answers B11–B17 on the
decision page. Current wording was read in the running 0.3.0 build
(English) and in the code. "Alt." gives a second option where two are
reasonable.

## 1. One term per concept (B11, B12)

| Concept | Use | Do not use | Notes |
|---|---|---|---|
| Moving to the Trash | **Move to Trash** (menu), **Trash** (key bar) | Delete (for F8), "trash" in lower case as a name | Windows: Recycle Bin (`PANERO_TEXT`) |
| Removing for good | **Delete Permanently** | Delete, delete physically | always says it cannot be undone |
| Archives | **Compress…**, **Extract…**, **Extract Here**, **Test Archive** | Pack, Unpack | Total Commander words; Linux desktops say Compress/Extract |
| Marked files | **mark**, **marked**, **Mark All**, **Clear All Marks** | select (for marks), selection | D-009; "selected" stays for the Classic click in the assistant text |
| The left area | **Sidebar** (with Pinned, Cloud, Folders) | Navigation, navigation panel | View › Sidebar |
| Running and finished operations | **Activity** | Jobs, file jobs, transfer activity | D-033 combined activity |
| Servers | **Connect to Server…**, **Disconnect** | New Net Connection, Disconnect from Net | sidebar already says Connect to Server |
| The keys row | **Function key bar** | FN Keys Bar | |
| Folders | **folder** | directory, dir | `<DIR>` in the Size column stays (B21) |
| The two lists | **panel**, **other panel** | side, listbox, list panel | |
| Settings | **Settings**, **Quick Settings** | Konfigurator, configuration (in UI) | |
| Light/dark choice | **Appearance: System, Light, Dark** | "Follow the desktop", "System (follow the desktop)" | one wording in assistant, Quick Settings, Settings |
| Panero's style | **Panero look** | Panero style, Fusion style | hint: "Panero's colors and controls. Off: your desktop's style." |
| Mouse modes | **Commander** (right-click marks) and **Classic** (click selects) | "Panero (like Total Commander)", "Krusader: click selects…" | Krusader's other modes stay under Advanced |
| Admin | **Open as Administrator…** | Start Root Mode Panero | only when `kdesu` exists |

## 2. Writing conventions (B14)

- **US English** (Color, Favorite, Gray). "Colour" in the editor becomes
  "Color". en_GB translations can say Colour.
- **Title Case** for menu items, buttons, tabs and window titles
  ("Save Settings as Default"); **sentence case** for labels, checkboxes,
  tooltips, hints and messages.
- **Ellipsis "…"** (one character) when an action needs more input before
  it runs; never on actions that act at once.
- Questions name the **action, the object and the consequence**: "Delete 2
  items permanently? This cannot be undone." Buttons repeat the verb
  ("Delete Permanently", "Copy", "Move"), never "OK"/"Yes" for a
  destructive action.
- No "Do you really want to…", no "Note:", no exclamation marks.
- Shortcuts are added by the toolkit; tooltips do not repeat them.
- "Krusader" appears only in the import, in About and in the credits.
- Units and counts: "2 of 11 marked · 57 B"; numbers follow the locale.

## 3. Catalogue

IDs W-01… are kept in the implementation plan. *Dec.* = the decision that
covers the row.

### 3.1 First start (B08)

| ID | Where | Current | Proposed | Why |
|---|---|---|---|---|
| W-01 | Assistant title / first heading | "Welcome to Panero" / "Choose a look" | "Welcome to Panero" / "How do you want to work?" | the first question should be the important one |
| W-02 | Assistant hint | "Everything here can be changed later in Settings (Ctrl+,) or with the gear button on the toolbar." | "You can change this at any time in Quick Settings (the gear button)." | shorter; one place |
| W-03 | Theme option | "System (follow the desktop)" | "System" | same word as Quick Settings |
| W-04 | Style checkbox | "Panero style (modern look with Panero's colors)" | "Panero look" + hint "Panero's colors and controls. Off: your desktop's style." | one name (Settings says "Panero's look (Fusion style…)") |
| W-05 | Layout options | "Two panels (like Total Commander)", "One panel (like most file managers)" | cards "Two panels", "Two panels, commander", "One panel" | combine layout and mouse (FS-3) |
| W-06 | Mouse options | "Panero (like Total Commander)" / "Classic (like Windows Explorer and Krusader)" | "Right-click marks files; hold it for the menu. Like Total Commander." / "Click selects a file. Right-click opens the menu." | describe the behaviour, not the origin |
| W-07 | Buttons | "< Back", "Next >" | "Back", "Next" (or no paging, B08) | modern; the arrows are Qt's old default |
| W-08 | Last page | "Panero is ready. The gear button on the toolbar has the most used switches; Settings (Ctrl+,) has everything. This assistant is in Help › First-Start Assistant." | removed (one page); the hint W-02 covers it | |
| W-09 | Import question | "An existing Krusader configuration was found. Panero will replace its current settings with a copy of your Krusader settings…" | checkbox on the welcome page: "Copy my Krusader settings (Krusader's files are not changed)" | one step instead of a message box |

### 3.2 Main menus (B11, B12)

| ID | Menu | Current | Proposed | Why |
|---|---|---|---|---|
| W-10 | File | "Pack...", "Unpack..." | "Compress…", "Extract…" | the context menu already says Compress |
| W-11 | File | "Multi Rename..." | "Multi-Rename…" | the dialog and the guide say Multi-Rename |
| W-12 | File | "Undo Close Tab" (in File) | move to Window (tabs) | where tabs are |
| W-13 | File | "Copy to Other Panel", "Move to Other Panel" | keep | clear |
| W-14 | Edit | "Cut to Clipboard", "Copy to Clipboard", "Paste from Clipboard" | "Cut", "Copy", "Paste" | standard, shorter |
| W-15 | Edit | "Delete" (F8) | "Move to Trash" (F8) and "Delete Permanently" (Shift+Del) | the key moves to the Trash |
| W-16 | Edit | "Select Group...", "Unselect Group..." | "Mark by Pattern…", "Unmark by Pattern…" | marks; "group" is unclear |
| W-17 | Edit | "Select All", "Invert Selection", "Restore Selection" | "Mark All", "Invert Marks", "Restore Marks" | one term (Clear All Marks already) |
| W-18 | Edit | "Find in folder..." (Ctrl+F) | "Find in This Folder…" | Title Case |
| W-19 | Edit | "Compare Folders" / "Compare Setup" | "Mark Differences" / "Mark Differences By" | it marks files; distinguishes it from Compare by Content and Synchronize |
| W-20 | Edit | "Calculate Occupied Space" | "Calculate Folder Sizes" | plain words |
| W-21 | Go | "Root" | "File System Root (/)" | "Root" is ambiguous (root user) |
| W-22 | Go | "Popular URLs..." | "Frequent Folders…" | no "URL" |
| W-23 | Go | "Set Jump Back Point", "Jump Back" | keep | expert feature with a clear pair |
| W-24 | Go | "Pinned Folders", "Pin Current Folder" | keep | |
| W-25 | View | "Detailed View", "Brief View", "Thumbnails View" | "Details", "Compact", "Thumbnails" | Alt. keep "Brief" for Krusader users |
| W-26 | View | "Custom" (Shift+F12) | "Filter…" | it opens a file filter |
| W-27 | View | "Show Previews" | "Show Thumbnails in Lists" | differs from Thumbnails view and Quick View |
| W-28 | View | "Navigation" | "Sidebar" | matches the tooltip and the guide |
| W-29 | View | "Save settings as default", "Apply settings to other tabs" | "Save View as Default", "Apply View to Other Tabs" | Title Case; it is the view |
| W-30 | View | "Select Remote Charset" | "Remote Character Encoding" | plain |
| W-31 | Tools | "Locate..." | "Locate (File Index)…" | says what it uses; Alt. hide when `locate` is missing |
| W-32 | Tools | "New Net Connection...", "Disconnect from Net" | "Connect to Server…", "Disconnect" | same as the sidebar |
| W-33 | Tools | "Start Terminal", "Start Terminal Here" | "Open Terminal", "Open Terminal Here" | the context menu says Open Terminal Here |
| W-34 | Tools | "Start Root Mode Panero" | "Open as Administrator…" (only with kdesu) | plain; UX-10 |
| W-35 | Window | "Duplicate Current Tab" | "New Tab" (opens at the current folder) | what users look for under Ctrl+T |
| W-36 | Window | "Move Current Tab to Other Side", "Close Current Tab" | "Move Tab to Other Panel", "Close Tab" | panel, shorter |
| W-37 | Window | "Swap Panels" / "Swap Sides" | "Swap Folders" / "Swap Panel Positions" | the two are hard to tell apart |
| W-38 | Window | "Toggle Fullscreen Embedded Terminal" | "Maximize Terminal" | plain |
| W-39 | Window | "Save Position" | "Save Window Layout" | what it saves |
| W-40 | Settings | "Show Menubar", "Show FN Keys Bar" | "Show Menu Bar", "Show Function Key Bar" | spelling |
| W-41 | Settings | "Run File Jobs One at a Time" | "Run Copy and Move One at a Time" | no "jobs" |
| W-42 | Settings | "Command Execution Mode Setup" | "Run Commands In" (submenu) | plain; Alt. leave for P3 |
| W-43 | Help | "Panero Handbook" | "User Guide" | B17 |
| W-44 | Help | "About KDE" | "About KDE Frameworks" | users of GNOME desktops wonder why |

### 3.3 Context menu, toolbar, key bar, status (B11, B13)

| ID | Where | Current | Proposed | Why |
|---|---|---|---|---|
| W-45 | Context menu | "Cut to Clipboard", "Copy to Clipboard", "Paste from Clipboard" | "Cut", "Copy", "Paste" | as W-14 |
| W-46 | Context menu | "KDiff3..." | "Compare with KDiff3…" | says what it does |
| W-47 | Toolbar tooltip | "One panel: show one file list instead of two (Ctrl+Alt+O) (Ctrl+Alt+O)" | "Show one file list instead of two" | doubled shortcut (UX-8) |
| W-48 | Toolbar tooltip | "Pack (Alt+Shift+P)", "Unpack", "Compare by Content" | "Compress…", "Extract…", "Compare the contents of two files" | B19 may remove them from the toolbar |
| W-49 | Toolbar tooltip | "Show transfer activity" | "Activity: running and recent operations" | one term |
| W-50 | Key bar (two panels) | Rename F2 · View F3 · Edit F4 · Copy F5 · Move F6 · New Folder F7 · Trash F8 · Terminal F9 | keep; F8 reads "Delete" only where there is no Trash (B16) | proven |
| W-51 | Status bar | "0 out of 11, 0 B out of 0 B" | "11 items" (+ " · 19.6 KiB" when files have sizes) | readable |
| W-52 | Status bar | "2 out of 4, 57 B out of 19,6 KiB" | "2 of 4 marked · 57 B" | says what the numbers are |
| W-53 | Status bar | "%1 free out of %2 (%3%) on %4" (tooltip) | "%1 free of %2 (%3%) on %4" | shorter |
| W-54 | Sidebar | "Add a cloud drive or server" (cut off) | "Add a cloud drive" | fits; the + menu offers servers |

### 3.4 Dialogs and messages (B11, B15, B16)

| ID | Dialog | Current | Proposed | Why |
|---|---|---|---|---|
| W-55 | Trash question | "Do you really want to move these 2 items to the trash?" · warning triangle · "Move to Trash" | "Move 2 items to the Trash?" · question icon (or no question, B15) | calm; the action can be undone |
| W-56 | Permanent delete | "Do you really want to delete these 2 items?" · "Delete" | "Delete 2 items permanently? This cannot be undone." · "Delete Permanently" | says it is permanent (RL-2) |
| W-57 | No Trash here | (same as W-56) | "The Trash is not available here (server or archive). Delete 2 items permanently? This cannot be undone." | RL-1 |
| W-58 | Delete virtual items | "…delete these %1 items physically (not just removing them from the virtual items)?" | "Delete 2 files permanently from the disk, not only from these search results?" | plain |
| W-59 | Copy/Move | "Copy 2 files to:" (also for folders) · "F2 Queue" · "OK" | "Copy 2 items to:" · "Queue (F2)" · "Copy" | items; verb on the button |
| W-60 | New Folder | "Folder's name:" (pre-filled with the file under the cursor) · "OK" | "New folder name:" (empty) · "Create" | UX-5 |
| W-61 | Synchronizer exit | "The synchronizer window contains data from a previous compare. If you exit, this data will be lost. Do you really want to exit?" | "Close the comparison? The results will be cleared; your files are not changed." · "Close" / "Keep Open" | "data will be lost" sounds like files |
| W-62 | Root mode | "Improper operations in root mode can damage your operating system. Furthermore, running UI applications as root is insecure…" | "Panero will run with administrator rights. Mistakes can damage the system. Continue?" | shorter |
| W-63 | Root mode missing | "Cannot start root mode Panero, %1 not found or not executable. Please verify that kde-cli-tools are installed." | hidden when kdesu is missing (UX-10); otherwise "Administrator mode needs the package kde-cli-tools." | |
| W-64 | Search window title | "Panero::Search" | "Search" | internal name |
| W-65 | Search | "Feed to listbox" (also in Locate) | "Show in Panel" | UX-2; Alt. "Open Results in New Tab" |
| W-66 | Search | "Query to clipboard" | "Copy the search text when opening a result" | says what it does |
| W-67 | Search | "Idle" (status) | "" (empty until a search runs) | |
| W-68 | Search | "Compare by content" (result menu) | "Compare by Content" | Title Case like the menu |
| W-69 | Settings title | "Panero Settings — Panero" | "Settings — Panero" | doubled name |
| W-70 | Settings question | "The current page has been changed. Do you want to apply changes?" | appears only after real changes (UX-6); "Apply the changes on this page?" · "Apply" / "Discard" | |
| W-71 | Report a Problem | (adds:) | "You can edit this text before you send it. It contains no passwords." | RL-6 |

### 3.5 Settings and Quick Settings (B11, B25)

| ID | Page | Current | Proposed | Why |
|---|---|---|---|---|
| W-72 | Appearance | "Use Panero's look (Fusion style with Panero colors)" | "Panero look" + hint (W-04) | one name, no "Fusion" |
| W-73 | Appearance | "Toolbar icons: System icons / Panero Line" next to "Icon theme: Papirus" | "Toolbar and menu icons: Panero Line / From the icon theme" | two icon settings are confusing; say which is which |
| W-74 | Appearance | "Use the classic Krusader color settings instead" / "The classic colors are in Advanced › Colors." | "Use the classic color settings (Advanced › Colors)" | WD-9 |
| W-75 | Panels | "Thumbnails instead of icons in the details view" | "Show thumbnails in the details view" | shorter |
| W-76 | Panels | "Show a check badge on marked files" | keep (default on, B20) | |
| W-77 | Mouse & Keys | "Selection: Panero: click moves the cursor, right click marks" | "Mouse: Commander — right-click marks" / "Classic — click selects" | W-06 |
| W-78 | Mouse & Keys | "Hold feedback: Pie next to the pointer" | "Menu delay indicator: Circle next to the pointer" | "pie" is jargon |
| W-79 | Mouse & Keys | "Total Commander, Konqueror and custom modes, and the hold time: Advanced › Panel › Selection Mode." | "More mouse modes and the hold time: Advanced › Panel › Selection Mode." | |
| W-80 | Drives & Cloud | "Show the drive list button next to the path" | keep | |
| W-81 | Advanced (tree) | "Krusader's original settings" (description) | "More settings from Krusader, for experts" | |
| W-82 | Advanced › General | "Temp Folder: /tmp/krusader.tmp" | "Temporary folder: /tmp/panero-<user>" | RL-5 |
| W-83 | Advanced › General | "External Terminal: konsole --separate" | the detected terminal, e.g. "x-terminal-emulator" | UX-11 |
| W-84 | Advanced › General | "Embedded Terminal sends Chdir on panel change" / "Active panel follows Embedded Terminal working directory" | "The embedded terminal follows the active panel" / "The active panel follows the embedded terminal" | plain |
| W-85 | Advanced › General | "Atomic extensions" (tab) | "Multi-part extensions (.tar.gz)" | |
| W-86 | Advanced › Panel | sort method "Krusader" | "Classic" | WD-9 |
| W-87 | Quick Settings | "Hidden files", "Drive buttons", "Cloud section" | keep; add "Way of working" (the three cards' choice) | FS-3 |

### 3.6 Image viewer and editor (B14)

| ID | Where | Current | Proposed | Why |
|---|---|---|---|---|
| W-88 | Editor | "Auto Colour", "COLOUR", "Colour Noise", "Colour profile", "Colour space", "folder colour", "Light and colour", "coloured speckles" | "Auto Color", "COLOR", "Color Noise", "Color profile", "Color space", "folder color", "Light and color", "colored speckles" | US English |
| W-89 | Edit header | clipboard icon (Paste) | tooltip and label "Paste Edits" | unclear icon |
| W-90 | Viewer header | "Save..." | "Save…" | ellipsis character |

### 3.7 Translation (B06)

- Panero's own strings (about 1,040 by a source scan) are not in the
  catalogues: German has 45 of them. Krusader's strings are translated in
  51 languages, so non-English desktops show a mixed interface (screenshot
  in the review, section 3).
- `"No jobs"` is translated before the catalogue is loaded (`kf.i18n:
  Using an empty domain`), so it stays English in every language (WD-8).
- After the beta: generate a `.pot` from the sources, ask translators
  (German first if the owner wishes), and check new strings with a
  `ki18n` lint in CI.
