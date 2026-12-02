# Panero quick guide

Panero is a twin-panel file manager based on Krusader. Everything Krusader
can do is still there (menus, F-keys, archives, remote locations, search,
synchronizer, viewer/editor, user actions); this page explains what is
specific to Panero.

## Window

- **Toolbar** (one row, icons only): sidebar button (wide, far left), Up, Home,
  Refresh, Compare, Pack, Unpack, Search, Trash, Hidden Files, Details |
  Thumbnails, **One Panel**, then **Quick View** (an eye in a panel,
  **Ctrl+Q**, previews the file under the cursor). At the right edge are
  **Jobs**, **Quick Settings** (cogwheel)
  and **Menu** (☰). Right-click the toolbar
  to change the icon size or show text. One setting
  changes all buttons. To move the toolbar, uncheck *Lock Toolbar Positions* in
  that menu and drag the dotted grip.
- **Jobs** shows one activity list with file operations and cloud transfers
  on Linux. Use **All activity**, **File jobs**, or a drive name to filter the
  list and its **Recent** results. Copy or move opens Jobs once and runs in
  the background. Active jobs show progress and speed when available. Click
  a file job for details or use its pause and cancel buttons. **Run File Jobs
  One at a Time** queues new file jobs until the current one finishes.
- **Menu** (☰) holds all menus (File, Edit, Go, View, ..., Help). If you prefer
  the classic menu bar (Alt+letter navigation), choose **Menus: Menu bar** in
  Settings > Appearance.
- The window title shows the active panel's folder ("Projects — Panero").
- **Tabs** appear when a panel has more than one tab. With one tab, **+**
  sits in the path row. When the strip is visible, **+** and double-clicking
  the strip's empty space open a new tab. **Ctrl+T** duplicates the current
  tab. Middle-click a tab to close it or right-click for its menu.
