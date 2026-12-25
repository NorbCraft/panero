# What's new in Panero

Shown once after an update and from Help > What's New. One "## <version>"
section per release, newest first, in plain words for users (short bullets).
Text above the first section (this note) is not shown.

## 0.5.1

**Panero for Windows.** The same program with Photos, PDF, Player and Text, from one
installer: Explorer's right-click menu and icons, the Recycle Bin, the folders of
OneDrive, Google Drive and Dropbox, phones, and shared folders. The User Guide has a
chapter about what is different there.

On both systems:

- The status row no longer says Reading after a folder that could not be opened.
- **Fill & Sign** clears the other round buttons of a group on systems with a newer
  PDF library, too.

## 0.5.0

Panero is now a file manager with a family of tools, and the whole program was
reviewed and repaired.

**The tools.** They open their files from now on; Settings › Desktop
Integration gives them back to the programs you had.

- **Panero Photos** views and edits photos: light and color, crop, **Markup**,
  star ratings, a slideshow (F5), motion photos and videos, and **Find Similar
  Photos**. **Print…** puts a photo on paper as you see it, **Photo Sheet…**
  several of any size.
- **Panero PDF** reads, searches and prints, with a tab for each PDF.
  **Pages** rotates, moves, inserts, extracts and splits; **Fill & Sign** fills
  in forms, signs, highlights and adds notes.
- **Panero Player** plays videos and music with the folder as its playlist.
  **Trim** keeps a part of a video without re-encoding it.
- **Panero Text** opens with **F3** and **F4**, in place of Krusader's viewer
  and editor: tabs, Markdown with its formatted text beside it, files on
  servers and phones, and any other file as its bytes.

**Finding things**

- **Find** (Ctrl+F) searches the folder and its subfolders from a bar on top of
  the panel, also inside documents. The results are the panel itself, so every
  action works on them.
- **Find Duplicates…** and **What Takes Space** open over the other panel.
  **Recent** files and folders are in the sidebar.
- **Columns** for artist, length, dimensions, date taken, camera and more:
  right-click a column header.

**Files and folders**

- **One Panero:** a folder from another program shows in the window you have.
  **New Window** opens another one beside it.
- **Copy and Move** ask with one small window. For a file that is already
  there Panero shows both, and Enter keeps both.
- An **interrupted copy** is offered again at the next start.
- **F8** shows a short message with **Undo**; the × closes it. **Ctrl+Z**
  says what it brought back.
- **Encrypted USB drives** open with their password. **Send by E-mail…**
  and **Copy Share Link…** are in the right-click menu.
- **Synchronize Folders** puts what it deletes into the Trash.

**On the toolbar**

- **Activity** is left of **Cloud** now. While files are copied, the percentage
  and the time left stand beside it, and no button moves.
- **Cloud** shows whether everything is uploaded, and asks when a file was
  changed in two places.

**With other programs**

- Panero's **Open and Save dialogs** for Firefox, Flatpak and other programs,
  with the sidebar, the path bar, thumbnails and Quick View. They are off at
  first: Settings › Desktop Integration.

**Safer**

- A tool writes a file whole or not at all and puts the version from before in
  the Trash. Unsaved work is offered again after a crash or a log-out.
- Files that still wait for their upload to a cloud drive are not lost when the
  drive goes or Panero closes.
- Slow and sleeping drives and servers no longer stop the window.

## 0.4.0

The first public beta.

- **A welcome page** with four ways of working: two panels or one, each
  also in commander style (the right mouse button marks). Change it any
  time in Quick Settings (the gear button).
- **Activity** under the round toolbar button: copies, moves and
  deletions, cloud uploads and downloads, with progress, Undo and a
  history. “Open in a Window” shows all of it with a search field.
- **Safer deleting.** Moving to the Trash asks nothing (Ctrl+Z brings
  files back). Deleting permanently, deleting on a cloud drive and
  deleting where there is no Trash always ask.
- **Phones** appear as drives and under Devices in the sidebar.
- **Cloud photos** open in the image viewer, and you can browse them;
  thumbnails show the cloud badge.
- Panero can be your **default file manager** (Settings › Desktop
  Integration): “Show in folder” in your browser or mail program opens
  a Panero tab.
- **Drag files** into Thunderbird, Firefox and other Flatpak apps. On
  GNOME desktops Panero now runs as a Wayland window, like those apps.
- **Columns** follow the window in both panels; dragging a column edge
  moves width between the columns beside it.
- Clearer words and icons, a status bar with files, folders and marks,
  and a shorter user guide (Help › User Guide).
- An **AppImage** for other distributions.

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
