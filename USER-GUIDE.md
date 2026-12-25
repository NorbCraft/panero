# Panero user guide

Panero is a file manager with two panels, based on Krusader. This page covers
what you need day to day; Krusader's other tools (search, synchronizer,
archives, remote locations, user actions) are in the menus as before.

## The window

- **Toolbar** (icons only; right-click it for the icon size or text): the
  **sidebar** button at the far left; Back, Forward, Up, Home, Refresh;
  **Compress**, **Extract**, **Search** (Find); **Trash** (Open Trash, Empty Trash);
  **Hidden Files** (Alt+.), **Details | Thumbnails**, **One Panel**
  (Ctrl+Alt+O); **Quick View** (Ctrl+Q). At the right edge: **Activity**,
  **Cloud** (once a cloud drive is set up), **Quick Settings** (cogwheel) and the **menu** (☰). Settings › Appearance
  › *Menus: Menu bar* brings back the classic menu bar.
- **Panels**: each is a card with its own tabs and path bar. The active panel
  has a colored outline and a colored status row at the bottom: "11 items
  (4 files, 7 folders) · 19.6 KiB · 2 marked, 57 B" and the free space.
- **Tabs** appear when a panel has more than one. **+** (in the tab strip, or
  in the path row with one tab) and a double-click on the empty strip open a
  tab; **Ctrl+T** duplicates the current one; a middle-click closes one.
- **Path bar**: click a parent folder to go there; click the current
  folder's name or the empty part to type or paste a path. The drive button
  next to it ("System (/)") lists the drives, only the drives (**Alt+F1**
  left, **Alt+F2** right; on GNOME these keys belong to the desktop unless you
  free them).
- **Drive buttons** above each panel: System, Home, disks and USB drives (a
  click mounts them), network shares, cloud drives, phones and **Network**.
  Right-click for Open in Other Panel, Safely Remove, Hide This Button, the
  icon size and the text. Quick Settings › *Drive buttons* hides the row.
- **The other panel's folder**: the arrow in each path bar shows it in this
  panel (**Ctrl+=**); its menu does the opposite (**Alt+Shift+O**).
  **Ctrl+Left** / **Ctrl+Right** open the folder under the cursor in the
  left or right panel.
