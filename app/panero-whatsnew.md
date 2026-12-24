# What's new in Panero

Shown once after an update and from Help > What's New. One "## <version>"
section per release, newest first, in plain words for users (short bullets).
Text above the first section (this note) is not shown.

## 0.12.0-dev.3

This build repairs what a full review of Panero found: about 170 faults, large
and small.

- **Your work is safe.** Panero Text writes a file whole or not at all.
  An unsaved photo edit, PDF or form is offered again after a crash or a
  log-out. When another program changed a file you have open, Panero asks
  before it replaces that version.
- **Copy, Undo and Quit** do what they say: Undo never removes a file you
  edited since, a new folder is made first, and Quit waits for clips, PDFs
  and edits that are still being written. **F8** shows a short message with
  **Undo**.
- **One Panero:** a second start shows the folder in the window you have.
  **File › New Window** opens another one.
- **Archives** keep every name, never write over your files without a
  question, can be cancelled at any size, and ask for a password only once.
- **Cloud drives:** files that still wait for their upload are never lost when
  a drive goes or Panero closes, and a synced folder asks before it deletes
  much. **Encrypted USB drives** open with their password.
- **Slow and sleeping drives** and servers no longer stop the window.
- **Photos:** a video of a motion photo stays when you rotate, blurred areas
  cannot be read, printing says when the printer refused, and **Home** and
  **End** go to the first and the last photo.
- **PDF:** your notes are printed, a form's repeated fields fill in together,
  and a digitally signed PDF is only changed after a question.
- **Player:** a damaged film is skipped, **Trim** keeps the place, the chapters
  and the subtitles' fonts, and the display stays on during a film.
- **Find** inside documents reads everything, not only what the desktop's
  index knows.
- **Open and Save dialog:** thumbnails or a list, and **Quick View** beside the
  files (Ctrl+Q). Several folders can be chosen.
- **One look:** Panero's own symbols on every command, texts that can be read
  in the light and the dark look, the same words everywhere, and windows that
  fit a small screen.

## 0.12.0-dev.2

- **Panero Text** is now Panero's only viewer and editor (F3, F4): it
  also opens files on servers and phones, texts of any size at once, and
  any other file as its bytes. Photos, PDFs, videos and music open in
  their own tool.
- Panero's **Open and Save dialogs** for other programs look like Panero
  itself: **Pinned**, **Recent**, **Cloud**, **Devices** and the **folder
  tree** on the left, the path bar on top. On Wayland the dialog stays
  above the program's window.
- A photo opened from another program shows its folder in a **new tab** of
  the left panel; the tabs you had open stay.
- A window that is open already **comes to the front** when you open
  another file in it.
- The **Name** column can be dragged as wide as its longest name.
- The **Trash**, the network and phones open in Panero when another
  program asks for them.

## 0.12.0-dev.1

- **Panero Text:** F3 or F4 on a text file opens it ready to edit:
  several files as tabs, Markdown with its formatted text beside it,
  find and replace, the encoding, line endings and type in the status
  line. The first save puts the version from before into the Trash, so
  Undo brings it back; files you cannot change open read only with
  **Edit as Administrator…**.
- **Extract Here** puts an archive's files into a folder named like
  the archive.
- **Send by E-mail…** starts your mail program itself; when it does not
  start, Panero says so and offers another one (Thunderbird first).
- The **Name** column can be dragged wider than the panel, so long names
  in Find's results can be read.
- Copying from a **phone** no longer freezes the window while you browse
  in another tab.
- Turning on Panero's **Open and Save dialogs** offers to restart the
  desktop's portal, so they show at once.

## 0.11.0-dev.1

- **Find** (Ctrl+F) searches the folder and its subfolders from a bar
  on top of the panel, also inside documents; the results are the panel
  itself, so every action works on them.
- **Find Duplicates…** and **What Takes Space** (a list and a map) open
  beside your files, over the other panel.
- **Recent** files and folders in the sidebar; the pinned folders start
  with Home, Desktop, Documents, Downloads, Pictures, Music and Videos.
- **Metadata columns:** Artist, Album, Length, Dimensions, Date Taken,
  Camera and more (right-click a column header).
