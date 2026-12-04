<!--
SPDX-FileCopyrightText: 2026 Panero contributors
SPDX-License-Identifier: GPL-2.0-or-later
-->

# Panero writing and design guide

One page of rules for every user-visible text, icon and control, so Panero
stays consistent as it grows (D-045 B14). The full list of wording changes
made for the public beta is in `dev/BETA-REVIEW-2026-12-wording.md`.

## Words

| Concept | Use | Not |
|---|---|---|
| moving to the Trash | **Move to Trash** (menu), **Trash** (key bar) | Delete, "trash" as a name |
| removing for good | **Delete Permanently** | Delete, delete physically |
| archives | **Compress…**, **Extract…**, **Extract Here**, **Test Archive** | Pack, Unpack |
| marked files | **mark**, **marked**, **Mark All**, **Clear All Marks** | select, selection (for marks) |
| the left area | **Sidebar** (Pinned, Cloud, Devices, Folders) | Navigation |
| running and finished operations | **Activity**, **operation** | job, jobs |
| servers | **Connect to Server…**, **Disconnect** | Net Connection |
| folders | **folder** | directory, dir (`<DIR>` in the Size column stays) |
| the two file lists | **panel**, **other panel** | side, listbox |
| settings | **Settings**, **Quick Settings** | Konfigurator, configuration |
| light or dark | **Appearance: System, Light, Dark** | Follow the desktop |
| Panero's style | **Panero look** | Panero style, Fusion |
| mouse modes | **Commander** (right-click marks), **Classic** (click selects) | "Krusader mode" outside Advanced |
| phones | **Devices** (sidebar), the phone's own name | MTP |

Platform words go through `PANERO_TEXT(linux, windows)` (Trash / Recycle
Bin). "Krusader" appears only for the import, in About and in the credits.

## Writing

- **US English** (color, gray, favorite). Translations follow their own
  language.
- **Title Case** for menu items, buttons, tabs and window titles ("Save
  View as Default"); **sentence case** for labels, checkboxes, tooltips,
  hints and messages.
- **"…"** (one character) when an action asks for more before it runs;
  never on actions that run at once.
- A question names the action, the object and the consequence: "Delete 2
  items permanently? This cannot be undone." The button repeats the verb
  ("Delete Permanently", "Copy", "Create"), never "OK" or "Yes" for a
  destructive action. Destructive questions default to Cancel
  (`KMessageBox::Dangerous`).
- No "Do you really want to…", no "Note:", no exclamation marks.
- Reversible actions (Trash, rename, copy) do not ask; Undo (Ctrl+Z) and a
  notice are enough.
- Tooltips do not repeat shortcuts: KDE adds them.
- Window titles are the content's name; Qt adds " — Panero".
- Status texts count with words: "11 items (4 files, 7 folders) · 19.6 KiB
  · 2 marked, 57 B".
- Every string goes through `i18n()` at runtime (never in a static
  initialiser: the catalogue is not loaded yet).

## Icons and controls

- **Panero Line** (Lucide, 24 px grid, stroke 1.75, round caps) is the
  default for toolbar, sidebar, key bar and menus; file and folder icons
  come from the icon theme. New actions get a Line icon in
  `app/icons/panero-line/` (`dev/scripts/make-line-icons.sh`).
- One icon per action, the same everywhere (toolbar, menu, key bar);
  different actions never share an icon.
- Sizes: toolbar 22 px, menus and lists 16 px, sidebar 16 px; check both
  light and dark themes and the "From the icon theme" setting.
- Colour carries meaning only together with a shape where it can: cloud
  states are a cloud, a ring or a filled check. Marks are red rows (the
  owner chose no check badge by default, D-047; it stays an option).
- Labels where a symbol alone is unclear (key bar, viewer header); icon-only
  only for universally known symbols (back, forward, up, home, search).

## Patterns from the image viewer (for later viewers)

The viewer is the reference for new integrated tools (PDF, media):

- a header bar with grouped commands (navigate · act on the file · view ·
  edit), labels optional, the primary action in the accent colour;
- notices over the content instead of message boxes (with an action such
  as Show or Undo);
- floating controls in full screen that hide after 2 s;
- the safe write sequence (temporary file, fsync, verify, Trash copy of the
  original, one rename) and one Undo for every change;
- never read cloud or network files unless the user opened them.