- **Function-key bar** at the bottom: Rename F2, View F3, Edit F4, Copy F5,
  Move F6, New Folder F7, Trash F8, Terminal F9. F10 still quits. Hold
  **Shift** for a moment and the keys show what Shift+F does: Multi-Rename,
  View… (a file by its name), New File, Copy Later, Move Later, Delete
  (permanently). **Ctrl+/** shows the command line, and Edit has **Delete
  Permanently** too.
- **Sort**: click a column header (**^** ascending, **v** descending), or use
  the sort button in the path row, which also works in Thumbnails and has
  **Folders First**.

- **One Panero**: a folder from another program (or `panero FOLDER` in a
  terminal) shows in a tab of the window that is open. **File › New Window**,
  **New Window** in the right-click menu of the icon, and Panero started again
  without a folder open another window, a little smaller, so that the first one
  is seen behind it.

## Ways of working

Choose on the first start, later in Quick Settings › *Work with*:

| Choice | Left click | Right click |
|---|---|---|
| **Two panels** | selects | opens the menu |
| **Two panels, commander** (like Total Commander) | moves the cursor | a short click marks; hold it for the menu |
| **One panel** (like Files or Explorer) | selects | opens the menu |
| **One panel, commander** | moves the cursor | a short click marks; hold it for the menu |

With **one panel**, the key bar has Copy, Cut and Paste, and **F5** / **F6**
ask where to: type a folder or pick a pinned, recent or usual one (a double
click copies at once). The hidden panel keeps its tabs for when you switch
back.

Krusader's own modes (Konqueror, Total Commander, custom) and the hold time
are in Settings › Advanced › Panel › Selection Mode.

## The cursor and marks

- The **cursor** is the row with the blue frame: the keyboard acts there. In
  the other panel the frame is gray.
- **Marks** are the files picked for an operation, shown in **red**. They
  stay until you remove them: moving the cursor, switching panels or the view
  keeps them.
- Mark or unmark: **Insert** (and move down), **Space** (on a folder it also
  shows the folder's size), **Ctrl+click**, **Shift+click**, and in the
  commander modes a short right-click or a right-drag over a range.
  **Alt+Minus** (Edit › Clear All Marks) clears them.
- Operations (Copy, Move, Trash, …) act on the marked files, or on the file
  under the cursor when nothing is marked.
- **Hold the right button** (commander modes, about 0.6 s; a small pie fills
  next to the pointer) for the menu. With files marked it says "Marked: N
  items" and works on them. On empty space or "..": New Folder, New Text File,
  Paste, Copy Path, Show Hidden Files, Sort By, Open Terminal Here. The Menu
  key and **Shift+F10** open it from the keyboard.

## Copying, moving and deleting

- **F5** copies and **F6** moves. A small pop-up asks for the folder: the
  other panel's (with one panel, the folder used last), typed with
  completion or chosen with the folder button; the folders used before and
  the pinned ones are chips under it. **Enter** goes, **Add to Queue** (**F2**)
  queues it after the operations already running. One file can get a new
  name: type a path that is not a folder ("~/Backup/notes old.txt").
  Operations run in the background; the **Activity** flyout opens under its
  toolbar button and closes by itself shortly after a short one.
  A folder that is typed and not there yet is made first (the pop-up says so),
  and everything goes into it under its own name.
- **F8** moves to the Trash without asking and says so, with **Undo**; the
  message goes by itself, or with its **×**. Only when the items are in
  different folders (search results) it asks first.
- **Ctrl+Z** takes back the last step: a copy, a move, a rename (all of a
  Multi-Rename), a new folder or what went to the Trash, and a short message
  says what it did. Undoing a copy deletes the copies and asks first; with
  Cancel it stays the next step.
- **Quit** while operations run says how many and asks: **Stop and Quit** ends
  all of them. What the tools write counts too (combining PDFs, a clip, an edit
  pasted on many photos). After a crash Panero offers to go on with a copy or move that was
  cut off; files that you changed since then stay as they are, and half copied
  files go to the Trash.
- **Shift+Del** (or **Shift+F8**) deletes permanently after one question that
  names the items and says "This cannot be undone". If folders among them are not empty, a
  second question offers **Skip These Folders**, **Delete All** and Cancel.
  On a cloud drive, deleting always asks and names the drive.
- When a file of the same name is already there, Panero shows both (size,
  date, which is newer or larger) and asks: **Keep Both** (Enter: the new
  one is saved as "notes (1).txt"), **Replace** or **Skip**; "Same for the
  others already there" answers the rest at once. A folder onto a folder of
  the same name is merged without asking (its files are asked about one by
  one). A file that cannot be read offers **Skip**, **Skip All**, **Retry**
  and **Stop**. A name from an old computer that is not valid (it shows a
  **�**) is named, and Panero goes on with the others: rename such a file in a
  terminal first, for example with the program `convmv`.
- The other questions are the same kind of pop-up: **New Folder** (F7),
  **New Text File** (Shift+F4) and new links say a problem with the name at
  once; **Compress** asks for the name, kind and folder (password,
  compression and parts under **More options**) and says when the archive
  is already there (**Add to It**, or **Replace**: only the new files are in
  it then); **Extract** and **Combine** ask for the folder (a new one is
  made); when a file of the archive is there already, Extract asks as Copy
  does (**Keep Both**, **Replace**, **Skip**); **Split** offers part sizes and says how many parts it
  makes (Split and Combine are in a file's right-click menu; when a part is
  damaged, Combine leaves the old file as it is and asks whether to keep the
  damaged one); **Checksums** calculates at once, **Save** writes it next to the
  files, and **Verify Checksum** on a checksum file says which files
  differ; **Calculate Folder Sizes** counts in a pop-up that can go on in
  the background; **Mark by Pattern** (Ctrl++) says how many items match.
- **Send by E-mail…** (a file's right-click menu, and Quick View for
  photos, PDFs and videos) gives the marked files to your mail program
  (Thunderbird, Evolution, KMail …) as attachments. Photos over 10 MB
  together can go as smaller copies (1600 pixels, without the place they
  were taken); your photos stay as they are. When the mail program does
  not start, Panero says so and offers the other mail programs installed
  (**Use it from now on** makes the choice the default). With a web mail
  Panero offers an installed mail program or shows the files marked, to
  attach them yourself.
- An archive's right-click menu has **Extract Here** and **Extract To…**
  (also in Quick View's footer). Extract Here puts the files into a new
  folder named like the archive (`photos.zip` → `photos`; " (2)" when the
  name is taken); an archive that holds just one folder of that name gives
  that folder.
- An archive **with a password** opens without a question; the first file that is
  read asks for it, once. Panero keeps it in memory for five minutes, or until
  it closes when you tick that, never in a file.
- **Properties** (Alt+Enter) of one item: rename it, see its kind, size,
  place and dates, change the program that opens files of its kind, what
  others may do with it, and **Run as a program**. **All Properties…**
  opens the full dialog (owner, group, special permissions).

## Activity

The **Activity** button on the toolbar opens a flyout like OneDrive's on
Windows. While files are copied, moved, packed or deleted it shows the
progress; how is set in Settings › Appearance › **Activity button**:
**Percentage and time left** (left of the button, the default),
**Ring with the percentage** (one round button with the number inside) or
**Small card** (what runs, a bar, the percentage and the time left). When
nothing runs it is a round button. The other buttons keep their places; in a
narrow window only the round button shows. The flyout has:

- the status of the file operations;
- what runs now, with progress, pause and cancel; a click on a file operation
  shows its progress window (what and where, the amount and the time left;
  **Keep in Background** or Esc hides it again, the operation goes on);
- the latest history: copied, moved, renamed, moved to the Trash and
  deleted, with **Show** to go to the item, and **Undo**.

A copy or move that starts shows in the button only; click the button to
see the details. Questions and errors still come as their own pop-ups.

The **Cloud** button right of it appears once a cloud drive is set up: with
one drive it shows that drive's icon, with several a cloud. A tick means
everything is uploaded, the ring fills while files upload or download, a
red **!** means a drive needs attention, and a gray icon means no drive is
connected yet (a drive connects when you open it). Its flyout shows each
drive's state, the uploads and downloads and their history, with a tab for
each drive when there are several, and **Open** for the drive. A file
copied into a cloud drive is in the cloud only when the Cloud button shows
the tick again.

**Open in a Window** (in both flyouts) shows all places on the left: all
activity, the file operations, the cloud drives together and each drive;
the whole history with a search field, and for each running operation from
where to where it goes and how many items are done. **Clear History**
clears what is shown. *Run Copy and Move One at a Time* (in the flyout's
**More** menu) queues new copies and moves until the current one is done.

## Sidebar

The **sidebar** button at the far left shows or hides it. It always works on
the active panel; drag the handles between its parts to give one more room.

- **Pinned**: **+** pins the active panel's folder, or drag folders onto the
  list. Right-click to move or unpin. **Ctrl+B** pins the current folder,
  **Ctrl+D** shows the pins as a menu. If a pin's drive is not connected,
  Panero offers to mount it, retry or unpin; the pin of a cloud folder connects
  its drive. A new profile starts with Home,
  Desktop, Documents, Downloads, Pictures, Music and Videos.
- **Recent**: the eight folders and files used last, in Panero and in other
  programs. A click opens a folder, or shows a file in its folder (Enter
  then opens it). Right-click › **Remove from Recent**; the section's
  options button: **Clear Recent** (nothing is deleted, and other programs'
  lists stay as they are) and **Hide Recent**, which also empties Panero's own
  list and writes nothing into it until you show it again. Right-click any section's
  title to show or hide Recent and Cloud (also in Settings › Drives &
  Sidebar).
- **Cloud**: your cloud drives and servers. **+** adds a cloud drive (Google
  Drive, OneDrive, Dropbox, pCloud, Box, Nextcloud/WebDAV, import from rclone)
  or **Connect to Server…** (WebDAV, SFTP, Windows shares/SMB, FTP; the system
  asks for passwords and Panero does not store them). **Connect to
  Server…** in the panel menu (Ctrl+N) opens a server for this panel: the
  kind, the address or a whole URL, and the servers used before as chips.
- **Devices**: connected phones (see *Phones*).
- **Drives with a password** (encrypted USB drives) have a lock; Panero asks for
  the password when you open one. When a drive cannot be mounted or removed,
  Panero says why.
- **Folders**: a tree that follows the active panel. The options button
  chooses where it starts (Home or the whole file system) and whether hidden
  folders show.

## Views and Quick View

- **Details**: sortable columns; **Ext** shows extensions separately
  (`.tar.gz` stays together). Right-click a column header to choose columns.
  Under **Details** in that menu: **Date Taken** and **Rating** for photos,
  **Dimensions** (pictures and videos), **Duration** (music and videos),
  **Pages** (PDFs and office documents), **Artist**, **Album** and
  **Camera**. They are hidden until you choose them, are read for the rows
  you see as you scroll (all of them when you sort by one), and stay empty
  on cloud and network drives. The Name column fills the panel as the
  window changes; drag a column edge to move width between two columns.
- **Thumbnails**: previews for images, PDFs, videos and other files with a
  previewer installed. **Ctrl+mouse wheel** changes the tile size and switches
  between Details and Thumbnails.
- **Compact** (View menu, **Alt+Shift+B**): only icons and names, in several
  columns. **Alt+Shift+D** goes back to Details, **Alt+Shift+T** to
  Thumbnails.
- **Hidden Files** (Alt+.) shows dot files faded.
- **Quick View** (Ctrl+Q, the eye on the toolbar) shows the file under the
  cursor in the other panel's place: images, text, PDFs (scroll or jump to a
  page), audio and video (with Panero Player; below). Markdown files (`.md`) appear formatted, with
  their headings, lists, tables and local pictures; **Source** above
  them shows the plain text, **Formatted** goes back. Links open in your
  browser. **Ctrl+C** copies the text you marked in Quick View.
- **Actions for the file type:** the right-click menu of photos has a
  **Photos** section (**Open in Photos**, **Edit** for one photo, **Rotate
  Left**, **Rotate Right**, **Create PDF…**, **Print…**, **Photo
  Sheet…**), for the marked photos or the one under the cursor; Quick View
  shows the same actions below the photo. **Edit** opens the photo in
  Panero Photos' Edit. Rotating there
  works as in Panero Photos, for all of them at once, and one **Ctrl+Z**
  turns them all back.

## Phones

A phone connected by USB appears under **Devices** in the sidebar and as a
drive button, with its own name. Unlock it and choose **File transfer** in its
USB notification, then click it; Panero opens it the way the desktop's Files
does. iPhones and iPads show their photos and videos after you unlock them
and tap **Trust**. Only one program can open a phone at a time: if Panero
says it did not open, close it in the other program and try again.
A folder with thousands of photos (**DCIM › Camera**) opens about as fast
as in Files; Panero reads a phone's folders only when you open them and
never changes or deletes anything there on its own.

## Cloud drives

**Sign-in and safety**

- Google, Microsoft, Dropbox, pCloud and Box: you sign in on the provider's
  page in your browser, so Panero never sees your password. Panero asks only
  for access to the drive's files. Google Drive and OneDrive can be added
  **read-only**.
- Nextcloud/WebDAV: use an **app password** (Nextcloud: Settings › Security),
  which you can revoke for this computer alone.
- Sign-ins are kept **encrypted** in `~/.config/panero/cloud/`, with the key
  in your desktop's keyring. Your own rclone setup is not used or changed.
  Panero brings its own, current copy of *rclone*.
- **Sign Out and Remove** (right-click the drive) ends Panero's access where
  the provider allows it and deletes the sign-in and downloaded files; for
  Microsoft it opens the page where you remove the access. Changes of
  offline files are uploaded first. When that is not possible, Panero asks:
  **Keep Them** leaves the files on this computer, **Delete Them** removes
  the copies that are in the cloud and puts the others in the Trash.

**Browsing**

- After connecting, Panero reads the drive's folder list in the background;
  then folders open at once. Panero never waits for the cloud: a folder that
  is still coming shows ">> Reading…" and you can go elsewhere. Changes made
  elsewhere appear within about 30 seconds; **Ctrl+R** reads the folder now.
  The folders of a **server** (NAS) that the computer mounted do not hold Panero
  up either while the server sleeps.
- **Quit** or **Disconnect** while files are still uploading: Panero says how
  many and offers to wait. If you quit anyway, the files stay on this
  computer and are uploaded when Panero starts again.
- When a drive is disconnected, the panels that showed it go to your Home
  folder; **Connect Again** in the message opens it again.
- Right-click a drive › **Rename…** changes only the name Panero shows.
- **Google Drive slow?** Use your own Google client ID (free, about ten
  minutes: <https://rclone.org/drive/#making-your-own-client-id>), then
  right-click the drive › **Use Own Google Client ID (Faster)…**.
- Google Docs, Sheets and Slides open in your browser; right-click › **Save a
  Copy as Office File in Other Panel** saves a .docx, .xlsx or .pptx.
- **Copy Share Link…** (right-click a file or folder on OneDrive, Google
  Drive or Dropbox) asks you first, then gets a link from the service and
  copies it: anyone with the link can view. OneDrive and Dropbox can make
  links that expire after 1, 7 or 30 days.

**Offline files**

- Files you open stay on this computer for up to 30 days (green check
  outline); others are online-only (cloud badge) and download when opened.
- Right-click files or folders: **Make Available Offline** (downloads in the
  background, see the Cloud button), **Free Up Space** (removes the local copies;
  changes not uploaded yet are never removed), and for folders **Always Keep
  on This Device (Synced Copy)**: a copy in `~/Cloud Offline/<drive>/` kept
  in sync both ways, also without internet. When a file was changed here and
  in the cloud, the newer one keeps its name and the other one is kept beside
  it with `.conflict` in its name; the Cloud button says so.
- When more than half of a synced folder was deleted on one side, or the
  folder is gone in the cloud, Panero deletes nothing and waits for your
  answer: the Cloud button gets a red mark, and **Solve…** in its list
  (or in **Offline Files…**) asks whether to delete the files on the other
  side too or to bring them back. **Repair** joins both sides again after a
  synchronization that broke off; it deletes nothing.
- A few servers (some WebDAV servers) do not keep the time of a file. Panero
  compares checksums there. A server that has neither cannot keep folders in
  sync: **Always Keep on This Device** says so. Make Available Offline works
  everywhere.
- Right-click the drive › **Offline Files…** shows the synced folders,
  **Synchronize Now**, **Solve…** and the space used.

## Panero Photos

**F3**, **Enter** or a double-click on an image opens it in Panero Photos, in
the order and filter of the panel. Arrows or the wheel browse; **Home** and
**End** go to the first and the last photo; **Space** and
**Backspace** wrap around; **Esc** returns to the photo in its panel; a
double-click on the photo goes back to Panero. For a photo opened from
another program, a double-click shows its folder in a **new tab of the
left panel**; the tabs you have open stay as they are. **F4** on a photo
opens it ready to edit. From a terminal,
`panero --tool photos FILE…` opens photos in Panero Photos only; it is
also in the applications menu. The window opens at the size it had when
you last closed it, and maximized if it was maximized then.

- The header: Previous, Next, **Mark**, **Rating**, **Trash**, Zoom (**0** fits, **1**
  is 100%), Full Screen, **Slideshow** (**F5**), Rotate Left (**Ctrl+L**)
  and Right (**Ctrl+R**), **Edit**, **Print**, **Info** (**I**).
  Right-click it to configure the buttons.
- **Rotating** saves at once without quality loss (JPEG losslessly, PNG,
  TIFF, BMP and lossless WebP pixel for pixel) and keeps the file date;
  **Ctrl+Z** turns it back. Formats that cannot be turned losslessly, and
  photos in read-only, network or cloud folders, open in the editor instead.
  A phone's **motion photo** keeps its short video.
- A photo that another program deleted leaves the strip. An animation that is too
  large to play is shown as a picture, and Panero says so.
- **Delete** moves the photo to the Trash (**Ctrl+Z** restores it). Remote
  photos load when you press **Enter** or click **Load image**.
- **Full screen**: **F**, **F11** or a middle-click. The controls hide after
  two seconds; **Ctrl+Shift+F** shows or hides the photo strip.
- **Videos** in the folder are shown with the photos when Panero Player is
  installed; their picture in the strip shows the length. A video waits at
  its first frame: **Space** or a click plays and pauses it, and the bar
  below it seeks and mutes. **Open in Player** continues in Panero Player at
  the same time. The wheel goes on to the next photo, as over a photo. Mark
  and Trash work as for photos; Edit, Rotate and Print are for photos only.
- **Rating**: one to five stars from the header's **Rating** menu or
  **Ctrl+Alt+1** … **5** (the keys above the letters, whatever the
  keyboard layout; **Ctrl+Alt+0** removes the rating). The stars are
  saved as the standard XMP rating that other photo programs read: inside
  JPEG, PNG, TIFF and WebP photos (the picture and the file date stay;
  the date moves on by one second), and in a `photo.ext.xmp` file next to
  RAW, HEIC and other photos. Ratings are set in folders on this
  computer. The strip shows the stars; the **star button** in the status
  line shows only photos with that many stars or more (the arrows and a
  slideshow pass over the others). **Ctrl+Z** takes a rating back.
- **Slideshow** (**F5**, or Slideshow in a photo's menu in the file
  manager): full screen, one photo after another; with two or more photos
  marked, only those. The bar at the bottom sets 3, 5 or 10 seconds and a
  random order (both remembered); **Space** pauses and plays, the arrows
  move, **Esc** ends the show and full screen. Videos play in the show: to
  their end, or their first 10 seconds (the bar's **Videos** menu, shown
  when the show has videos). The display does not dim
  or lock while the show runs.
- The **status line** below the photo shows its name and details; the
  button at its right shows or hides the photo strip, where the circle at
  a thumbnail's corner marks it; a marked photo's circle is red with a
  white tick, the red of marked rows in the panels.
- **Edit** (**E**, crop: **C**):
  - **Adjust**: the histogram with black point, midtones and white point;
    Exposure, Contrast, Highlights, Shadows, Whites, Blacks (**Auto Light**);
    Temperature, Tint, Vibrance, Saturation (**Auto Color**); Sharpen,
    Noise Reduction, Color Noise. Double-click a slider to reset it.
  - **Crop**: drag the frame; aspect ratios or custom sizes; **Angle**
    straightens up to 45°; rotate and mirror. **Enter** applies the crop.
  - **Resize**: pixels, percent, centimeters, millimeters or inches.
  - **Markup**: arrows, rectangles, ellipses, text, a highlighter, and
    **Blur** or **Pixelate** for an area (faces, names, number plates).
    Drag on the photo to draw; with **Text**, click and type, then
    **Enter**. Choose the color and the size (Small, Medium, Large) before
    drawing, or pick an item with **Select** to move it, change it or
    remove it (**Delete**). Every change can be undone. The markup is saved
    into the photo with the other edits; it turns and crops with the photo
    and is not part of **Paste Previous Edit**.
  - Hold **Compare** or **\\** to see the original. **Ctrl** + wheel zooms.
- **Ctrl+S** saves: **Replace Original** (a copy of the original goes to the
  Trash first) or **Save a Copy…** (never overwrites a file). Photos keep
  their metadata at full quality; **Advanced** can leave out the location
  (the names of places too). When another program changed the photo meanwhile,
  Panero asks before it replaces that version.
  RAW files are never changed: **Save Edit** keeps the adjustments in an XMP
  file next to them, **Export a Copy…** writes a JPEG.
- **Find Similar Photos** (a photo's right-click menu): the photos of the
  folder taken within seconds of each other with the same view (a burst,
  the same shot again) are shown in groups on the right with the size of
  each photo, the best of each with a star: the sharpest of the large ones.
  A thumbnail shows its photo. **Keep the Best** marks
  the other photos of a group, **Keep the Best of Every Group** those of
  all groups; marks can be changed in the strip as always. **Move N to
  Trash** puts the marked photos in the Trash at once, and **Ctrl+Z**
  brings them all back. Photos in network and cloud folders are left out.
- **The same edit on other photos**: after saving, **Ctrl+Shift+V** in Edit
  pastes it onto the photo shown. **Paste Edit to Marked Photos…** (in the
  menu of Edit's paste button, and in the photo's right-click menu) puts it
  on all marked photos at once, after one question: **Save Copies** writes
  `name-edited.jpg` (or `.png`, `.tif`) next to each photo, **Replace
  Originals** changes them in place with each original in the Trash (RAW
  photos keep the edit in their XMP file; photos that can only be saved as
  a copy are listed and left alone). The crop follows each photo's shape.
  It runs in the background (Activity shows it and can stop it), and one
  **Ctrl+Z** undoes all of it: the copies go to the Trash, the originals
  come back. Photos in network and cloud folders are left out.
- An edit you have not saved is still there after a crash, a restart or a log-out:
  open the photo again and Panero offers it.

**Panero Photos** also appears in other applications' **Open With** menu;
**Show in Panero** opens the folder there with its marks.

## Panero PDF

**F3** on a PDF opens it in Panero PDF; so do **Open in PDF** in its
right-click menu and in Quick View (at the page Quick View shows). From
a terminal, `panero --tool pdf FILE…`; it is also in the applications
menu. A file opens where you left it. With two or more PDFs marked,
**Combine into One PDF…** in the right-click menu puts all their pages,
in the panel's order, in a new PDF; it asks for the name and the folder
like Extract… below. The chapters and attached files of the first PDF go
along. PDFs that need a password are named, and nothing is written.

- **Tabs:** a second PDF, opened from Panero or with **Open…**, comes into
  the same window as a tab; a file already open shows its tab. The tabs
  appear above the header as soon as two PDFs are open. **Ctrl+Tab** and
  **Ctrl+Shift+Tab** move between them; **Ctrl+W**, the tab's **×** or a
  middle click closes one. Drag a tab down off the tab row to put it in
  a window of its own, and drag a tab onto another Panero PDF window's
  tabs to make it a tab there (a right-click on a tab offers **Move to
  New Window**, **Close Tab** and **Close Other Tabs**). Closing a
  window with several PDFs asks first.
- **Open…** (**Ctrl+O**, also on the start page when Panero PDF is
  started without a file) shows Panero's own file chooser in the
  window: the places on the left (Home, Documents, Downloads, the
  folders used last, USB drives) and only the folders and PDFs on the
  right. Double-click a file or press **Enter**; **Ctrl+L** takes a
  typed path; **Backspace** goes up; **Esc** chooses nothing. The start
  page lists the recent files; **Clear the List** forgets them.

- The pages run one below the other. The **page column** on the left
  (**F9**) shows the pages or, under **Outline**, the chapters; a click
  goes there. Type a page number in the header (**Ctrl+G**) and press
  **Enter**.
- **Zoom**: Fit Width (**W**), Fit Page (**0**), 100% (**1**), **+** and
  **−**, or **Ctrl** + wheel. **Rotate View** (**Ctrl+L**, **Ctrl+R**)
  turns the pages on the screen only; the file stays as it is.
- **Search** (**Ctrl+F**): the hits are marked on the pages, the status
  line counts them; **Enter** or **F3** goes to the next, **Shift+Enter**
  or **Shift+F3** to the previous. **Esc** clears the search.
- **Select Text** (**V**, the arrow in the header) and **Hand** (**H**, the
  hand next to it) work as in Adobe Reader. With Select Text, drag over the
  text or double-click a word, then **Ctrl+C**; **Ctrl+A** selects the text
  of the page shown. With the Hand, drag to move the pages; a click on a
  link still follows it. The middle mouse button drags the pages with
  either. A right-click offers Copy, Select All on This Page, Select Text
  and Hand. Panero PDF remembers the choice.
- **Links** inside the file jump to their page; a web or e-mail link asks
  before it opens your browser. Other links are not followed.
- **Presentation** (**F5**): one page per screen; arrows, **Space** or a
  click move, **Esc** ends it.
- A protected PDF asks for its password; Panero never saves it.
- **Print** (**Ctrl+P**, or **Print…** in a PDF's right-click menu and
  in Quick View): the PDF itself goes to the printer. On the right,
  choose the printer, the pages (**All**, **This Page** or a **Range**
  such as `1-3, 5, 8-`), the copies, **Both Sides** when the printer
  can, the paper and **Fit to Paper** or **Actual Size**. The pages
  that are not printed are faded. **Print** (or **Ctrl+P** again)
  sends them; **Esc** or **Close** goes back to reading. Printing needs
  CUPS' `lp` (package `cups-client`); a protected PDF is sent as an
  opened copy that Panero deletes at once. Your notes are printed as well. You
  can close the window at once: Panero sends the file to its end, and a
  printer you add meanwhile is there when Print opens again.
- **Pages** (the blue button in the header) shows the pages as a grid.
  Select pages (click, **Ctrl**/**Shift**+click, **Ctrl+A**), then
  **Rotate Left**/**Rotate Right** (**Ctrl+L**, **Ctrl+R**) or **Delete**.
  Drag pages to move them (or **Alt+←**/**Alt+→**, **Alt+Home**/**Alt+End**);
  **Insert…** (**Ctrl+I**) puts the pages of other PDFs, chosen in the
  file chooser, after the selected pages; dropping PDF files from
  Panero's panels on the grid does the same where they are dropped.
  Photos can be inserted the same way: each becomes a page of the size
  of the page before it, turned like the photo, with the whole photo
  on it.
  **Extract…** (**Ctrl+E**) saves the selected pages, as they are shown,
  as a new PDF; **Split…** saves all pages as several PDFs, a new one
  beginning at each selected page or every few pages. Both ask for the
  name and the folder (**Other Folder…** opens the file chooser); several
  files get numbers after the name. The new files have only the pages: no
  chapters and no files attached to the whole PDF. A file of the same name is replaced
  only after asking, and goes to the Trash. The open PDF stays as it is;
  **Ctrl+Z** after leaving Pages moves the new files to the Trash.
  **Shift**+click selects the pages from the one clicked before.
  **Undo**/**Redo** (**Ctrl+Z**, **Ctrl+Shift+Z**) step through the
  changes. Nothing is written until **Save** (**Ctrl+S**): the original
  goes to the Trash, and **Ctrl+Z** afterwards (Panero's Undo) brings it
  back. **Cancel** or **Esc** leaves without saving (Panero asks when
  something was changed). The pages of a protected PDF cannot be changed.
  Saving needs the program qpdf.
- **Fill & Sign** (the blue button beside Pages) fills in forms, signs
  and adds notes.
  Three tools at the top:
  - **Fill**: the form's fields are marked on the page; click one and
    type, tick check boxes, choose in lists. **Tab** goes to the next
    field. Fields of one name (your name on every page) are filled in
    together.
  - **Sign**: **Draw…** opens a pad to sign with the mouse, a touchpad or
    a pen; **From a Photo…** takes your signature from a photo of it on
    white paper (a slider removes the paper). Panero keeps your
    signatures in its data folder, readable by you only; **Remove
    Signature…** deletes one. Click a signature to put it on the page,
    drag it into place and drag its corner to make it bigger or smaller.
    It is a **picture** of your signature on the page, not a digital
    signature: it carries no certificate.
  - **Notes**: **Highlight** (select text with the mouse), **Note** (click
    where it goes and write it), **Arrow**, **Rectangle**, **Ellipse**
    (drag) and **Text** (click, type, **Enter**), in six colors and three
    sizes, as in Markup for photos. With **Select**, drag a note or a
    signature to move it; **Delete** removes it; a double-click changes a
    note's text.

  **Undo**/**Redo** (**Ctrl+Z**, **Ctrl+Shift+Z**) step through the
  signatures and notes; typing in a field has its own Undo. Nothing is
  written until **Save** (**Ctrl+S**): the values and notes go into the
  PDF so other PDF readers show them, the signatures become part of the
  page, and the original goes to the Trash; **Ctrl+Z** afterwards brings
  it back. **Cancel** or **Esc** leaves (Panero asks when something is not
  saved). A protected PDF cannot be filled or signed. Signing needs the
  program qpdf.
- **A digitally signed PDF** (with a certificate) loses its signature when it is
  changed. Pages and Fill & Sign say so before they save and offer a copy.
- A PDF you may not write to is never replaced: save a copy. Changes you
  have not saved are offered again after a crash, a restart or a log-out.
- **Info** (**I**) shows the pages, the page size and the file
  size. **Esc** closes the window (it asks first when it has several
  PDFs).

## Panero Player

**F3** on a video or a music file opens it in Panero Player; so does
**Open in Player** in Quick View, which continues at the time Quick View
was at. From a terminal, `panero --tool player FILE…`; it is also in the
applications menu. **Open…** (**Ctrl+O**) shows Panero's file chooser;
without a file the window lists the recent ones.

- **Quick View** shows a video's first frame and a music file's cover,
  title and artist. **Space** (after **Tab** into Quick View) plays and
  pauses, **←**/**→** go five seconds back or on, **M** mutes; a click on
  the video plays or pauses.
- In the Player, **Space** plays and pauses; **←**/**→** go five seconds
  back or on, with **Shift** a minute; **,** and **.** step one frame
  while paused; **↑**/**↓** or the wheel change the volume; **M** mutes;
  **F** or **F11** or a double-click switches full screen, **Esc** leaves
  it. The controls hide while a video plays and come back when the mouse
  moves.
- The strip below shows the folder's videos or music; **Page Up** and
  **Page Down** play the previous and the next file. Under **⋯**, **When
  a File Ends** chooses Stop, Play the Next File or Repeat It; music
  plays on without a gap. A film that cannot be played is named, and the next
  one plays. The display stays on while a film plays.
- A video longer than five minutes starts where you left it; **Start
  Over** in the note goes back to the beginning.
- **Subtitles** (the speech bubble): the video's own tracks, or a
  subtitle file with the video's name next to it (`film.srt`,
  `film.en.srt`), and the text size. **⋯** also has the audio track, the
  speed and the chapters.