- **Send by E-mail…** (smaller copies of large photos), **Copy Share
  Link** for files on a cloud drive, and **Extract To…** for archives.
- A **welcome assistant** at the first start (Help › Welcome Assistant…
  shows it again), and Panero's **Open and Save dialogs** for other
  programs (Settings › Desktop Integration, off at first).
- **Panero PDF:** a second PDF opens as a **tab**; drag a tab out into
  its own window and back. **Fill & Sign** is a button beside Pages.
- PDF files have Panero's own icon; drop-down lists open under their
  field again; Cancel sits beside Save in every mode.

## 0.10.0-dev.1

- **Panero Photos:** **Find Similar Photos** groups photos taken one
  after another and suggests the sharpest to keep; **Markup** in Edit
  draws arrows, shapes, text and highlights, and blurs or pixelates
  parts of a photo.
- **Panero PDF:** **Fill & Sign** fills in forms, signs with a drawn
  signature or a photo of one, and adds highlights and notes.
- **Panero Player:** **Trim** keeps a part of a video without
  re-encoding it (also "Trim…" in a video's right-click menu).
- **Phones** open much faster: Panero lists a phone's folders the way
  Files does.
- Every window has Panero's look now (Multi-Rename, Settings,
  Synchronize Folders and the others). Marks in the tools are red, as in
  the file manager; the Rating button shows a star.
- Import from a phone and Convert & Resize were taken out.

## 0.9.0-dev.1

- **Import from a phone, camera or card:** Panero notices it on top of
  the panel, ticks the new photos and videos and copies them into
  Pictures by month, each copy checked; one Undo.
- **Panero Photos:** **Convert & Resize** (JPEG, PNG, WebP; sizes for
  e-mail and the web), a **slideshow** (F5; videos play to the end or
  their first 10 seconds), **star ratings** (Ctrl+Alt+0–5, a filter, a
  Rating column in the file manager) and **Paste Edit to Marked
  Photos**. Multi-Rename can name files by the date taken.
- **The Cloud button** beside Activity shows your cloud drives: up to
  date, uploading, or needing attention. Activity shows copies, moves and
  deletions.
- Photos opens your photos from now on, as PDF and Player open theirs
  (Settings › Desktop Integration turns that off again).
- Videos: full screen works on Wayland; the mouse wheel goes on past a
  video in Photos; the Player's list has no marks.

## 0.8.0-dev.2

- **Videos play properly on Wayland** (Zorin OS, Ubuntu) in Photos, Quick
  View and Panero Player: phone videos held upright show the right way up
  and in their true colours, and a laptop's second graphics card stays
  asleep.
- **Panero PDF:** **Select Text** (V) and **Hand** (H), as in Adobe
  Reader; the middle mouse button drags the pages; **Ctrl+A** selects the
  text of the page; a right-click menu.
- **Panero PDF and Panero Player open your PDFs, videos and music** from
  the first start after installing (Settings › Desktop Integration turns
  that off again).
- The tools' windows have their own icons in the taskbar.
- A copy or move shows in the **Activity button** only; click it for the
  details.

## 0.8.0-dev.1

- **Panero PDF:** PDFs open in their own window: continuous pages with a
  page column and the outline, search, copying text, zoom, full screen,
  links that ask before opening a web page, protected PDFs.
- **Pages:** rotate, delete, move, insert (also photos as pages), extract
  and split pages; the original goes to the Trash and Undo brings it
  back. **Combine into One PDF…** for marked PDFs, **Create PDF…** from
  photos (with margins if you like).
- **Print a PDF** with the printer, pages, copies, both sides and paper.
- **Panero Player:** videos and music in one window, with covers,
  the folder as the playlist, gapless music and pictures on the seek bar;
  Quick View plays through it. **Photos plays videos** too (Space plays
  and pauses).
- **Saving in Photos** uses Panero's own Save popup and file chooser; a
  replaced file goes to the Trash first.
- **Edit** for a photo in the right-click menu and Quick View;
  **Shift+F8** deletes permanently; the **Activity button** can show a
  ring, the percentage and time left, or a small card (Settings ›
  Appearance).
- Panero Photos, PDF and Player can be the **default programs** for their
  files (Settings › Desktop Integration, off at first).