- **The other panel's folder**: the arrow button in each path bar shows the
  other panel's folder in this panel (**Ctrl+=**); right-click it (or use its
  small menu) to show this folder in the other panel (**Ctrl+Shift+=**).
  **Ctrl+Left** / **Ctrl+Right** open the folder under the cursor in the left
  / right panel, as in Total Commander (towards the other panel: there;
  towards the panel's own side: here).
- Each panel is a rounded card; the **active panel** has a coloured outline and
  a coloured bottom row (selection count and free space). Next to the path, the
  **drive button** ("System (/)", USB sticks, network locations) opens the list
  of devices (**Alt+F1** left panel, **Alt+F2** right panel; also
  Ctrl+Shift+Left/Right). Snap images, /boot and other system mounts are not
  listed. On GNOME desktops (Zorin OS) Alt+F1 and Alt+F2 belong to the desktop
  unless you free them in its keyboard settings.
- **Drive buttons** (Quick Settings > *Drive buttons*, Settings > Drives & Cloud,
  off by default): a row of buttons above each panel, like Total Commander's
  drive bar: System, Home, disks and USB drives (also unmounted ones: a click
  mounts), network shares, your cloud drives and **Network** (Linux: the
  computers and shares in your network, smb:/; Windows: network drives,
  Network Locations and Open Network Path...). A click opens the drive in
  that panel; the drive the panel is on is highlighted. Right-click: Open in
  Other Panel, Safely Remove / Eject, Hide This Button, Show Hidden Buttons.
  Set **Icon Size** (16, 22 or 32 px) and **Text** (icon only, short name,
  name beside or under the icon) in the right-click menu on Linux or in
  Settings > Drives & Cloud. The full name is always in the tooltip.
- Column headers: **^** sorted ascending (A to Z, small to large, old to new),
  **v** descending; click a header to sort or to turn the order round.
- **Sort button** (arrow with lines, in each panel's path row; also *Sort By*
  in the empty-space menu): Name, Extension, Size, Modified or Type,
  Ascending or Descending, and **Folders First**. It works in every view, also
  in Thumbnails, which have no column headers; a choice acts like a click on
  the column header.
- **Function-key bar** at the bottom: each key shows an icon, the word and its
  key (*Copy F5*): Rename F2, View F3, Edit F4, Copy F5, Move F6, New Folder
  F7, Trash F8, Terminal F9. There is no Quit key (close the window; F10 still
  quits). In a narrow window the keys drop the key names first, then the
  icons. Settings > Show FN Keys Bar hides it.
- **Copying, moving and deleting** show their progress in the bottom row of the
  panel that receives the files ("Copying photo.jpg to Projects — 45 %"), with
  a button for the details window and a Cancel button.

## Cursor and marks

- The **cursor** is the row with the solid **blue frame** and the blue bar on
  its left. It is where the keyboard acts. In the inactive panel the frame is
  grey.
- **Marks** are the files you have picked for an operation. Marked files are
  shown in **red** (a check badge on the icon can be switched on in Quick
  Settings). Marks stay until
  you remove them: moving the cursor with the mouse or the arrow keys,
  switching panels or changing the view does not clear them.
- Mark or unmark: **short right-click**, **Space** (current file; on a folder it
  also calculates and shows the folder's size), **Insert**
  (current file, then moves down), **Ctrl+click**, **Shift+click** (range).
  Dragging with the right button held marks a range.
- Clear all marks: **Edit > Clear All Marks** (Alt+Minus).
- Operations (F5 copy, F6 move, F8 delete, ...) act on the **marked files**; if
  nothing is marked, on the file under the cursor. Confirmation dialogs show
  the actual files/count.

## Right mouse button

| You do | Panero does |
|---|---|
| short right-click on a file | toggles its mark |
| **hold** the right button ~0.6 s on a file | a small pie next to the pointer fills up, then the normal context menu opens (Open With, Properties, service menus, ...). If files are marked, the menu works on the marked files and says "Marked: N items" at the top. Marks are not changed. |
| hold on empty space or on ".." | opens the folder menu: New Folder, New Text File, Paste, Copy Path, Show Hidden Files, **Sort By**, Open Terminal Here (in the Trash also Empty Trash) |
| menu on files | Open (**Run** only for programs), Open in New Tab (folders), Open With; **Copy to Other Panel** (F5), **Move to Other Panel** (F6), Rename (F2); Cut, Copy, Paste, **Copy Path**; **Compress...** (an archive next to the files) and **Extract Here** (archives); **Move to Trash**; the cloud entries; Send by Email (only when your mail program is one Panero can start: Thunderbird, KMail or Evolution); User Actions (once you have some); installed service menus; **Open Terminal Here**; Properties. Files in the Trash have **Restore** first. |
| what is not in the menu | **Delete** (permanently): press **Shift+Del** (or Ctrl+Del; with *Move to Trash* switched off in Settings, these move to the Trash instead), which asks first; the Preview submenu (Quick View, Ctrl+Q, shows the file); the link commands (**File > Links**: New Symlink, New Hardlink, Redirect Link); KDE's *Activities* outside a Plasma session; service menus that only copy the path (Panero has its own) |
| right-click a **column header** | immediately opens the column chooser (show/hide columns such as Ext, Type, Owner) |
| Menu key or **Shift+F10** | context menu from the keyboard |

To use the original Krusader way instead (left click selects, Ctrl+click adds),
choose **Selection: Krusader** in **Settings > Mouse & Keys**. The hold time and
more modes (Konqueror, Total Commander, custom) are in **Settings > Advanced >
Panel > Selection Mode**.

## One panel

**One Panel** on the toolbar (also **View > One Panel**, **Ctrl+Alt+O**, and a
page of the first-start assistant) shows one file list instead of two; Panero
remembers the choice.

- The panel you were working in stays; the other one (with its tabs and drive
  buttons) is hidden, not closed: switching back shows it unchanged. Tab does
  nothing while only one panel is shown.
- The function-key bar becomes **Rename F2 · Edit F4 · Copy · Cut · Paste**
  (the clipboard, Ctrl+C/X/V) **· New Folder F7 · Trash F8 · Terminal F9 ·
  Quick View** (Ctrl+Q).
- **Quick View** shows the file under the cursor on the right from either
  source panel. Closing it restores the previous panel layout. Scroll through
  a PDF or use the page number to jump directly to any page.
- **F5 / F6** (Copy / Move to Folder...) ask where to: type a folder (with
  completion and a browse button) or pick one of your **pinned** folders, the
  **recent** ones (the last folders used here, the hidden panel's folder and
  the folders you visited) or the usual folders (Documents, Downloads, ...).
  A click puts the folder into the field, a double click copies at once.
- Pack and Unpack suggest the current folder.

## Folder tree and pins

- The wide **sidebar button** at the far left of the toolbar shows or hides the
  left sidebar. The sidebar always works on the **active panel**.
- **Pinned**: press **+** to pin the active panel's folder, or **drag folders**
  from a panel (or another file manager) onto the list. Click a pin to open it.
  A pin stays highlighted while exactly its folder is shown.
  Right-click a pin to move or unpin it. If a pinned folder's drive is not
  connected or not mounted, Panero tells you and offers to mount it (your system
  may ask for authorisation), retry, or unpin.
- **Folders**: a tree that follows the active panel. Click a folder to open it;
  it unfolds to show its subfolders. Click the open folder again to fold it.
  The options button next to "Folders" chooses where the tree starts: **Home**
  (always Home while you are inside Home; on another drive or outside Home it
  starts at that drive or at /) or the **whole file system (/)**, and whether
  hidden folders are shown.
- **Cloud**: your cloud drives and servers (can be switched off in Quick
  Settings). The **+** button offers:
  - **Add Cloud...**: Google Drive, OneDrive, Dropbox, pCloud, Box,
    Nextcloud/WebDAV, **Import from rclone** and **Other services** (rclone's
    own setup in a terminal). See *Cloud sign-in and safety* below.
  - **Connect to Server...**: Nextcloud/ownCloud or other WebDAV servers, SFTP,
    Windows shares/NAS (SMB) and FTP. Passwords are asked by the system when
    needed and are not stored in Panero's settings.
  - Click an entry to open it in the active panel (cloud drives connect first;
    files are loaded on demand). Right-click: Open Offline Files, Offline
    Files..., Disconnect, Sign Out and Remove, Sign Out of All Clouds. Cloud
    drives are disconnected when Panero closes.
- A cloud drive or server stays highlighted while the active panel is inside
  it, and only then.
- Drag the handles between Pinned, Cloud and Folders to give a part more room.

## Multi-Rename (Ctrl+M)

Select the files (or folders) and press **Ctrl+M** (or Shift+F2, File menu >
Multi Rename). The patterns are Total Commander's:

| Pattern | Gives |
|---|---|
| `[N]` / `[E]` | old name without extension / old extension |
| `[N3]`, `[N2-5]`, `[N2,3]`, `[N2-]`, `[N-3-]` | 3rd character, characters 2–5, 3 characters from the 2nd, from the 2nd to the end, the last 3 (also for `[E]`) |
| `[C]` | counter: start, step and digits on the right; `[C10+5:3]` sets them in the pattern |
| `[P]` / `[G]` | name of the folder / the folder above |
| `[YMD]` `[hms]`, `[Y]` `[y]` `[M]` `[D]` `[h]` `[n]` `[s]` | date and time of the last change |
| `[[]` / `[]]` | a literal `[` / `]` |

- **Search & replace**: several terms separated by `|` (`IMG_|DSC_`), one
  replacement or one per term (`1|2`). **Aa** upper/lower case must match,
  **1×** only the first match, **[E]** also in the extension, **RegEx** regular
  expressions with `$1`, `$2` ... in the replacement.
- **Upper/lower case** for name and extension separately.
- The list shows every new name before anything happens; problems are red
  (two files would get the same name, the name exists already, empty or
  invalid names) and **Start** waits until there are none. Swapping names
  (a↔b) works.
- **Undo Last Rename** gives the last batch its old names back, also after the
  dialog was closed. **Save...** keeps the settings under a name.
- With **KRename** installed, *Open in KRename* hands the files over for its
  extras (photo, music and PDF data, copy or move while renaming).

## Image Viewer

Press **F3**, **Enter**, or double-click a supported image to open it in a
separate window. The viewer follows the panel's current sort and filter.
Use the arrows or wheel to browse, or use **Space** and **Backspace** to
wrap around the ends of the list. **Esc** returns to the last photo in its
panel.

The bar at the top has, from left to right: **Previous** and **Next**;
**Mark** and **Trash**; then, on the right, **Zoom** and **Full Screen**;
**Rotate Left**, **Rotate Right** and **Edit**; and **Info**. Tooltips show
each button's shortcut. Right-click the bar to choose an icon size and text
position, or **Configure Toolbar** to show, hide and reorder the buttons
(buttons above *Space* sit on the left). The status line at the bottom
shows the photo's name, its position in the list, its size in pixels and
how many photos are marked.

Click **Zoom** to switch between **Fit** and **100%** (one photo pixel per
screen pixel, also on HiDPI screens), or use its arrow for more sizes. **0**
fits the photo and **1** shows it at 100%. When the whole photo already fits
at 100%, the button says **100%** and opens the menu.

**Rotate Left** (**Ctrl+L**) and **Rotate Right** (**Ctrl+R**) turn the
photo and save it at once, without quality loss: JPEG photos are turned
without being decoded, and PNG, TIFF, BMP and lossless WebP photos are kept
pixel for pixel. A short message says when the photo is saved. The photo
keeps its file date (one second later, so thumbnails and backups notice
the change). **Ctrl+Z** turns it back. HEIC, AVIF, lossy WebP, JPEG XL and RAW photos, animations,
and photos in read-only, network or cloud folders open in **Edit** with the
turn ready, so you can save a turned copy. The tooltip says which applies.

Use **Insert** or **Mark** to mark photos for file-manager operations.
**Delete** moves the displayed photo to the Trash, and **Ctrl+Z** restores
it. **I** opens Image Properties with the metadata available for the photo.
The pane follows you as you browse. To read a remote photo, press **Enter**
or click **Load image**.

Right-click the photo for zoom, rotate, Edit, Full Screen, **Open With**,
**Copy Image** (**Ctrl+C**), **Copy Path** (**Ctrl+Alt+C**), Undo, Trash
and Info.

**F**, **F11** or a middle click on the photo shows it full screen on
black. The controls and the mouse pointer hide after two seconds and come
back when you move the mouse. Do the same again, or press **Esc**, to leave
full screen. The middle click can be turned off in Settings › Mouse & keys.
In full screen, the chevron on the left of the top-right bar shows all
commands of the header bar; the chevron at the bottom (or
**Ctrl+Shift+F**) shows the photo strip below the photo, which then fits
the space above it; the chevron above the strip hides it again. Full screen remembers both, separately from the
window, and starts without the strip.

A double-click on the photo goes back to Panero: the viewer closes and
Panero shows the photo, starting if needed.

The chevron above the photo strip hides or shows the thumbnails
(**Ctrl+Shift+F**). The strip shares its thumbnails with other programs
through the system's thumbnail cache.

**E** opens the editor and **C** its crop tool. The editor's top bar has
**Compare**, Undo, Redo and Paste Previous Edit on the left, the tools in
the middle and **Cancel** and **Save…** on the right; the panel on the
right shows the chosen tool:

- **Adjust:** the histogram (click **Histogram** to fold it away) with
  three handles under it: the black point, the midtones and the white
  point. They move the Blacks, Exposure and Whites sliders; double-click a
  handle to reset it. Then Exposure (in stops), Contrast, Highlights,
  Shadows, Whites and Blacks, with **Auto Light** above them; Temperature,
  Tint, Vibrance and Saturation, with **Auto Colour** above them; and
  under Detail **Sharpen**, **Noise Reduction** (grain in even areas,
  edges kept) and **Colour Noise** (coloured speckles from low light). Auto only sets the sliders, so you see what it
  changed, and **Ctrl+Z** takes it back. Drag a slider,
  click its value to type one, use the arrow keys (Shift for bigger
  steps), or double-click it to reset it. The mouse wheel scrolls the
  panel; it changes a slider or a field only after you clicked it, while
  the pointer is on it.
- **Crop:** the whole photo is shown with the frame on it. Drag a corner
  or a side of the frame to resize it, or drag inside it to move it; the
  frame always stays on the photo. Aspect ratios (Free, Original, 1:1,
  4:3, 3:2, 16:9, 5:4) in landscape or portrait, or **Custom** with your
  own width and height. **Angle** straightens the
  photo by up to 45° in 0.1° steps: the photo turns under the frame, which
  becomes only as much smaller as needed. **Rotate Left**, **Rotate
  Right**, **Mirror** and **Upside Down**. **Apply Crop**,
  **Enter** or a double-click in the frame crops the photo; **Esc** undoes
  what you changed since you opened the crop tool (and leaves the editor
  if you opened it with **C** only to crop).
- **Resize:** the size of the saved photo in pixels, percent (one Scale
  value), centimetres, millimetres or inches (with the resolution in ppi).
  Width and height keep the crop's proportions.

Full screen works while editing too and keeps the editing controls.
Rotating while editing turns the edit. Hold **Compare** or **\** to see
the original photo. The top bar's **−**, zoom level and **+** zoom while
editing; **Ctrl** and the mouse wheel zoom at the pointer, **+** and **−**
around the middle of the view. Zoomed in, the photo is shown in full
detail. Photos of any size up to 256 megapixels can be saved. Moving to another photo keeps the editor open; if the photo has
unsaved changes, the save window asks first.

**Ctrl+S** (or **Save…**) opens the save window; so does **Cancel** or
**Esc** when there are unsaved changes, with **Discard Edits** added:

- **Replace Original** keeps the file name. A copy of the original goes to
  the Trash first, and the photo is replaced in one step.
- **Save a Copy…** asks for the folder and the name. The extension
  chooses the format (JPEG, PNG or TIFF); the proposed name keeps the
  photo's own format where possible. A copy never overwrites a file. A
  copy saved in the photo's folder joins the viewer's photos next to the
  original (**Show** in the message goes to it); a copy saved elsewhere
  does not, so the photo strip keeps showing this folder.
- **Cancel** returns to editing.

Photos are saved at 100% quality with their metadata (EXIF, IPTC, XMP);
**Advanced** changes this for one save, can leave out the location (GPS)
for photos you share, and can give the saved file the original's file
date instead of today's (this choice is remembered). The button you chose last time is
the default. For RAW photos, **Save Edit** keeps the adjustments in a small
XMP file next to the photo and **Export a Copy…** writes a JPEG; the RAW
file itself is never changed. **Paste Previous Edit** applies the last saved
recipe from this viewer window to a different photo.

Choose **Panero Image Viewer** from another application's **Open With**
menu. Opening one local image lets you browse its folder by name. Opening
several images keeps the order they were passed in. **Show in Panero**
opens the folder and applies the viewer's marks to the file panel.
Starting **Panero Image Viewer** from the application menu or a pinned icon
without a photo opens Panero in your Pictures folder.

To show **Date Taken** in Detailed View, right-click a column heading and
select it. You can also sort by **Date Taken** from the Sort button. The
order uses the camera's clock and fractional seconds. Files without a
capture date follow the dated photos, ordered by Modified.

## Views

- **Details**: sortable columns; the **Ext** column shows extensions
  separately (folders, hidden files and names without an extension are not
  split; `.tar.gz` stays together). Renaming always uses the real file name.
- The **Details | Thumbnails** button in the toolbar shows which view the active
  panel uses; click it to switch to the other one.
- **Thumbnails**: a grid of tiles with real previews for images, PDFs, videos
  and other files that have a previewer installed (from KDE's preview plugins);
  other files show their icon.
- **Ctrl+mouse wheel**: in Details, zooming in switches to Thumbnails; there it
  makes the tiles bigger or smaller; zooming out of the smallest tiles returns
  to Details. The Details | Thumbnails button follows.
- **Hidden Files** in the toolbar (Alt+.) shows or hides dot files. Shown
  hidden files and folders are drawn faded (name and icon at about 60 %) in
  every view, unless they are marked.
- **Trash** in the toolbar opens a menu: **Open Trash** (shows it in the active
  panel, where files can be restored) or **Empty Trash** (asks first).

## Quick Settings and Settings

**Quick Settings** (cogwheel at the right of the toolbar, also in the View
menu) is a short popup; every change applies at once:

- **Light / Dark / System** (System follows the desktop's light/dark setting;
  only Panero is affected).
- **Icons** (Linux): **Papirus** (the default, shipped with blue folders), the
  desktop's icon theme or **Windows 11** (the Win11 icon theme, also shipped).
  They change the icons of files, folders and drives; with Papirus, the other
  icons stay the desktop's. Light and dark follow Panero's look. Choosing an
  icon theme shows its own folder colour; a colour can be picked again in
  Settings > Appearance.
- **Density**: Compact / Comfortable / Spacious.
- **Hidden files**, **Drive buttons**, **Cloud section**.
- A look change shows **Restart** in the popup; folders and tabs are kept.
- **All Settings...** opens the Settings window at Appearance.

**Settings** (**Ctrl+,**, Settings menu) is one window. Panero's pages come
first:

- **Appearance**: light/dark, Panero's look (unchecked: the plain system style
  like Krusader), the **font** (Inter, shipped with Panero and used by default
  with Panero's look, or the desktop's font), toolbar icons (system or
  **Panero Line**), icon theme,
  folder colour, menu button or classic menu bar, and the file list colours
  separately for light and dark: both stripes, marked text and background
  (or *Transparent*: marked files only by their red text), cursor fill
  (*Transparent* by default: frame only) and frame, and the **active panel and
  selection** colour (also the current folder in the tree). "Use the classic
  Krusader color settings" switches to Advanced > Colors. Panero's look is the
  same on every distribution: if a Qt platform theme (for example qt5ct on
  Linux Mint) changes Panero's colours, font, icons or style, Panero puts its
  own back. Unchecking Panero's look leaves it to the desktop.
- **Panels**: density, row height (16–48 px, rows never cut text off), icon
  size, alternating rows, check badge on marked files, hidden files,
  thumbnails in the Details view.
- **Mouse & Keys**: selection (Panero or Krusader), hold feedback (pie, ring,
  bar or off), keyboard shortcuts.
- **Drives & Cloud**: drive buttons (icon and name, or only the letter/icon),
  the drive list button next to the path, the Cloud section.
- **Windows Integration** (Windows): right-click menu, terminal, editor, F2
  renaming.
- **Advanced**: Krusader's original pages (Startup, Panel, Colors, General,
  Fine-Tuning, Archives, Dependencies, User Actions, Protocols). Options that
  Panero sets on its own pages are hidden there or link to the Panero page.

Changing the look, icons or folder colour asks to **restart** Panero.
**Restore Defaults** resets the page shown.

**First-start assistant**: new users choose the look, drive buttons, the Cloud
section, **one or two panels** and the mouse selection before the window
opens; **Help > First-Start Assistant** shows it again.

**Pinned folders = bookmarks**: Krusader's bookmarks are copied into the
Pinned list once (the bookmarks file is kept, with a backup
`krbookmarks.xml.before-pinned`). **Ctrl+D** shows the Pinned list as a menu,
**Ctrl+B** pins the current folder (both also in the Go menu).

**Tools** menu: Search, Locate, Compare by Content, Synchronize Folders, Disk
Usage, checksums, Split/Combine Files, network connections, terminals and
Manage User Actions. The Mount Manager is not in the menus (drive buttons and
the drive list replace it; **Alt+/** still opens it). The User Actions menu
appears once you have defined a user action.

## Cloud sign-in and safety

- **Google, Microsoft, Dropbox, pCloud, Box**: you sign in on the provider's
  own page in your web browser (check the address). Panero never sees your
  password. Before the browser opens, Panero says what access is granted:
  the files of the drive only, never your e-mail, contacts or calendar, and
  never your password. Google Drive and OneDrive can be added **read-only**;
  OneDrive asks only for your own files unless you tick *Also files others
  shared with me*.
- **Nextcloud/WebDAV**: use an **app password** (Nextcloud: Settings >
  Security), which you can revoke for this computer alone.
- **Where sign-ins are kept**: in Panero's own, **encrypted** file
  `~/.config/panero/cloud/rclone.conf`. Its key is kept in your desktop
  keyring (GNOME Keyring on Zorin), which unlocks when you log in. A copy of
  your home folder or a backup does not reveal your sign-ins. Your own
  rclone setup (`~/.config/rclone`) is not used or changed; *Import from
  rclone* moves remotes from it into the encrypted file.
- **Sign Out and Remove** cancels Panero's access at the provider (Google,
  Dropbox, Box, pCloud) and deletes the sign-in and downloaded files. For
  Microsoft, Panero opens the page where you remove the access
  (<https://account.live.com/consent/Manage>). You can always check:
  Google <https://myaccount.google.com/connections>, Dropbox
  <https://www.dropbox.com/account/connected_apps>, pCloud *Settings > Linked
  apps*.
- Panero uses its own, up-to-date copy of the free tool *rclone* (part of the
  package), not the older one of the system.
- Protect the computer itself: a login password, a screen lock, and
  full-disk encryption if it could be lost or stolen. Panero cannot protect
  sign-ins from malicious programs that already run under your user account.

## Browsing cloud drives

- After a drive connects, Panero reads its **whole folder list** in the
  background (like OneDrive on Windows). From then on opening any folder is
  instant; Panero checks the folder you open for changes in the background and
  updates it when something changed. Changes made elsewhere (in the browser,
  on another computer, by another program) appear within about 30 seconds;
  **Ctrl+R** reads the folder from the cloud right away.
- Panero **never waits** for the cloud while you browse: a folder that still
  has to come from the cloud shows ">> Reading..." and you can go elsewhere
  meanwhile. Custom folder icons (`.directory` files) are not read on cloud
  drives: reading them would wait for the cloud.
- The drive's top folder is the top of the path bar (*Google Drive › Documents*)
  and of the folder tree; **Up** and Backspace stop there.
- Right-click a drive in the sidebar > **Rename...** changes the name Panero
  shows (for example *Work OneDrive* and *Private OneDrive*). The account and
  its files are not touched.
- **Google Drive slow?** Google limits the sign-in ID that rclone shares with
  all its users ("quota exceeded"), so listing a folder can take 20 seconds or
  more; that ID is also being retired during 2026. Use your **own Google
  client ID**: create it once in Google's console (free, about 10 minutes:
  <https://rclone.org/drive/#making-your-own-client-id>), then tick *Use my
  own Google client ID* when adding Google Drive, or right-click an existing
  Google Drive > **Use Own Google Client ID (Faster)...** and sign in once
  more. The client secret is stored encrypted like your sign-in.

## Offline files

- **Jobs** shows queued uploads and confirmed results by drive.
  It also shows the file queue and progress for **Make Available Offline**.
  An offline badge indicates a local copy. The upload is complete when
  **Recent** shows **Uploaded**.

- Files you open from a cloud drive stay **available on this device**
  (green check outline) for up to 30 days, within a size limit; others are
  **online-only** (cloud badge) and are downloaded when you open them. A
  **folder** gets the green check when everything inside it is on this device.
- Right-click files or folders of a cloud drive:
  - **Make Available Offline**: downloads them in the background. Check
    progress and cancel from **Jobs**. The **Files** button shows the queue.
  - **Free Up Space**: removes the downloaded copies from this computer; the
    files stay in the cloud. Files with changes that are not uploaded yet are
    never removed.
  - **Always Keep on This Device (Synced Copy)** (folders): a copy in
    `~/Cloud Offline/<drive>/...` (green filled check) kept in sync both ways,
    also without internet. Opening the folder opens the copy. **Stop Keeping on
    This Device** uploads changes and deletes the copy. Conflicting changes are
    kept side by side as `*.conflict1/2` files.
- Right-click the cloud drive > **Offline Files...**: the synced folders and
  their state, *Synchronise Now*, *Repair*, the space for opened files, and
  whether offline files are deleted when you remove the drive (default: yes).
- **Ctrl+R** (Reload) on a cloud drive fetches the folder again from the cloud.
  Changes made elsewhere also appear by themselves: the folder you look at is
  checked in the background when you open it and every 30 seconds.
- **Google Docs, Sheets and Slides** have no file size on the drive (shown as
  0 B). Opening one opens it in Google's editor in your browser. Right-click >
  **Save a Copy as Office File in Other Panel** saves a .docx/.xlsx/.pptx copy.

## Comparing files (KDiff3)

**F9** opens a terminal in the active panel's folder (the desktop's terminal
if Krusader's default, Konsole, is not installed).

**Compare** in the toolbar compares by content with KDiff3:

- one file selected/current in each panel, or
- two files marked in the active panel, or
- a file with the same name in the other panel.

Two folders can be compared too. If KDiff3 is not installed, Panero asks
**"Install KDiff3?"**; choosing Install installs it from your system's
software sources (your system asks for authorisation) and then starts the
comparison. You can also install it yourself with `sudo apt install kdiff3`.
KDiff3 compares text; for binary formats (CAD, images, archives) it can only
show that files differ. *Compare Folders* (Edit menu) and the *Synchronizer*
(Tools) are different features and compare names, sizes and dates.

## Help menu

- **Keyboard Shortcuts (F1)** lists every shortcut of the window (panels
  included), grouped by menu. Type into the filter to find a command or a key
  ("copy", "Ctrl+T"). **Change Shortcuts...** opens the shortcut editor; the
  list follows your changes. The KDE handbook is still in the Help menu, now
  without a key.
- **What's New** shows the changes of each version. It also opens once by
  itself after Panero was updated (not on the very first start, when the
  first-start assistant runs).
- **Report a Problem...** shows information about your system (Panero, Qt and
  KDE Frameworks versions, distribution, desktop, style, icons, font) and the
  last few hundred messages Panero printed. Your home folder is written as `~`.
  **Copy** puts the text on the clipboard, **Open the Issue Page** opens the
  form on GitHub in your browser: describe what happened and paste the text.
  Nothing is sent automatically; read the text first and remove anything you
  do not want to share.

## Moving settings to another computer

**Settings > Export Settings...** saves Panero's settings in one file
(`panero-settings-<date>.tar.gz`): the settings (`panerorc`), toolbar, menus
and keyboard shortcuts, bookmarks and user actions. **Cloud drives are not
included** (no accounts, keys or offline copies): add them again after an
import with the **+** next to Cloud in the sidebar.

**Settings > Import Settings...** (Linux) checks the file first: it must be a
Panero export and may contain only these settings files, otherwise nothing is
imported. Panero then lists what will be replaced and **restarts**: it closes
(folders and tabs are saved first), keeps each current file as
`<name>.before-import`, copies the imported files into place and starts
again. Other files are not changed. To undo an import, close Panero and
rename the `.before-import` files back.

## Coming from Krusader

On the first start Panero offers to copy your Krusader settings, bookmarks and
user actions. You can also do it later with **Settings > Import Krusader
Settings**. Krusader's own files are never changed, and both programs can be
installed side by side.

## Files Panero uses

- Settings: `~/.config/panerorc`
- Bookmarks, user actions: `~/.local/share/panero/`
- Cloud sign-ins (encrypted): `~/.config/panero/cloud/`; downloaded cloud
  files: `~/.cache/panero/cloud/`; folders kept offline: `~/Cloud Offline/`
- Toolbar/menu customisations: `~/.local/share/kxmlgui5/panero/` (when a new
  version changes the toolbar, an older file is saved as `paneroui.rc.bak` and
  only your shortcuts are kept)
- Backups made by Settings > Import Settings: `<name>.before-import` next to
  each replaced file

## Updates

Panero does not update itself and adds no software source. New versions are
published at <https://github.com/NorbCraft/panero/releases>: download the
newer `.deb` and open it (or `sudo apt install ./panero_<version>_amd64.deb`).
Your settings are kept, and **What's New** (Help menu) opens once to show
what changed.