- **Save Frame** saves the picture shown as JPEG or PNG next to the
  video; **Ctrl+Z** in Panero moves it to the Trash. **Open In** plays
  the file in another program. **Info** (**I**) shows the length, the
  picture, the sound and the subtitles. **Ctrl+W** closes the window.
- **Trim** keeps a part of a video as a new file. It is in the Player's
  header, and **Trim…** is in a video's right-click menu and in Quick
  View. The frames of the video lie below it: drag the two handles to
  the part to keep, or click where to look and press **I** (the start
  here) or **O** (the end here); **Home** and **End** go to the handles.
  **Play Selection** (**Space**) plays the part. A copy that is not
  re-encoded can only start at a key frame, so the start moves to the
  nearest one when you let it go, and the bar says so. **Save Clip…**
  (**Ctrl+S**) writes the copy next to the video ("film 0.12.4-0.47.0.mp4")
  in the same format and quality, with the date and the place it was filmed, its
  chapters and (in `.mkv` files) its fonts; what the format cannot hold is
  named. The video itself stays as it is. **Esc** stops a save under way or leaves Trim;
  **Ctrl+Z** in Panero moves the new clip to the Trash.

## Panero Text

**F3** or **F4** on a text file (plain text, Markdown, code, configuration
files, logs) opens it in Panero Text, ready to edit; so does **Open in
Text** in the file's right-click menu and in Quick View, which continues at
the line Quick View showed. **Shift+F4** makes a new text file there. An
editor program set in **Settings › Advanced › General › Editor** takes F4 and Shift+F4
instead. From a terminal, `panero --tool text FILE…`; it is also in the
applications menu.
Panero Text is Panero's only viewer and editor: photos, PDFs, videos and
music open in their own tool with F3, and **every other file** opens here.
A file that is not text shows its **bytes** (their place, their values and
the characters they stand for); nothing is changed.
**Open…** (**Ctrl+O**) shows Panero's file chooser; without a file the
window lists the recent ones.

