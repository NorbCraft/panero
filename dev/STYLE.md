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
| what is known about a file (key I) | **Info** | Details (that is a view), Properties |
| places without a folder | their names: **Trash**, **Search Results** | `trash:/`, `virt:/` |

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
- Unsaved work: **Cancel**, **Don't Save**, **Save**, in this order, with the same
  words in every tool.
- An error says what did not happen, then why, in the user's words. The system's
  own text comes last, or behind Details.
- Who stops something gets no message that it was stopped.
- Tooltips do not repeat shortcuts: KDE adds them.
- Window titles are the content's name, also in a tool (no "PDF:"); Qt adds
  " — Panero".
- Status texts count with words: "11 items (4 files, 7 folders) · 19.6 KiB
  · 2 marked, 57 B".
- Every string goes through `i18n()` at runtime (never in a static
  initialiser: the catalogue is not loaded yet).
- `dev/scripts/text-check.py` reads all texts for the rules a program can check
  (words, "…", US spelling, "Do you really want"). CI runs it.

## Icons and controls

- **Panero Line** (Lucide, 24 px grid, stroke 1.75, round caps) is the
  default for toolbar, sidebar, key bar and menus; file and folder icons
  come from the icon theme. New actions get a Line icon in
  `app/icons/panero-line/` (`dev/scripts/make-line-icons.sh`); every command has
  one (`dev/scripts/icon-check.py`, also in CI). On a filled button and a marked
  or chosen row it is white.
- One icon per action, the same everywhere (toolbar, menu, key bar);
  different actions never share an icon.
- Sizes: toolbar 22 px, menus and lists 16 px, sidebar 16 px; check both
  light and dark themes and the "From the icon theme" setting.
- Colour carries meaning only together with a shape where it can: cloud
  states are a cloud, a ring or a filled check. Marks are red rows (the
  owner chose no check badge by default, D-047; it stays an option).
- **Everything can be read in both looks:** a contrast of 4.5 to 1 for texts, 3 to 1
  for edges and symbols. Take the colours from `PaneroColours` and the palette,
  never a grey of your own; `paneroappearancetest` checks the pairs.
- **Every window works at 1024x600** and with a large font. A tool's bar is a
  `PaneroBar` (names go first, then commands go into a "…" menu; Save and Cancel
  stay). The fields of a large window scroll and its buttons stay (`PaneroFit`).
- **Enter presses the button that has the focus**, otherwise the filled one. For
  what cannot be undone that is Cancel.
- Labels where a symbol alone is unclear (key bar, viewer header); icon-only
  only for universally known symbols (back, forward, up, home, search).

## Rules for every tool (D-055)

Panero's tools (Photos, PDF, Player, Text) and every new mode follow
these rules, taken from the owner's decisions (sources in
`dev/DIRECTION-2026-12.md` section 3). The image viewer is where they
were learned. It is the starting point for the shared tool kit, not a
model to copy as it is: it gets polished as well (D-055).

1. **Build into what exists.** A new function is a mode or panel of an
   existing view (Edit, Print, Photo Sheet). It is never a separate window
   opened from a menu (D-052).
2. **Choose files inside Panero**, with the strip, marks or a drop. Do not
   add content through a system file dialog; the system's folder chooser
   appears only behind "Other folder…". Panero never opens another file
   manager itself (D-052, D-054, D-055 FM-8).
3. **One header bar per tool**, with commands grouped by what the user
   does (navigate · act on the file · view · change · details). Labels
   are optional, the primary action uses the accent colour, and space
   separates the groups.
4. **Modes have Cancel and Done.** Esc steps back one level at a time, and
   Cancel sits next to Save.
5. **Notices over the content**, with an action such as Show or Undo,
   instead of message boxes.
6. **Panero's own pop-ups** in one design (the delete question, the Save
   popup, the closing question), not the system's.
7. **Nothing is lost and nothing is faked.** Writes use the safe sequence
   (temporary file, fsync, verify, a Trash copy of the original, one
   rename). Every change has one Undo, success is reported only after it
   happened, and closing unsaved work asks first. A crash in a tool must
   not lose or damage a running file operation (D-055 A1).
8. **Real standards first.** Lab print sizes, Lightroom-like sliders, and
   the wording of Windows and Files are researched before presets are
   chosen.
9. **Speed is measured.** Start to window takes about 325 ms, and no tool
   adds to it. Never read files in the GUI thread on slow paths, and
   never read cloud or network files unless the user opened them.
10. **Start with a sensible choice, then remember the last one.**
11. **The same keys everywhere**, chosen to work on every keyboard layout:
    ←/→ previous and next, F/F11 full screen, middle click full screen,
    Esc steps back, Ctrl+Enter Show in Panero, Ctrl+P print, Ctrl+S save,
    Del to the Trash.
12. **Few controls**, with depth behind Advanced or a menu.
13. **State is visible:** strip badges, cloud shapes, the cursor row, red
    marks.
14. **Plain words** (see Words above).
15. **The wheel never changes a value by accident.** Only a slider or
    field the user clicked takes it.

Shared parts that each tool takes from the tool kit (D-055 A2,
`dev/ARCHITECTURE.md` section 7): the header bar, the strip, full screen
with floating controls that hide after 2 s, notices, the Save popup, the
closing question, the safe writer, Undo and Activity, and the window
identity (an app ID and an icon per tool).
