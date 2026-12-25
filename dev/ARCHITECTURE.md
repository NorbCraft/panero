# Panero architecture

How the code is organised, which parts are Krusader's and which are
Panero's, the rules every module follows, and where new work belongs.
Build and conventions: `CONTRIBUTING.md`. Current work: `dev/PLAN.md`.

## 1. In one paragraph

Panero is one executable, `panero`, built from Krusader 2.8.1 (Qt 5, KDE
Frameworks 5, C++11) plus Panero's own units. Krusader supplies the
twin-panel engine: panels and views, the file system layer on KIO, jobs,
archives, search, synchroniser and its settings dialogs. Panero adds a
modern look and toolbar, the commander input model (right-button marking,
hold menu), cloud drives through a bundled rclone, Quick View, a job and
activity window with Undo, one Settings window, What's New and help, and
an image viewer and editor. Panero's code lives in `panero*.cpp/.h` files
next to the Krusader code it extends, or in its own module directory.

## 2. Processes and entry points

| Start | What runs |
|---|---|
| `panero [URL]` | the file manager. It owns the session D-Bus name `io.github.norbcraft.panero` and exports the panel managers and the image viewer object (`app/main.cpp`). |
| `panero --image-viewer FILE…` | if a Panero process already owns the D-Bus name, the files are handed to it (`openImages`) and the new process exits. Otherwise this process becomes a viewer-only Panero: it opens the viewer and starts the file manager only when the user asks for it (for example "Show in Panero"), and quits when the last viewer window closes. |
| `panero --tool photos\|pdf\|player\|text FILE… [--position P]` | the tool service (`app/Tools/`): a running Panero takes the files over through D-Bus `/Tools` (`open(tool, urls, position, activationToken)`) and the new process exits (0 when opened, 2 when the tool is missing). Otherwise this process runs only the tool and quits when its last window closes. `photos` is the image viewer (`--image-viewer` is its alias); the others are plugins loaded on first use. |
| KIO workers `krarc`, `iso` (`plugins/`) | separate processes started by KIO for archive and ISO URLs. |
| `panero-trim` (`usr/lib/<arch>/libexec/panero/`) | Panero Player's Trim: one request per run (`key-frames`, `cut`, `inspect`), answers as lines on standard output (`app/Player/panerotrimhelper.cpp`). The cut runs here so a damaged video cannot take Panero down; it ends with Panero (PR_SET_PDEATHSIG) and flushes the clip before it answers. Found next to the program (a build), at `../<libexec>/panero/` from it (an installation, a staged one too) or at the configured libexec folder. |
| bundled `rclone` (`usr/lib/<arch>/libexec/panero/rclone`) | one `rclone mount` per connected cloud drive, controlled through its remote-control API (`app/Cloud/panerorcclient.*`). |
| `panero-portal` (`usr/lib/<arch>/libexec/panero/`, Linux) | other programs' Open and Save dialogs (FM-8): the desktop portal's backend `org.freedesktop.impl.portal.desktop.panero` (FileChooser), started by D-Bus when the user's portals.conf names it (Settings › Desktop Integration). Qt Core and D-Bus only. Each request starts `panero --portal-chooser` (Panero's chooser in its own window; the request as JSON on its input, the answer on its output); on any fault (no program, no window within 5 s, a crash) the request goes to the backends the dialogs had before (GNOME's, GTK's) and their answer is passed on. The chooser ends when panero-portal is gone. |

Settings live in `~/.config/panerorc` (KConfig) and
`~/.local/share/panero/`. On the first start Panero offers to copy a
Krusader configuration; Krusader's files are never changed.

## 3. Source map

### Krusader modules (upstream code; change minimally, mark `// Panero:`)