- Several files are **tabs** at the top (**Ctrl+Tab**, **Ctrl+W**); drag a
  tab out into its own window and back. A changed file's tab has a dot;
  closing it asks **Save**, **Don't Save** or **Cancel**.
- **Save** (**Ctrl+S**) writes the file safely: a new copy is written and
  then put in its place, so a full disk or a crash leaves the file as it
  was. Only what you typed changes: line endings, encoding, spaces at the
  end of a line and a missing last line break stay as they are. The first
  save of a file puts the version from before into the Trash: **Undo** in
  the notice, or **Ctrl+Z** in Panero, brings it back. A link is followed:
  the file it points to is changed and the link stays.
- **Save a Copy…** (**Ctrl+Shift+S**) saves the text under another name or
  in another folder. When saving fails, the message offers it too.
- **When another program changes the open file**, Panero Text shows the new
  version, or, if you typed something, says so and lets you choose: **Show
  the Other Version** or **Keep My Version**. Save asks before it replaces
  the other version, which then goes to the Trash. If the file is deleted,
  the text stays in the window and Save puts it back.
- **Find** (**Ctrl+F**) and replace (**Ctrl+R**) work in a bar under the
  text; **Undo** and **Redo** are in the header and on **Ctrl+Z** and
  **Ctrl+Shift+Z**.
