# What's new in Panero

Shown once after an update and from Help > What's New. One "## <version>"
section per release, newest first, in plain words for users (short bullets).
Text above the first section (this note) is not shown.

## 0.4.0-dev.5

- **Phones** with more than one name (for example X300 and V2515) open again.
- With Panero as the default file manager, “Show in folder” brings Panero to
  the **front** instead of only showing “Panero is ready”.
- The **Activity** flyout closes by itself after a copy or move; its window
  shows from where to where each operation goes.
- The question before deleting shows its whole title.
- A shorter **user guide** (Help › User Guide).

## 0.4.0-dev.4

- **Activity** under the toolbar button: copies, moves and deletions, cloud
  uploads and downloads, with a history you can search (“Open in a Window”).
  Ctrl+Tab switches between All, Files and each cloud drive.
- Panero can be your **default file manager** (Settings › Desktop
  Integration): “Show in folder” in the browser or mail program opens a
  Panero tab. Turn it off to give folders back to Files.
- **Phones** open through the system first; Panero tries KDE's phone
  service only when the system cannot open the phone.
- Deleting on a **cloud drive** always asks first.
- Folders that are **not empty** get one question, with Skip and Delete All.
- **Dragging files** into Thunderbird, Firefox and other Flatpak apps works.

## 0.4.0-dev.3

- The other panel's selection turns **gray**, as in other apps.
- A fourth way of working in Quick Settings: **One panel, commander**.
- Marked files are **red** without the check badge (an option in
  Settings › Appearance).
- **Phones** show the name they give themselves (for example X300).
- The photo strip shows more **cloud thumbnails**: the next photo and
  photos already downloaded.
- One clear, movable question before **deleting**.

## 0.4.0-dev.2

- With **Two panels** or **One panel**, selected files look as in other
  apps (blue). Red marks with a check stay for **Two panels, commander**.
- **Drive buttons** above each panel are on; **Compress** and **Extract**
  are back on the toolbar.
- **Phones** show their real name and open as in Files.
- A photo moved to the Trash in the viewer comes back there with Undo; the
  photo strip shows cloud photos you have opened.
- Deleting that fails (for example inside an archive) now says why.

## 0.4.0-dev.1

- **A new welcome page** asks one question: two panels, two panels in
  commander style (right-click marks), or one panel. Change it any time
  in Quick Settings (the gear button).
- **Safer deleting.** Moving to the Trash no longer asks (Ctrl+Z brings
  files back). Deleting permanently says so, and where there is no Trash
  (servers, archives) Panero always asks and the key bar says Delete.
- **Phones** appear in the drive list and in a new **Devices** section of
  the sidebar (unlock the phone and choose File transfer).
- **Cloud photos** open in the viewer and you can browse them; the next
  photo is fetched ahead. Thumbnails show the cloud badge too.
- **Clearer words and icons:** Compress and Extract, Mark instead of
  Select, a status bar with files, folders and marks, Panero Line icons by
  default, hidden files hidden, Documents, Downloads and Pictures pinned.
- The interface is in English for the beta (Settings › Appearance can
  switch to the incomplete translations). Help › User Guide opens the
  guide online.

## 0.3.0

- **A photo editor in the image viewer.** Press **E**: light and color
  (Exposure, Contrast, Highlights, Shadows, Whites, Blacks, Temperature,
  Tint, Vibrance, Saturation), **Auto Light** and **Auto Color**, and a
  histogram with handles for the black point, midtones and white point.
- **Detail:** Sharpen, Noise Reduction and Color Noise.
- **Crop** keeps the whole photo visible: drag the frame, pick a ratio
  (or Custom), straighten up to 45°, rotate and flip. Enter applies, Esc
  cancels.
- **Resize** in pixels, percent, cm, mm or inches.
- Hold **Compare** to see the original. Zoom while editing with −, + or
  Ctrl and the mouse wheel at the pointer. The editor stays open on the
  next photo.
- **Save** replaces the original or saves a copy, at full quality with
  the metadata; Advanced can remove the GPS location and keep the file
  date. Photos up to 256 megapixels.

## 0.2.0

- **A new image viewer.** Open photos from F3, Enter, a double-click or
  your desktop's Open With menu. One bar at the top: browse, mark and
  trash on the left, zoom, rotate and Edit on the right; the name and
  details are in a status line at the bottom.
- **Rotate saves at once** without losing quality (**Ctrl+L**,
  **Ctrl+R**), and **Ctrl+Z** turns the photo back.
- **Large photos** up to 100 megapixels open quickly and stay sharp on
  HiDPI screens.
- **Full screen** (F, F11 or a middle click) shows the photo on black; the
  controls hide after two seconds. The chevrons show all commands and the
  photo strip.
- **Double-click the photo** to go back to Panero with the photo selected.
- **Edit** photos (light, colour, crop, rotation). One save window: Replace
  Original or Save a Copy, at full quality with the metadata kept; saved
  copies join the photo strip.
- **Date Taken** is in the Sort menu and as a Details column.

## 0.1.2

- **Jobs** brings file operations and cloud transfers into one Activity view.
  Filter by file jobs or a drive, check transfer speeds, and see recent results.
- **Cloud browsing** restores the folder tree on reconnect. Show Hidden Files
  updates the tree immediately, and Thumbnail View can preview cloud images.
- **Quick View** stays on the right, scrolls through every PDF page, and fixes
  a crash when switching between previews with the arrow keys. Folder
  thumbnails show a larger photo when pictures are available.
- **A more compact file browser** hides the strip for single tabs, lets you
  edit the path from the current folder name, and gives toolbar and drive
  buttons Small, Medium and Large icons.
- **Zorin** uses the system title bar with double-click maximize and restore.

## 0.1.1

- **Linux appearance:** Panero bundles Inter and Papirus and keeps its
  appearance under qt5ct. Choose desktop icons, Windows 11 icons, or the
  desktop font in Settings.
- **Tabs always visible** at the top of each panel, with a **+** button.
  Middle-click closes a tab, double-click on the empty space opens a new one.
- **Other panel button** in each path bar: click it to open the other panel's
  folder here, right-click to send this folder over. Keys: Ctrl+= and
  Ctrl+Shift+=; Ctrl+Left/Right opens the folder under the cursor in the other
  panel.
- **Tidier right-click menu** with Copy/Move to Other Panel, Rename,
  Compress/Extract and Properties. On empty space: New Folder, New File,
  Paste, Show Hidden Files and Sort by. **Delete**, then **Enter**, moves
  the selected file to the Trash with the default settings. **Shift+Del**
  asks before permanently deleting.
- **One-panel mode:** a "One panel" switch in the toolbar and the View menu,
  with its own bar of everyday actions and Quick View side by side.
- **Function key bar** with icons and words; Quit left the bar (close the
  window instead).
- **Drive buttons** in three sizes, with or without names (Settings > Drives).
  The **Sort** button works in Details and Thumbnails.
- Hidden files and folders are shown **faded**.
- **New in the Help menu:** F1 shows all keyboard shortcuts, this What's New
  page, and Report a Problem (system details to copy into a report).
- **Settings export and import** (Settings menu): take your settings,
  toolbar, shortcuts, bookmarks and user actions to another computer in one
  file.
- Cloud drives reconnect before their folders open at startup. Quick View
  opens cached cloud files immediately and uses an eye icon on the toolbar.
- The active-panel frame follows the active panel. The path bar shows the
  full path, and dialogs have a thin border.
- File registration for drag and drop runs in the background. Zen can still
  receive a file URL when a drop does not supply a readable file.