## 0.6.0-dev.4

- **Panero Photos:** the image viewer has its name, a cleaner look (one
  family of line icons, a centred photo strip with round marks, one zoom
  control, a status line with the strip's button, thin scroll bars) and
  opens at the size it had last time, maximized if it was maximized.
- **Actions for photos in the file manager:** the right-click menu and
  Quick View have a Photos section: Open in Photos, Rotate Left and Right
  (without quality loss, for all marked photos, one Ctrl+Z), Print… and
  Photo Sheet….
- **Hold Shift** and the function keys show the Shift+F commands:
  Multi-Rename, View…, New File, Copy Later, Move Later.
- **The progress window** of a copy, move, delete or pack has the look of
  Panero's pop-ups.

## 0.6.0-dev.3

- **A continued copy makes cut-off files whole:** after an interruption,
  Continue copies again the files that were cut off, not only the missing
  ones; Remove Partial Files removes them too.
- **Packing shows its progress** in bytes and the file being packed.
- **A delete or a move to the Trash that fails says so** in Panero's
  pop-up, with the reason; items too large for the Trash are only deleted
  after you agree.
- **Archives:** .deb, .rpm and .war files open with their folders, and
  Enter on a .gz, .bz2 or .xz file shows the file inside (also with
  spaces in the name).
- **Split and Combine** are in a file's right-click menu; Ctrl+P is only
  Print. "Later" in Copy and Move is now **Add to Queue**. The port in
  Connect to Server is a plain field.
- **New Text File (Shift+F4)** puts the cursor on the new file.

## 0.6.0-dev.2

- **Every question is a Panero pop-up now:** New Folder, Copy and Move,
  "already there", Compress, Extract, Split, Combine, Checksums, Folder
  Sizes, Mark by Pattern, Connect to Server and Properties. Problems show
  at once under the field; the button says what it will do.
- **Copy and Move (F5, F6)** ask with one small pop-up in both modes: the
  folder with completion, recent and pinned folders as chips, and Add to Queue
  (F2) to queue it.
- **A file that is already there:** Panero shows both and Enter keeps
  both ("notes (1).txt"); Replace and Skip are one click away. Folders of
  the same name are merged.
- **Properties (Alt+Enter)** of one item: rename it, the program that
  opens it, what others may do, Run as a program.
- **Print Photos is in this build** (from 0.5.0): after saving JPEG files
  or a PDF, **Show in Panero** opens their folder in a panel with the
  files marked.

## 0.6.0-dev.1

- **Interrupted copies are not forgotten:** if Panero or the computer
  stops during a copy, move or packing, the next start says so and
  offers to continue, to remove the partial files or to keep them.
- **Cancelling packing removes the unfinished archive.**
- **The Activity list closes** after a finished copy, also while the
  pointer rests on it.
- **Questions and messages in Panero's design**, like the delete
  question.
- **Markdown in Quick View:** `.md` files appear formatted; Source shows
  the plain text.

## 0.5.0-dev.5

- **Print… prints the photo you see** (Ctrl+P in the image viewer, or
  Print… on photos in a panel). It fills the paper unless you choose a
  size such as 10 × 15; several marked photos print each on its own
  paper. **Crop…** (or C) chooses the part to print, as in Edit, also
  straightened or turned, with the sizes at hand; the photo itself is not
  changed.
- **Photo Sheet…** (Ctrl+Shift+P) puts photos of any sizes on sheets:
  save each sheet as a JPEG for a photo kiosk (dm, BIPA, …) or print
  it. Add photos with + in the strip; a green tick means cropped by you.
  The sheets are arranged again whenever photos or sizes change.
- **You name what you save:** Save PDF… and Save JPEG… ask for the name
  and the folder. Closing the viewer with an unsaved photo sheet asks
  first.
- **Measured on a real printer:** sizes print exactly, landscape sheets
  come out right, and photos keep clear of the edge the printer cannot
  reach. Print can also save its papers as JPEG files.
- **Easier window edges on GNOME:** the pointer and its size follow
  GNOME, and the edges are easy to grab. Dragging files into Flatpak apps
  keeps working.
- **Zoom in Edit's crop** with Ctrl+wheel or + and −.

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