- **Markdown** files show their formatted text beside them, scrolling
  together; **Preview** in the header turns it off.
- **View** has word wrap, line numbers, spaces and tabs and the text size;
  its submenu **More** has Go to Line, code folding, the mini map, spelling while
  typing, bookmarks, the vi typing mode, indentation, colors and **Editor
  Settings…**. What you choose under View is kept for every file. The
  right-click menu has the editor's own commands.
- The status line shows the line and column; the **encoding**, the **line
  endings** (LF, CRLF) and the **type** (for the colors) are menus there.
- A file you cannot change opens **read only**; **Edit as
  Administrator…** lets you change it, and Save then asks for the
  administrator's password. Files over 50 MB open read only, at once
  whatever their size.
- **Files on servers and phones** open too: Panero Text works on a copy in
  its own folder and sends it back each time you save. When sending fails,
  it says so and keeps your changes in the tab.
- What you type is kept in Panero's own folder
  (`~/.local/share/panero/text-recovery`), never beside your files: after a
  crash, opening the file again offers to recover it.
- Each file opens again where you left it.

## Printing photos

Three commands, in the menu of Photos' **Print** button and
when you right-click photos in a panel. The originals are never
changed.

- **Print…** (**Ctrl+P**) prints the photo shown, or each marked photo on
  its own paper. It **fills the paper** unless you choose a size: 9 × 13,
  10 × 15, 13 × 18, 15 × 20 (the sizes photo labs print, for example
  10.2 × 15.2 cm), 3.5 × 4.5 (passport photos) or **Custom**: click the
  grayed width or height, type, and press **Enter**. Copies of a small size
  share a paper. **Fill the frame** crops to the size; **Whole photo**
  keeps all of it with white edges. With one photo, the print follows the
  photo you browse to; **+** in the strip (or **Insert**) adds more.
  **Print to** a printer, a PDF, **JPEG Files for a Photo Lab** (each
  photo alone at its print size, no paper: upload them and order that
  size) or **Sheets as JPEG Files** (each paper as a JPEG, the photo on
  it at its size).