| Directory | Contents |
|---|---|
| `app/` (top level) | `main.cpp`, the main window `Krusader`, `KrusaderView`, actions (`krslots`, `kractions`), globals (`krglobal.h`: `krConfig`, `krJobMan`, `ACTIVE_PANEL`, …); Panero's file actions that need several modules: `panerosendmail` (Send by E-mail, FM-10: Panero starts the mail program itself from its desktop entry, watches it a few seconds and offers another installed one when it fails, D-067; the command lines per program are `panerosendmailcommand`, unit-tested), `panerosharelink` (Copy Share Link, FM-9), `paneroduplicatesview` (Duplicates, FM-3: the list over the other panel and its controller; one tool covers a panel at a time through `KrusaderView::takeOverlay`, so Quick View and Duplicates replace each other), `panerospaceview` (What Takes Space, FM-6: the list with bars and Krusader's radial map as the second view, over the other panel through `takeOverlay`; counts in a worker with `PaneroSpace`), `panerotoollist` (`PaneroToolList`: which keys and file actions belong to the list of Duplicates or What Takes Space while it has the keyboard, so F8 or Del never reach the files of the panel behind it; a new list over a panel uses it too) |
| `app/Panel/` | `ListPanel` (one side), `ListPanelFunc` (operations on a panel), `PanelManager` (tabs), path bar, panel popups |
| `app/Panel/PanelView/` | `KrView` and its detailed, brief and thumbnail views, item model, sorting, mouse handling and selection modes |
| `app/FileSystem/` | `FileSystem` (default and virtual; `FileSystem::Hold` puts off reading the folder again while a menu or a name being typed points at its files: take one in every new place that keeps a `FileItem` over an event loop), `FileItem`, `DirListerInterface`, Trash handler, size calculator |
| `app/JobMan/` | `JobMan` (queued KIO jobs, progress) |
| `app/Dialogs/`, `app/Konfigurator/` | upstream dialogs and the classic settings pages |
| `app/GUI/` | toolbar, function-key bar, terminal emulator, media button |
| `app/Archive/`, `app/Search/`, `app/Synchronizer/`, `app/DiskUsage/`, `app/Locate/`, `app/MountMan/`, `app/BookMan/`, `app/UserAction/`, `app/ActionMan/`, `app/Splitter/`, `app/Filter/` | archives, search, synchroniser, disk usage, locate, mounts, bookmarks, user actions, shortcut manager, file splitter, filters |
| `plugins/krarc`, `plugins/iso` | KIO workers |
| `doc/` | upstream DocBook handbook (still describes Krusader; Panero's user documentation is `USER-GUIDE.md`) |

Upstream files at the repository root (`AUTHORS`, `CREDITS`, `.krazy`,
`logo.png`) stay unchanged for provenance and upstream merges; Krusader's own
project documents (`README`, `NEWS`, `ChangeLog`, `INSTALL`, …) are in
`doc/krusader/`, with a line that says what they are.

### Panero units

| Where | Units | Purpose |
|---|---|---|
| `app/` | `panerotoolbar`, `paneronavigation`, `paneroonepanel`, `paneroviewmodeaction`, `paneroimport`, `paneropackageinstaller`, `panerowording.h`, `paneroimageviewerservice`, `paneroinstance` (one Panero, D-070 Q1, D-075: only a main window has the bus name `…panero.Window`; other starts hand over what they were started with, and a start with nothing to show opens a second window), `panerodocumentportal` (files for sandboxed programs through the desktop's document portal, at most 16 in one message), `panerodefaultfilemanager` and `panerodefaultprograms` (Linux: `mimeapps.list` entries for folders, D-048, and for the tools' file types, F2, with the previous handlers remembered) | toolbar, navigation, one-panel mode, view modes, Krusader settings import, optional package installs, Linux/Windows wording, the viewer's D-Bus service, Panero as the default file manager and programs; `panerofileopener` (View and Edit for one file from everywhere: the tool of its type, a program the user set, else Panero Text, D-069) and `paneroprogramplaces` (the sidebar's places for the file chooser) |
| `app/Panel/` | `paneroappearance`, `panerotheme`, `paneroiconthemes`, `panerodrivebar`, `paneropaths`, `paneroportaldrag`, `panerosortmenu`, `panerowinshell*` | look (palette, fonts, icon themes, light/dark), drive buttons, path rules, drag and drop through the desktop portal, sort menu, Windows shell menu |
| `app/Panel/` (Find, FM-2) | `krsearchbar` (Krusader's bar, grown: the Find state with the Subfolders and Inside Documents switches, the Type, Date and Size chips, the status and Stop), `panerofindsession` (one per bar: `PaneroSearch` in a worker, the hits in the panel's own virtual folder `virt:/Search Results` through `VirtualFileSystem::setFiles`, at most 5,000, the Activity row), `panerocloudscope` (the cloud and network folders that searches, Duplicates and What Takes Space never read, D-018) | Ctrl+F searches the panel's folder and its subfolders; the results are a virtual folder the panel opens (the bar asks `ListPanel` to open and refresh it, and stays while it is shown); a name in a virtual folder is the real file's full path, so `KrView::shownName()` gives the name and `KrView::placeText()` the Folder column (`KrViewProperties::Folder`, shown by `KrInterDetailedView::updatePlacesColumn()` only while a list has such names) |
| `app/Panel/PanelView/` | `commandergesture`, `paneroholdindicator` | commander input model: right-button marking, hold-for-menu |
| `app/FileSystem/` | `paneroslowpaths`, `panerogiolisting`, `panerocloudfiles`, `panerospecialfolders`, `paneroduplicates` | which paths are slow (cloud, network, phones) and must not be touched in the GUI thread; a gvfs folder (a phone over MTP) listed by `gio list` in one request on a worker, as Files lists it (D-065); Windows cloud placeholders; special folders; finding duplicate files without a window (size, then a SHA-256 of the first 64 KB, then of the whole file; a skipped folder is never listed), unit-tested; `panerofilefacts`: the metadata columns' facts (FM-5) with KFileMetaData when it is found (optional: without it the columns are not offered), cached by path, size and time, unit-tested |
| `app/Portal/` (Linux) | `paneroportalrequest`, `paneroportalconfig` (library `PaneroPortalCore`, Qt Core and D-Bus), `paneroportalchooser` (library `PaneroPortalChooser`, in `panero`), `paneroportalservice` and `paneroportalmain` (`panero-portal`), `panero.portal` (no UseIn) and the D-Bus service file | other programs' Open and Save dialogs (FM-8, D-057 FM8): the portal's requests as the chooser's JSON and its answers as the portal's results (filters with MIME types as patterns, the choices answered with their initial values), unit-tested; the switch writes the user's `<desktop>-portals.conf` (a copy of the configuration in use with `org.freedesktop.impl.portal.FileChooser=panero;` alone: xdg-desktop-portal 1.18 ignores a line's order) and puts it back when off. The chooser is the ToolKit's `PaneroFileChooser` (its Save kind, filters and the other program's extra choices come from here), alone in its window: Cancel and the main button at the bottom. `panerowaylandparent` ties it to the other program's window on Wayland (xdg-foreign through KWayland, optional: without `libkf5wayland-dev` it is a window of its own); for a program under XWayland the chooser starts under XWayland |
| `app/Search/` | `panerosearch` (library `PaneroSearch`, Qt Core only), `panerodesktopindex` (library `PaneroDesktopIndex`, Qt D-Bus) | the search of Find without a window (FM-2), unit-tested: words or a pattern in the name, the chips, the words inside documents (text files read here, PDF and office documents through `PaneroFileFacts::documentText`, or the desktop's index for the folders it covers, `Query::indexedFolders`); GNOME's LocalSearch (Tracker 3) asked over its D-Bus endpoint in a worker (the cursor read from a pipe, 8 s at most); Krusader's search window (`krsearchdialog`, Tools › Advanced Search…) is unchanged |
| `app/DiskUsage/` | `panerospace` (library `PaneroSpace`), `PaneroFileTree` (Krusader's `fileTree.cpp` as its own library) | counting what takes space (FM-6) without a window: a folder's files and subfolders as Krusader's `File`/`Directory` tree (the radial map draws it), file sizes, hard links once, symbolic links never followed; folders the caller names (cloud), other drives and `/proc`, `/sys`, `/dev`, `/run` are left empty with their reason; a folder counted later takes its place (`replace`), a trashed one leaves (`remove`); unit-tested. Krusader's Disk Usage window (`diskusagegui`) and its list, line and tree views are removed (D-069); the radial map stays (`panerospaceview`) |
| `app/Cloud/` | `panerocloud` (drives and server connections), `panerorclone` and `panerorcclient` (rclone process and API), `panerosecretstore` (the Secret Service keyring), `panerooffline` (offline files; `panerobisync`: rclone bisync's arguments and answers, `paneroofflineproblem`: the questions it leaves open), `panerouploads` (Quit, Disconnect and Sign Out while files are uploaded), `panerocloudwait` (a wait with Cancel), `panerocloudtransfers`, `panerocloudservice` (the running Panero's D-Bus object for the chooser of other programs: `/Cloud` at the bus name `io.github.norbcraft.panero.Cloud`, which starts Panero minimised: connect a drive by its id; the chooser never mounts a drive itself), dialogs | cloud drives (D-014, D-016 to D-018; audit: `dev/CLOUD-SECURITY-AUDIT.md`) |
| `app/JobMan/` | `panerojobwindow`, `paneroactivity`, `paneroactivitywindow`, `panerocloudbutton`, `paneroundo`, `panerorecyclebin`, `paneroaskuser` | copy windows, the Activity (`PaneroActivity`: the model of file jobs, cloud drives' states and transfers, history; `PaneroActivityView`: the flyouts and the window), the toolbar's Activity button (file operations) and Cloud button (`PaneroCloudAction`, the cloud drives; its flyout is `PaneroActivityView` with `Scope::Cloud`), Undo (D-022, D-033, D-064); `PaneroAskUser` answers KIO's "already there" and "cannot read/write" questions for every job with Panero's pop-ups (installed in `main.cpp` as the default job UI delegate factory; jobs take `KIO::createDefaultJobUiDelegate()`, never a plain `KIO::JobUiDelegate`), `askExists()` for code that asks by itself (Split, Combine) (D-059) |
| `app/Dialogs/` | `panerosettings`, `paneroquicksettings`, `panerofirststart`, `paneromultirename*` | one Settings window, Quick Settings, the first-start assistant (six steps, D-057 FS1; Help › Welcome Assistant… again), Multi-Rename |
| `app/Dialogs/` (pop-ups) | `paneropopup`, `paneromessage`, `paneropopupparts`, `panerowindowstyle` (library `PaneroPopups`, linked everywhere; `PaneroWindowStyle` gives every other dialog window the pop-ups' design when it is first shown, D-065); `panerocopypopup` (Copy/Move, and the folder question of Extract and Combine), `panerocompresspopup`, `paneroconnectpopup`, `paneropropertiespopup`, `checksumdlg` (Checksums) | Panero's questions and messages (D-047, D-059 FM-11): every question is a `PaneroPopup` (heading, text, buttons with roles; Enter, Esc and closing answered the same way everywhere); the parts are fields, chips, segments, form rows, More options and `PaneroFieldPopup` for one-field questions. Split, Folder Sizes and Mark by Pattern build theirs in `krslots.cpp`, `panelfunc.cpp` and `krview.cpp`. Traces with `PANERO_UI_TRACE=1` (`ui: popup tone=… heading=… buttons=[…*]`) |
| `app/GUI/` | `panerodialogplacement`, `paneroresizeband`, `panerodriveactions`, `panerodrivefilter` | dialog placement, the window edge band on GNOME Wayland (D-053 T1), drive menus |
| `app/Help/` | `panerohelp`, `panerowhatsnew*`, `paneroshortcutsdialog`, `paneroreportproblem`, `panerosettings{archive,transfer}` | help, What's New, shortcuts, problem report, settings export and import |
| `app/QuickView/` | `QuickViewData` (decoding, no widgets) and `QuickView` (widgets); PDF pages come from Panero PDF's engine through the tool service (`PaneroPageRenderer`), audio and video from Panero Player's (`PaneroMediaProvider`, with the kit's media bar), so neither links Poppler, libmpv or Qt Multimedia | Quick View pane (D-022, D-028); the model for a self-contained module |
| `app/ToolKit/` | `ToolKitData` (no widgets): `PaneroFileSession` (the files, the current one, marks, removals), `PaneroSafeWriter` (stage next to the original, flush, check it is unchanged, rename over it in one step), `PaneroAccess` (what the user may change; Qt does not know it on Windows), `PaneroTrashCopy` (the original copied to the Trash before a tool replaces it, that copy found again in `trash:/` by its original path, and Undo's restore: the present version to the Trash, the copy back in one rename; KIO) and `PaneroTypeActions` (the actions of a file type, FM-1: the file menu's section, Quick View's footer). `ToolKitMarkup` (Qt GUI, no widgets): `PaneroMarkupItem` and `PaneroMarkupOps` (PH-5: arrows, shapes, text, highlighter, blurred and pixelated areas in units of a frame; hit tests, painting at any size, JSON; unit-tested). `ToolKit`: `PaneroToolHeader` (the header bar: groups Navigate, Act, View, Change, Output, Details; the user's arrangement in the tool's own settings group), `PaneroModeBar` (a mode's header: buttons, title, `PaneroSegmented`, the accent button), `PaneroStrip` with a `PaneroStripProvider` (thumbnails of photos, pages or videos; marks and the choosing badges), `PaneroFullScreen` (floating controls that hide after 2 s), `PaneroNotice`, `PaneroFloatingPanel`, `PaneroFlatButton`, `PaneroHeaderButton`, `PaneroChip`, `PaneroStatusLine` (name, muted facts, toggles), `PaneroZoomGroup` (− · level ⌄ · +), `PaneroToolIcons` (Panero Line icons, light or dark when painted), `PaneroFileChooser` (Panero's file chooser, TOOLS-SPEC §1.5: a mode over the tool window's content with the sidebar's places, a filtered list and the panels' path bar; never the system's dialog; its parts: `PaneroChooserPlaces` (Pinned, Recent, Cloud, Devices, Folders), `PaneroFolderTree` with `PaneroFolderModel` (also the main sidebar's tree), `PaneroFolderList` (one folder read on a worker, the panels' columns), `PaneroFolderTiles` (the same files as thumbnails, made by the desktop's thumbnail programs), `PaneroChooserPreview` (Quick View beside them; the program offers it, `QuickView/paneroquickviewpane`, because Quick View is built on the kit) and `PaneroPlacesSource` (behind which the program lists and connects drives; a plugin reaches it through the application object)), `PaneroSavePopup` (the kit's Save popup on `PaneroFieldPopup`: name, Save in with Other Folder… through the file chooser, numbers for several files, the replace question; slow drives keep their files), the media bar (`PaneroMediaBar`: Quick View, Photos and the Player), thin scroll bars and flat text buttons, the panel notice (`PaneroPanelNotice`), section titles and number fields of side panels, the tool tiles and colour swatches of a drawing panel (`PaneroToolTile`, `PaneroSwatch`: Markup in Photos, notes in PDF), `PaneroPinnedFolders` (the sidebar's pinned folders, read by the sidebar and by the file chooser's places, D-067 Q8), `PaneroMarkdown` (in `ToolKitData`: which local file a Markdown link or picture means) and `PaneroMarkdownView` (formatted Markdown: links after a click, only local pictures; Quick View and Panero Text's preview), `PaneroTabbedWindow` (a tool window with its documents as tabs, D-066: the tool registers a kind with how it makes and shows a window; tabs dragged off the row become windows, dropped on another window of the kind become tabs there; closing several asks; Panero PDF's documents are `PaneroPdfWindow`s embedded as tabs). Static and position-independent: linked into the program and into each tool plugin | the tool kit every tool builds on (D-055, `dev/TOOLS-SPEC.md` §1.2) |
| `app/PdfTool/` | Panero PDF, the `panero_pdf` tool plugin (Phase 26; built with Poppler-Qt5). `PdfToolData`: `PaneroPdfDocument` (the only file with Poppler, built as gnu++17 because Poppler's form header needs it: open with a password, page sizes, outline, render, words, links, search, form fields; writing field values and notes as standard annotations into a copy; one lock per document, so workers take turns), `PaneroPdfFill` (Fill & Sign's file work: signatures laid over the pages with qpdf `--overlay` from a QPdfWriter page per signed page at its displayed size, the written copy checked; a signature from a photo; the signature store, readable by the user only) and `PaneroPdfPrintJob` (page ranges and lp's arguments), `PaneroPdfPageEdit` (the Pages mode's list of pages, its Undo/Redo and qpdf's arguments) `PaneroPdfPhotoPage` (a photo as a one-page PDF, for Insert…) and `PaneroPdfPreview` (Quick View's PDF pages, handed to the program as the plugin's `PaneroPageRenderer`), all unit-tested. The plugin: `PaneroPdfView` (continuous pages, zoom, the view turned, links, selection, hits; rendering on workers, the visible pages first; a mode's `PaneroPdfViewLayer` paints above the viewport's children and gets the mouse first), `PaneroPdfPageColumn` and `PaneroPdfPageModel` (page pictures), `PaneroPdfWindow` (header, page column with the outline, search on a worker, presentation, remembered pages, start page), `PaneroPdfPrintMode` (Print mode; `PaneroPdfSend` hands the PDF to CUPS' lp, a protected one as a copy opened by qpdf; printers read on a worker each time Print opens), `PaneroPdfAppearance` (how a note looks, written into the PDF), `PaneroPdfSigned` (the question before a digitally signed PDF is changed), `PaneroPdfPagesMode` (Pages mode: a grid that is a wrapping list so dragging moves pages through the model; Save runs qpdf in a separate process, checks the result with Poppler, copies the original to the Trash and finds that copy again (`PaneroTrashCopy`) and replaces the file with `PaneroSafeWriter`; the Undo step goes to Panero's Undo through the host; Shift selects runs of pages in reading order; Insert…, Extract… and Split…), `PaneroPdfFillMode` (Fill & Sign, DOC-5/6/7: field editors over the pages, signatures and notes in the view's layer, its own Undo/Redo; Save as in Pages: a checked copy, the original to the Trash, Panero's Undo), `PaneroPdfNewFiles` (new PDFs from qpdf for Extract, Split and Combine: written under a hidden name next to the target, opened and counted on a worker, a file of the same name to the Trash first, then put in place; Activity and one Undo step that moves them to the Trash), `PaneroPdfCombine` (Combine into One PDF…: the PDFs checked on a worker, the Save popup in Panero's window, no PDF window of its own) | reading, printing and changing the pages of PDFs (TOOLS-SPEC §2.1), filling in forms, signing and notes (§2.2); F3, "Open in PDF", "Print…" and "Combine into One PDF…" from the file manager and Quick View |
| `app/ImageViewer/` | Panero Photos. `ImageViewerData`: decoder, metadata (Exiv2), APNG, edit recipe, saver (through `PaneroSafeWriter`), rotation (TurboJPEG, static), shared thumbnail cache, edit session, render engine. `ImageViewer`: canvas, the Photos window on the kit (videos play in it through `PaneroMediaProvider` when Panero Player is installed, PH-1), the photo strip provider, info pane, editor panel, the slideshow (`PaneroSlideshow`: order, and a timer that starts when the photo is on the screen), star ratings (`PaneroImageRating`), Paste Edit to Marked Photos (the window offers it and emits `pasteEditRequested`; the program's `PaneroPhotoEditPaste` asks once and does the work, so it survives the window: copies or originals replaced through the Trash, Activity, one Undo), Similar Photos (`PaneroImageSimilar` in `ImageViewerData`: difference hash, sharpness, groups, unit-tested; `PaneroSimilarMode`: the mode's bar and panel, the photos read with `QtConcurrent::mapped`; the window marks and emits `trashManyRequested`, the program's controller trashes them in one job), Markup (the recipe's `markup`, painted last by `PaneroImageOps::applyMarkup` in previews, saves and prints and kept in the RAW sidecar; Edit's fourth tool: the panel's Markup page and `PaneroMarkupLayer`, a transparent layer over the canvas that draws and edits the items live while the preview under it is rendered without them). `harness/`: fixtures, test harness, benchmark | Panero Photos, the photo viewer and editor (D-023, D-034; redesign: `dev/REVIEW-2026-12.md`) |
| `app/Print/` | `PrintData`: sizes and papers, the layout (packing, problems, resolution, each photo's print crop as a `PaneroEditRecipe`), output (photo loading with saved edits, PDF, JPEG photos and sheets, printer; on Windows `PaneroWinPrinter`: GDI and the printer's own settings). `Print`: the sheets view. The modes Print and Photo Sheet (headers, panel, crop step with `PaneroImageCanvas` and `PaneroCropTools`, printers, output, the question on closing unsaved work) are `ImageViewer/paneroprintmode.*`; the Save popup (name, folder, replacing) is `ImageViewer/paneroprintsavedialog.*` | Print…, Photo Sheet… and Create PDF… (DOC-4: Print with "Save as PDF" and a Quality choice, the PDF written at 300 or 150 ppi) in the image viewer (D-051…D-054, `dev/PRINT-PLAN.md` §9, §10) |
| `app/Player/` | Panero Player, the `panero_player` tool plugin (Phase 27; built with libmpv and FFmpeg's libraries). `PlayerData`: `PaneroMediaProbe` (FFmpeg: length, size, a frame, a cover, tags; files only), `PaneroMediaPlaylist` (the folder's videos or music in name order), `PaneroResumeStore` (where long files were left), all unit-tested. The plugin: `PaneroMpv` (libmpv with Panero's options: no config files, scripts or network; events drained on the GUI thread), `PaneroMediaSurface` (libmpv's render API in a QOpenGLWidget on X11; on Wayland with OpenGL off-screen on a worker and read back into a plain window, because Qt 5's OpenGL widgets turn black in full screen there (D-064); in memory on a worker when OpenGL is software or in the program's windows), `PaneroPlayerWindow` (header, floating controls with the kit's media bar, strip, audio page, subtitles, menus, keys, Save Frame), `PaneroTrimMode` and `PaneroTrimTimeline` (Trim, MED-3: the mode's bar, the timeline with frames and handles, snapping, Save Clip… through the helper), `PaneroPlayerEmbed`/`PaneroPlayerProvider` (the `PaneroMediaView` and `PaneroMediaProvider` the program uses). `TrimCut` (`PaneroTrimCut`: key frames around a time, the cut as a libavformat stream copy, reading a clip back; unit-tested) and the helper program `panero-trim` built on it | playing video and audio (TOOLS-SPEC §3.1); F3 and "Open in Player"; Quick View's and Photos' videos through `PaneroMediaProvider` |
| `app/TextTool/` | Panero Text, the `panero_text` tool plugin (Phase 31; built with KTextEditor, `libkf5texteditor-dev`; the program links no KTextEditor). `PaneroTextTool` (the plugin: one `PaneroTabbedWindow` kind "text", a file already open shows its tab, a line to go to) and `PaneroTextDocument` (one file in a tab: Kate's editor component with the kit's header, Panero's status line with encoding, line endings and type menus, the Markdown preview beside the text (`PaneroMarkdownView`), the start page, the read-only bar with Edit as Administrator…; the file is looked at first (on a worker on slow paths: present, a folder, readable, binary), then opened by KTextEditor; saving is Panero's own (`PaneroTextWriter`, D-072: KTextEditor empties the file before it writes; the administrator's files go through its polkit helper), the first save per session puts the version from before into the Trash and gives Panero's Undo a step (`PaneroTrashCopy`); KTextEditor's settings in `panerorc` (its "KTextEditor …" groups, copied once from Kate's), the recovery files in `~/.local/share/panero/text-recovery`, Panero's View choices and the recent files in `[Text]`, the places in `[Text Places]`) | editing text, code, configuration and Markdown (TOOLS-SPEC §8.1); F3 and F4 on every file no other tool shows (D-069), "Open in Text" in the file menu and Quick View. `PaneroBytesView` (any other file as bytes, a text over 50 MB as lines; only the part on screen is read) and `PaneroTextRemote` (a file on a server or a phone: a working copy in Panero's data folder, sent back with KIO after each save) |
| `app/Tools/` | `PaneroTools` (the tool service, D-Bus `/Tools`), `PaneroToolPlugin` (the plugin interface), `PaneroToolHost` (what the program offers a plugin: Panero's one Undo and the Activity list, implemented by `app/paneroprogramtoolhost.cpp`; a plugin has its own copy of every static library, so it cannot reach `PaneroUndo` directly), `PaneroToolIdentity` (a window's desktop file name and WM_CLASS per tool), `PaneroWindowFront` (a window that is open already comes to the front, on Wayland with an activation token: use it, not `activateWindow()`), `PaneroPageRenderer` (what a plugin offers Quick View: a document's pages, rendered on workers; `PaneroTools::pageRenderer()` loads the plugin), `PaneroMediaView` and `PaneroMediaProvider` (what Panero Player offers the program: a small player view and a thread-safe probe for lengths, frames and covers; no QObject crosses the boundary, the view reports through a callback; `PaneroTools::mediaProvider()` loads the plugin), `testtool/` (`panero_test`, a development plugin, installed only with `-DPANERO_INSTALL_TEST_TOOL=ON`) | tools as plugins (D-055); a plugin is `tools/panero_<tool>.so` below Panero's plugin folder and is loaded the first time it is opened |
| `app/compat/paneroqtcompat.h` | `PaneroQt::position()`, `globalPosition()`, `EnterEvent`, `decode()` | the few calls that differ between Qt 5 and Qt 6, so Panero's files build on both |
| `app/icons/` | the Panero app icons and the "Panero Line" toolbar icons | rendered by `dev/scripts/render-icons.sh` |
| `app/windows/` | `paneropipe` (one Panero: a named pipe instead of D-Bus), `paneroadminfiles` (steps only an administrator may do, through Windows' own file operation; `PaneroAdminJob` in `app/JobMan` runs it), `launcher.cpp` (`panero-photos.exe` …), `phone/` (`mtp:/`: `PaneroPhoneTree` = paths and cache, portable and tested; `PaneroPhoneWpd` = Windows Portable Devices; `kio_mtp.cpp`), icons, manifest | Windows only (D-077, D-078) |
| `app/compat/`, `dev/windows/` | Windows build support | installer, package, tests on Windows and in Wine: `dev/windows/README.md` |

### Shared helpers: look here before you write your own

Most of them came with the full review (0.12.0~dev.3, D-072). The comment at
the top of each header says how it is used.

| You want to … | Use |
|---|---|
| read or write a file without making the window wait | `PaneroWork::run(context, work, done)` (`app/ToolKit/panerowork.h`) |
| know whether a folder can be slow | `PaneroSlowPaths` (`app/FileSystem/`): `isSlowPath()` for cloud drives and phones (nothing is read in advance), `mayWait()` also for folders the computer mounted from a server (read on a worker, previews as usual), `serverAnswers()` |
| put a new file in its place | `PaneroNewFiles` (tool kit): a hidden name beside it, then one step; what it replaces goes to the Trash; `taken()` also sees links that lead nowhere |
| replace a file | `PaneroSafeWriter`, with `look()` before, to see whether another program changed it |
| take a folder that is not there yet as destination | `PaneroNewFolder` (`app/JobMan/`) |
| keep unsaved work over a crash or a log-out | `PaneroUnsaved` (tool kit), which also asks the desktop through `PaneroInhibit`; `PaneroSessionEnd` (`app/`) asks in X11 sessions |
| let Quit wait for your work | an Activity entry that writes files (`PaneroActivityTransfer`, `PaneroActivity::writing()`); a window that finishes its file before it closes uses `PaneroClosing` |
| ask or tell the user something | `PaneroMessage`, `PaneroPopup` (`setItems()` for files, `setFacts()` for lines about one file), `PaneroMainNotice` for a short message over the panels |
| name a place on the screen | `PaneroPaths::display()` and `placeName()` (`app/FileSystem/`): "Trash", never `trash:/`; `fromText()` reads what the user typed; `PaneroPathBar` has the names in the path |
| choose a colour | `PaneroColours` (tool kit): quiet texts, edges, warnings, `inked()` for a symbol on a filled row; both looks are checked by `paneroappearancetest` |
| build a tool's bar | `PaneroBar`, `PaneroBarButton`, `PaneroBarLabel`: they give room in a narrow window; `paneroStepper()` for a number between − and + |
| show a long name | `PaneroElidedLabel` (tool kit) |
| build a window with many fields | `PaneroFit` (`app/Dialogs/`): the fields scroll, the window never opens larger than the screen; `PaneroPopupParts::roomForText()` for a drop-down list |
| open a window maximized | `PaneroMaximized` (tool kit): GNOME on X11 forgets it otherwise |
| give a tool a start page | `PaneroStartPage` and `PaneroRecentFiles` (looks at the files on a worker) |
| print | `PaneroLp` (tool kit); photos through `PaneroPrintJob`, a PDF through `PaneroPdfSend`, which belongs to no window |
| mount, open or eject a drive | `PaneroVolumes` (`app/GUI/`), the only place that does |
| ask for an archive's password | `PaneroArchivePasswords` (`app/Archive/`); the krarc worker asks over the bus (`plugins/krarc/paneroarchivebus.h`) |
| read what a command-line program says | `paneroenglish.h`: its answer in English, file names as they are |
| open a picture whose suffix Qt does not know | `paneroPrepareReader()` (`app/ToolKit/paneroimagefile.h`) |
| walk through a folder with everything below it | leave out `PaneroTrashFolders` (`app/FileSystem/panerotrashfolders.h`) |

`PaneroStyle` (`app/Panel/`) draws every control, whatever the desktop's style
is. In `app/main.cpp` `prepareWindows()`, `mainWindowOpened()` and `runTools()`
are the only ways a window starts.

Tests: unit tests in `autotests/` (one `panero*test.cpp` per unit),
window tests in `dev/scripts/gui-*-test.sh`; `dev/scripts/window-suite.sh`
runs them all, several at a time. Each sources `dev/scripts/lib/test-env.sh`
first, which cuts it off from the computer it runs on;
`dev/scripts/suite-self-test.sh` tests the suite itself. A slow or stuck
folder and a computer without free file watchers are made with the small
libraries in `dev/scripts/lib/shims/`: `slowdir`, `slowstat` (each look at a
path below `/panero-slow/` waits; it can write down which thread waited, so a
test can say "the window's thread never did"), `deadserver`, `fulldisk`,
`noinotify`, `fakeinotify`. Stand-ins for services: `lib/fake-cups.py` (`lp` and
`lpstat`), `lib/fake-udisks2.py`, `autotests/faketerminalpart.cpp` (Konsole's
part). `dev/scripts/sanitizer-suite.sh` runs the unit tests and some window tests
with the address and undefined-behaviour sanitizers. `text-check.py` and
`icon-check.py` read the program's texts and symbols (`dev/STYLE.md`).

## 4. Rules every module follows

- **The GUI thread never blocks on I/O for slow paths (D-018).**
  `PaneroSlowPaths::isSlowPath()` and `mayWait()` decide; listings, previews, thumbnails,
  metadata and transfers on such paths run in workers or KIO jobs.
  Results return through `QFutureWatcher` or signals, tagged with a
  generation counter so a late result for an old request is dropped.
- **Cloud files are never read automatically.** A cloud file is
  downloaded only when the user opens it or asks for it.
- **File operations go through KIO jobs** (`JobMan`), so they show
  progress, can be cancelled and are recorded for Undo. Deletion goes to
  the Trash unless the user explicitly chooses otherwise.
- **Writes are atomic and verified.** A temporary file in the target
  folder is written, flushed and checked, then renamed over the target;
  nothing reports success before that.
- **One settings store:** `KSharedConfig` (`panerorc`), read and written
  on the GUI thread; Panero groups are prefixed `Panero`.
- **Appearance comes from `PaneroAppearance`** (palette, fonts, icon
  theme, light/dark). Widgets use palette roles rather than fixed
  colours, so light, dark and the desktop's theme all work.

- **Names are shown as they are.** A pop-up, a note or a problem line takes
  plain text, so a file called `<u>x` is named `<u>x`. A message with tags
  of our own starts with one (`<p>…`), and the names in it go through
  `toHtmlEscaped()`. Names in a shell command go through
  `KrServices::quote()` or `shellWord()`, never between quotes of your own.
- **Nothing of a list's entry is used after a question.** A pop-up runs the
  event loop, and the folder may be read again meanwhile: take the names and
  addresses you need before you ask (`FileSystem::Hold` keeps a menu's files).
- **A message has the window that asks it as its parent** (never
  `nullptr` or the main window from a dialog), or it opens behind it.

## 5. Main data flows

**Panel listing.** `ListPanel` asks its `FileSystem` for a URL;
`DefaultFileSystem` lists through KIO (local or remote) and fills
`FileItem`s. `KrView` shows them through `ListModel`. Thumbnails come
from KIO's preview jobs. On slow paths no synchronous stat or read happens
in the GUI thread.

**File operations.** `ListPanelFunc` builds KIO jobs (copy, move,
trash, rename) and hands them to `JobMan`. `PaneroJobWindow` shows a copy
window and `PaneroUndo` records the job for Undo. The Activity list
combines file jobs with cloud transfers.

**Cloud drives.** `PaneroCloud` keeps the list of drives. Each connected
drive is an `rclone mount` of Panero's own encrypted rclone configuration,
whose key is in the desktop keyring (`PaneroSecretStore`). The mount
appears as a sidebar place. `PaneroRcClient` talks to the running
rclone for transfers, cache state and offline files. The user's own rclone
configuration is never read or changed.

**Image viewer.** A panel (Enter, double-click) or Open With calls
`PaneroImageViewerService`, which opens `PaneroImageViewer` with the
folder's photo list and the panel's marks. `PaneroImageDecoder` decodes
the current photo and prefetches neighbours in a worker pool;
`PaneroImageMetadata` reads EXIF/XMP and Date Taken through Exiv2. The
canvas shows the frame; the strip and the info pane follow the current
photo. Edits are a non-destructive `PaneroEditRecipe` that is always
applied to the original; `PaneroImageSave` writes the result safely.
Every in-place write (Replace original, direct rotation) ends in
`PaneroImageSave::commit()`: fsync, unchanged check, permissions and
extended attributes, one rename, folder fsync. `PaneroImageRotate` turns
JPEGs losslessly with TurboJPEG (linked statically, D-037) or changes the
Orientation tag; each saved turn is an entry of `PaneroUndo`. The strip
reads and writes the freedesktop thumbnail cache (`PaneroThumbnailCache`).
Marks and deletions are reported back to the panel. The redesign in
`dev/REVIEW-2026-12.md` section 7 splits this into a controller, a
session, an edit session and a render engine.

## 6. Where to add things

| You want to … | Put it … |
|---|---|
| change behaviour of panels or views | the Krusader class, with a minimal `// Panero:` change, or a Panero helper next to it |
| add a self-contained feature | a new `app/<Feature>/` with a data library (no widgets, unit-testable offscreen) and a widget library, like `app/QuickView/` |
| build a tool or a tool's part | the tool's window and modes from `app/ToolKit/` (header, mode bar, strip, full screen, notices, safe writer); a part two tools need goes into the kit |
| add a setting | the Settings window (`app/Dialogs/panerosettings.*`); store it in `panerorc` under a `Panero …` group |
| add an action or shortcut | the action collection (`kractions`/`krslots`, or the module's own collection) so it appears in the shortcut editor |
| add user-visible text | `i18n()`; platform words through `PANERO_TEXT` |
| touch a slow path | a worker or KIO job; never a synchronous call in the GUI thread |
| add a dependency | ask the owner first; then `debian/control`, `dev/build-deps.txt`, `debian/copyright`, `LICENSING.md` |

## 7. Approved direction, partly built (D-055, D-056)

This describes where the architecture is going. Built so far (Phase
25A): the tool service with `--tool` and `/Tools`, plugins loaded on
first use, the window identity per tool and the port-ready flags (rule 2
below, through `panero_port_ready()` in the top `CMakeLists.txt`; files
that still need a Qt 5-only API are listed there with the phase that
removes it). Phase 25B: the tool kit (`app/ToolKit/`, section 3), with
Photos on it. Sections 1–6 describe the
code as it is. Details and reasons are in `dev/DIRECTION-2026-12.md`
section 9.

- **One process, a family of tools.** Panero Photos (today's
  `ImageViewer`), Panero PDF, Panero Player and later Panero Text run
  inside the `panero` process. Each has its own window identity
  (Wayland app ID / WM_CLASS, `.desktop` file and icon), as the viewer
  has today through `setDesktopFileName` around `show()`. A tool also
  opens on its own: `panero --tool photos|pdf|player|text`, with
  `--image-viewer` kept as an alias. A running instance takes over
  through D-Bus: `/Tools` `open(tool, urls, position, activationToken)`,
  next to `/ImageViewer`.
- **Tool kit first** (`app/ToolKit/`). It holds the parts every tool
  shares:
  - `PaneroToolWindow`: the header bar, full screen, notices and the
    closing question;
  - `PaneroFileSession`: the files, the current file, the marks and the
    strip model;
  - the strip, the Save popup and the safe writer;
  - Undo and Activity hooks, and the window identity.

  It is extracted from the image viewer and polished. Photos moves onto it
  before PDF is built.
- **Plugins loaded on first use.** The PDF and Player tools, and the
  heavy engines (Poppler, libmpv), are Qt plugins such as
  `panero_pdf.so` and `panero_player.so`. They load the first time they
  are needed, so the main binary no longer links Poppler or Qt
  Multimedia, and start time and idle memory do not grow.
- **Engines:**
  - **Poppler** shows PDFs and fills forms.
  - **The qpdf program**, run as a separate process like rclone, makes the
    page changes (rotate, delete, reorder, extract, combine, split); this
    also isolates crashes.
  - **libmpv** (render API) plays video and audio, in Quick View, in
    Photos and in Player; only `panero_player.so` links it (and FFmpeg's
    libraries, for lengths, frames and covers).
  - **KTextEditor** stays the text engine.
- **Crash safety for running operations** (D-055 A1): a crash in a tool
  or engine must not lose or damage a copy, move or packing in progress.
  Round 2 specifies how: an operations journal, partial files removed or
  offered for resuming on the next start, and engines isolated where
  practical.
- **Qt 5 until the switch** (D-056). Panero stays on Qt 5.15/KF5 until
  the primary system offers KF6 (expected Zorin OS 19 on Ubuntu 26.04) or
  a trigger fires. Until then:
  1. New work lives in Panero's own modules; a Krusader file changes only
     where it must, and each change is listed in the phase record.
  2. Only APIs Qt 6 still has: `QT_DISABLE_DEPRECATED_BEFORE=0x050F00`,
     KF5 deprecations off where KF6 removed the API. The ~50 Qt 5-only
     spots are replaced in the foundation phase.
  3. Engines independent of the Qt version (libmpv, the qpdf program,
     Poppler).
  4. Upstream Krusader's fixes are cherry-picked and adapted in the
     foundation phase, then at every phase end.
  5. At every phase end, the triggers are checked and recorded in
     `dev/PLAN.md`:
     - the primary system offers KF6 (a beta counts);
     - a target distribution drops KF5;
     - a needed function exists only in Qt 6;
     - a Wayland problem can be solved only with Qt 6.

  The switch merges upstream Krusader into Panero, after formatting
  Panero's Krusader files the way upstream does. It is never a fresh
  start.