- **Create PDF…** is Print with **Save as PDF**: each photo on its own
  page, the paper and the photo size as in Print. **Quality**: **Original**
  (the photos at 300 ppi, as printed) or **Smaller** (150 ppi, a much
  smaller file for e-mail). **Margins**: **None** (the photos up to the
  page's edges) or **Small** (a white edge of 1 cm). Print… afterwards
  still starts with your printer.
- Saving from Print, Create PDF or Photo Sheet, and **Save a Copy…** in
  the editor, use Panero's own Save popup: name, folder (Pictures at
  first, then the last one used) and, for a copy, the format. A file you
  agree to replace goes to the Trash first.
- **Photo Sheet…** (**Ctrl+Shift+P**) arranges photos of any sizes on
  sheets. **Save to** **Sheets as JPEG Files** (one JPEG per sheet at 300
  ppi, without an edge: print them at a photo kiosk in the sheet's size,
  for example 10 × 15), a printer, or a PDF. Choose the **Sheet** and its
  orientation. Click a photo on the sheet to choose its size, copies or
  crop, or to **Remove** it; **+** in the strip adds photos. The sheets are
  arranged again whenever photos or sizes change. Drag a photo to move it;
  **Arrange Again** places all of them again.
- **Crop…** (or **C**, or double-click a photo on the sheet) is Edit's
  crop, only for the print: drag the frame or its handles, zoom with
  **Ctrl+wheel**, straighten, rotate or flip, or choose another size
  there. **Done** (**Enter**) keeps
  it, **Cancel** (**Esc**) leaves it as it was. Cropping a photo adds it.
  In the strip, **✓** means in the print, a **green ✓** cropped by you,
  **+** not in it. A photo taken out keeps its crop until the viewer
  closes.
- The sheets lie one under the other: the wheel scrolls through them,
  **Ctrl+wheel** zooms, the bar at the bottom shows which one you see.
- Panero adds no margin. The shaded edge is what the printer cannot
  reach; Panero keeps at least 6 mm free at the right and the bottom of
  the page, where home printers often reach less than they report. A
  landscape sheet is sent to the printer as an upright page with the
  sheet turned on it, as printer drivers expect. When a photo fills the paper, Panero prints **borderless** if
  the printer can: the printer then enlarges the photo slightly past the
  edges, so a thin strip is cut off.
- If a photo is too large or overlaps another, Panero says so and offers
  a way out (**Print Borderless**, **Make It Fit**, **Arrange Again**); it
  never makes photos smaller by itself. **Print…** opens the printer's
  settings for quality and paper type. Print a PDF at its **actual size**
  (100 %, not "Fit to page").
- **Save PDF…** and **Save JPEG…** ask for the **name** (filled in; type
  over it) and the **folder**: the photos' folder, Pictures, Desktop, the
  one used last, or **Other folder…**. Several files get numbers after
  the name ("Photo sheet 1.jpg", "Photo sheet 2.jpg"). A file of the same
  name is replaced only after asking; on a phone or cloud drive it stays,
  and the new file gets "(2)" in its name. After saving, **Show in
  Panero** opens the folder in a panel with the saved files marked (a PDF
  also has **Open**).
- **Close** (or **Esc**) leaves; your photos and crops stay until the
  viewer closes. Closing the viewer with an unsaved photo sheet (or a
  changed print) asks first: **Save…**, **Don't Save** or
  **Cancel**.

## Multi-Rename (Ctrl+M)

Mark the files and press **Ctrl+M**. The patterns are Total Commander's:

| Pattern | Gives |
|---|---|
| `[N]` / `[E]` | old name without extension / old extension |
| `[N3]`, `[N2-5]`, `[N2,3]`, `[N2-]`, `[N-3-]` | 3rd character, characters 2–5, 3 from the 2nd, from the 2nd to the end, the last 3 (also `[E]`) |
| `[C]` | counter (start, step and digits on the right; `[C10+5:3]` in the pattern) |
| `[P]` / `[G]` | the folder's name / the folder above |
| `[YMD]` `[hms]`, `[Y]` `[M]` `[D]` `[h]` `[n]` `[s]` | date and time of the last change |
| `[d]`, `[d:YYYY-MM-DD HH.mm.ss]` | when the photo was taken (from the camera; otherwise the last change), arranged with YYYY, YY, MM, DD, HH, mm and ss |

**Saved settings › Date taken** names photos like `2025-01-02 10.00.00.jpg`.

Search & replace takes several terms separated by `|`, with options for
case, first match only, the extension and regular expressions. The list shows
every new name first; problems are red and **Rename** waits until there are
none. **Undo Last Rename** works also after closing the dialog. When a rename
fails, the files renamed before it get their old names back.

## Comparing files

Tools › **Compare by Content…** opens KDiff3 for the file under the cursor in
each panel, two marked files, or a file of the same name in the other panel;
also for two folders. If KDiff3 is missing, Panero offers to install it.
Tools › **Synchronize Folders…** (Ctrl+Y) compares names, sizes and dates
instead, and copies what is newer. With **Asymmetric** the left folder becomes
like the right one: what is only on the left goes to the Trash (**Ctrl+Z**
brings it back); on a server it is deleted permanently, after a question. A file
that changed after the comparison stays as it is. When something was left out,
a list says what and why, and **Compare Again** shows what is left to do.

## Finding files

**Find** (**Ctrl+F**, Edit › Find…, the toolbar's **Search**) opens a bar on
top of the panel. Typing still jumps to a matching name in the list;
**Enter** searches the panel's folder and its subfolders.

- **Words** must all be in the name ("holiday 2025"), in any order and
  case; `*` and `?` make a pattern (`*.pdf`).
- **Subfolders** (on by default) and **Inside Documents** are switches
  beside the field. Inside Documents also finds the words in the text of
  documents: text and Markdown files, PDF and office documents. What the
  desktop's own search index knows comes at once; then Panero reads every
  other document, PDF and office files last, with **Stop** and the count in
  the status line.
- **Type**, **Date** and **Size** narrow the search (Photos, Documents,
  Music, Videos, Archives; Today, This Week, This Month, This Year; over
  10 MB, 100 MB or 1 GB). A chip alone, without words, finds every such
  file ("Size › Over 1 GB"). Changing a switch or a chip searches again.
- The **results** replace the panel's list, with a **Folder** column
  ("~/Documents/Notes"); the status line says "Search results in
  Documents · 48 found". Marks, Copy, Trash, Compress, Quick View and the menus
  work as in any folder; **Enter** on a folder opens it, and **Back** returns
  to the results. The first 5,000 are shown; refine the search for more.
- **Esc** or the bar's **×** goes back to the folder. Each panel has its
  own results.
- Cloud and network folders are not searched (the status line says how
  many were left out); in a cloud folder itself, only the names in that
  folder are searched.
- Krusader's search window, with every option, is Tools › **Advanced
  Search…** (**Ctrl+S**).

## Duplicates

**Find Duplicates…** is in a folder's right-click menu (also for marked
folders), in the menu of the panel's empty space and under Tools. It asks
first, with **Include subfolders**, then lists the files with the same
content over the other panel, as Quick View does.

- The groups come with the largest saving first ("12 groups · 3.4 GB can
  be freed"). Empty files are left out, and hidden files when the panel
  hides them. Cloud and network folders are never read: the line says how
  many were left out.
- Nothing is marked at first. **Keep: Newest, Oldest, Shortest Path** or
  **In Folder** marks all the other copies of every group; Space or Insert
  marks one file. A group always keeps one copy unmarked.
- **Enter** shows the file in its folder; **Tab** moves between the files
  and the list; **Esc** closes it.
- **Move Marked to Trash** (or **F8** in the list) asks once and lists the files. A file changed
  since the search stays where it is. **Ctrl+Z** brings the files back.
  **Find Again** looks through the same folders again.

## What takes space

**What Takes Space** (Tools, **Alt+Shift+S**; a folder's right-click menu;
the menu of the panel's empty space) counts the panel's folder, or its one
marked folder, and shows it over the other panel, as Quick View does.

- The subfolders and files come with the largest first, with their size
  and a bar of how much of the folder they take. Hidden files count; a
  file with two names (a hard link) counts once. The **Trash** is one row.
- **Enter** or **Right** goes into a folder, **Backspace** or **Left**
  back out (also the arrow before the folder's name). **Enter** on a file
  shows it in its folder; **Tab** moves between the files and the list;
  **Esc** closes it.
- **Map** shows the same folder as rings around it, the larger the wider
  (Krusader's Disk Usage map): a click on a ring goes into its folder, a
  click in the middle back out. **List** shows the list again.
- Cloud and network folders are not counted at first ("Not counted"):
  **Enter** on the row counts it. Counting a cloud folder itself asks
  first. Other drives mounted inside the folder are not counted either
  (**Enter** counts them); the system's own folders (`/proc`, `/sys`,
  `/dev`, `/run`) never.
- **Move to Trash** (or **F8** or **Delete** in the list) asks once and says
  how much the marked rows take; the sizes shrink at once and **Ctrl+Z** brings them back.
  **Count Again** counts the same folder again.

## Quick Settings and Settings

**Quick Settings** (the cogwheel) applies each change at once: Light, Dark or
System; icons (Papirus, the desktop's or Windows 11); density; *Work with*;
hidden files, drive buttons and the Cloud section. A change of look shows
**Restart**; folders and tabs are kept. **All Settings…** opens Settings.

**Settings** (**Ctrl+,**):

- **Appearance**: light or dark, the Panero look, font, toolbar icons, icon
  theme, folder color, menu button or menu bar, and the file list colors.
- **Panels**: density, row height, icon size, stripes, hidden files,
  thumbnails in Details, the check badge on marked files.
- **Mouse & Keys**: how the mouse selects, the hold feedback, shortcuts.
- **Drives & Sidebar**: drive buttons, the drive list button, the
  sidebar's Recent and Cloud sections.
- **Desktop Integration**: Panero as the default file manager, and
  Panero Photos, Panero PDF and Panero Player as the default programs (below).
- **Advanced**: Krusader's original pages.

**Restore Defaults** resets the page shown. **Help › Welcome Assistant**
shows the first-start steps again.

The **first start** is a short assistant: the way of working, the look,
the pinned folders (Recent, hidden files), cloud drives, what opens with
Panero (folders and the tools' files, each off until turned on), and three
keys to start with. Each step has **Skip** (keep its defaults); **Set Up
Later** starts Panero at once with the defaults for the steps not done.

## Panero as the default file manager

Settings › **Desktop Integration** › *Open folders from other applications in
Panero*: "Show in folder" in a browser or mail program (all the files it
names are marked), and folders opened
from the desktop or another application, open in a Panero tab, and Panero
comes to the front. **Log out and back in** (or restart) after switching:
until then, applications that are already open may keep using the previous
file manager. Turn it off to give folders back to the desktop's file manager.

Below it, **Default programs** has one switch per tool: *Open photos with
Panero Photos*, *Open PDFs with Panero PDF* and *Open videos and music with
Panero Player* and *Open text files with Panero Text*. At its first start
after installing, Panero switches them on, once (a switch you have already
set stays as you set it).
Switched on, photos, PDFs, videos or music opened from the desktop,
a browser or another application open in the Panero tool; switched off,
they go back to the program that opened them before (its name is shown
under the switch). When you choose another program in the desktop's settings,
the switch is off here too. Panero does not switch them on again. In Panero, F3
opens them in the tool either way.

**Open and Save dialogs** (*Show Panero's dialog when other applications open
or save files*, off at first): Firefox, Chromium, Flatpak applications and
newer GTK applications then show Panero's dialog when they open or save a
file. It looks like Panero itself:

- on the left the sidebar with **Pinned**, **Recent**, **Cloud**,
  **Devices** and the **folder tree**;
- at the top the panels' **path bar**: click a folder in it, or press
  **Ctrl+L** and type a path;
- the folder's files in the panels' columns, **New Folder**, **hidden
  files**, the kinds of file the application offers, a name to save under,
  and **Replace** asked for a file that is already there. **Ctrl+Enter**
  takes the folder shown;
- **Details | Thumbnails** and **Sort** at the top right, as on the toolbar
  (or **Alt+Shift+D** and **Alt+Shift+T**; **Ctrl** and the mouse wheel change
  the size), and **Quick View** (**Ctrl+Q**) beside the files, with the
  picture, text, PDF or video the cursor is on. The next dialog opens the
  way you left this one;
- a folder that takes no files is refused with the reason, and files the dialog
  cannot show (names that are not valid) are counted.

A click on a **cloud drive** that is not connected connects it; when Panero
is not running, it starts minimized for that and stays open, because the
drive needs it. The application decides which dialog it shows: some draw
their own (LibreOffice, Visual Studio Code, a few of the desktop's own
applications) and keep it. When
Panero's dialog cannot open (or shows nothing within 5 seconds), the
desktop's own dialog opens instead, so an application never loses its
dialog. The desktop's portal reads this setting when it starts, so
turning the switch on or off asks: **Restart the Portal Now** (open
applications keep working; their next dialog is the new one) or **At the
Next Sign-In**. It needs Panero installed from its package. To try it:
in Firefox press **Ctrl+O** (Open File): Panero's chooser opens. Switch this
off before you remove Panero from the computer: otherwise other
applications have no Open and Save dialog until you sign in again.

## Panero for Windows

Panero for Windows is the same program, for Windows 11 (and Windows 10, on which
it is not tested). This chapter names what is different there; everything else in
this guide holds for both, with **Recycle Bin** in place of Trash.

- **Install:** run `panero-<version>-windows-x64-setup.exe`. The file is not signed
  yet, so Windows may say **Windows protected your PC**: choose **More info**, then
  **Run anyway**. A tick in the installer adds **Open in Panero** to the right-click
  menu of folders and drives in Explorer; on Windows 11 it is under **Show more
  options**. A newer installer updates Panero and keeps the settings.
- **Photos, PDF, Player and Text** are in the Start menu and in Explorer under
  **Open with**. Only you can make one the default program: Settings › **Windows
  Integration** opens the right page of Windows' settings for each.
- **Right-click menu:** Explorer's own menu with Panero's commands on top, or
  Panero's menu (Settings › Windows Integration, or Quick Settings).
- **Clouds:** the folders of the OneDrive, Google Drive and Dropbox programs are in the
  sidebar under **Cloud**, with **Always Keep on This Device** and **Free Up Space** in
  the right-click menu. Those programs upload and sign in, not Panero, so there is no
  Add Cloud and no Cloud button.
- **Servers:** shared folders of other computers (`\\computer\folder`) open under
  **Network**, in the path bar, or with **Open Network Path…** (Ctrl+N), which asks for
  the name and password with Windows' own question when the computer wants them.
- **Phones** are in the sidebar and in the drive list when they are unlocked and set to
  **File transfer** (iPhone: tap **Trust**).
- **Files that only an administrator may change** (in `C:\Program Files`, for
  example): Panero copies, moves, renames and deletes them after Windows' own question
  whether the changes are allowed. Panero Text saves them with **Edit as
  Administrator…**.
- **Printing:** Photos and PDF have Panero's print page; **Printer Settings…** opens the
  printer's own window.
- **Send by E-mail…** opens a new message in the mail program that is set up in
  Windows. The new Outlook does not take files from other programs; Panero then says so.
- **Compare by Content** opens WinMerge or KDiff3 when one of them is installed.
- **Commands** of the command line and of user actions are those of the Command Prompt
  (`dir`, `copy`, …), and `D:` or `cd` goes to another drive or folder in the panel. User
  actions that you made on Linux may need other commands here.
- **Not there:** Panero's Open and Save dialogs for other programs, encrypted
  drives (Windows unlocks them itself), owners and groups of the Linux kind, ISO
  images as folders (Windows mounts them), a terminal inside Panero's window (F9 opens
  Windows' own), Locate (Find is there), and servers with SFTP, FTP or WebDAV.
- **Files:** settings `%LOCALAPPDATA%\panerorc` and `%LOCALAPPDATA%\panero`. They stay
  when Panero is removed.

## Logging out with unsaved work

When you log out or restart with an unsaved photo, PDF or text, the desktop names
Panero as the reason to wait, or Panero asks: **Cancel Log Out** or **Log Out**.
What was not saved is kept on this computer in either case, and offered when
you open the same file again.

## Help, settings files and updates

- **User Guide** (and every Help button) opens this page on GitHub, always for
  the newest version. The guide of the version you have comes with the
  package: `zless /usr/share/doc/panero/USER-GUIDE.md.gz`, also without a
  network.
- **Keyboard Shortcuts (F1)** lists every shortcut with a filter;
  **What's New** shows the changes of each version; **Report a Problem…**
  shows your system details and Panero's recent messages to copy into an
  issue on GitHub (nothing is sent automatically).
- **Settings › Export Settings…** saves settings, toolbar, shortcuts, pins and
  user actions in one file that only you can read. Cloud sign-ins are not
  included; the folders, files, servers and searches you used last only when you
  ask for them. **Import Settings…** checks the file, keeps each replaced file as
  `<name>.before-import` (then `.before-import-2`, …) and restarts Panero.
- **Coming from Krusader**: the first start offers to copy Krusader's
  settings, bookmarks and user actions (later: Settings › Import Krusader
  Settings; what only Panero has stays). Krusader's own files are never changed.
- **Files**: settings `~/.config/panerorc`; pins and user actions
  `~/.local/share/panero/`; cloud sign-ins `~/.config/panero/cloud/`;
  downloaded cloud files `~/.cache/panero/cloud/`; synced copies
  `~/Cloud Offline/`.
- **Updates**: Panero does not update itself. New versions are on
  <https://github.com/NorbCraft/panero/releases>: install the newer `.deb`
  (settings are kept). A newer AppImage replaces the old one (Gear Lever and
  AppImageLauncher can do it); not every version has one, and then the
  AppImage you have goes on working. **What's New** opens once after an
  update.
