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
| KIO workers `krarc`, `iso` (`plugins/`) | separate processes started by KIO for archive and ISO URLs. |
| bundled `rclone` (`usr/lib/<arch>/libexec/panero/rclone`) | one `rclone mount` per connected cloud drive, controlled through its remote-control API (`app/Cloud/panerorcclient.*`). |

Settings live in `~/.config/panerorc` (KConfig) and
`~/.local/share/panero/`. On the first start Panero offers to copy a
Krusader configuration; Krusader's files are never changed.

## 3. Source map

### Krusader modules (upstream code; change minimally, mark `// Panero:`)

| Directory | Contents |
|---|---|
| `app/` (top level) | `main.cpp`, the main window `Krusader`, `KrusaderView`, actions (`krslots`, `kractions`), globals (`krglobal.h`: `krConfig`, `krJobMan`, `ACTIVE_PANEL`, …) |
| `app/Panel/` | `ListPanel` (one side), `ListPanelFunc` (operations on a panel), `PanelManager` (tabs), path bar, panel popups |
| `app/Panel/PanelView/` | `KrView` and its detailed, brief and thumbnail views, item model, sorting, mouse handling and selection modes |
| `app/FileSystem/` | `FileSystem` (default and virtual), `FileItem`, `DirListerInterface`, Trash handler, size calculator |
| `app/JobMan/` | `JobMan` (queued KIO jobs, progress) |
| `app/Dialogs/`, `app/Konfigurator/` | upstream dialogs and the classic settings pages |
| `app/GUI/` | toolbar, function-key bar, terminal emulator, media button |
| `app/KViewer/` | the F3/F4 viewer and editor (KParts) |
| `app/Archive/`, `app/Search/`, `app/Synchronizer/`, `app/DiskUsage/`, `app/Locate/`, `app/MountMan/`, `app/BookMan/`, `app/UserAction/`, `app/ActionMan/`, `app/Splitter/`, `app/Filter/` | archives, search, synchroniser, disk usage, locate, mounts, bookmarks, user actions, shortcut manager, file splitter, filters |
| `plugins/krarc`, `plugins/iso` | KIO workers |
| `doc/` | upstream DocBook handbook (still describes Krusader; Panero's user documentation is `USER-GUIDE.md`) |

Upstream files at the repository root (`README`, `AUTHORS`, `CREDITS`,
`ChangeLog`, `NEWS`, `INSTALL`, `TODO`, `Mainpage.dox`, `krusader.kdev4`,
`.krazy`, `logo.png`) stay unchanged for provenance and upstream merges.

### Panero units

| Where | Units | Purpose |
|---|---|---|
| `app/` | `panerotoolbar`, `paneronavigation`, `paneroonepanel`, `paneroviewmodeaction`, `paneroimport`, `paneropackageinstaller`, `panerowording.h`, `paneroimageviewerservice` | toolbar, navigation, one-panel mode, view modes, Krusader settings import, optional package installs, Linux/Windows wording, the viewer's D-Bus service |
| `app/Panel/` | `paneroappearance`, `panerotheme`, `paneroiconthemes`, `panerodrivebar`, `paneropaths`, `paneroportaldrag`, `panerosortmenu`, `panerowinshell*` | look (palette, fonts, icon themes, light/dark), drive buttons, path rules, drag and drop through the desktop portal, sort menu, Windows shell menu |
| `app/Panel/PanelView/` | `commandergesture`, `paneroholdindicator` | commander input model: right-button marking, hold-for-menu |
| `app/FileSystem/` | `paneroslowpaths`, `panerocloudfiles`, `panerospecialfolders` | which paths are slow (cloud or network) and must not be touched in the GUI thread; Windows cloud placeholders; special folders |
| `app/Cloud/` | `panerocloud` (drives and server connections), `panerorclone` and `panerorcclient` (rclone process and API), `panerosecretstore` (the Secret Service keyring), `panerooffline` (offline files), `panerocloudtransfers`, dialogs | cloud drives (D-014, D-016 to D-018; audit: `dev/CLOUD-SECURITY-AUDIT.md`) |
| `app/JobMan/` | `panerojobwindow`, `paneroactivityrow`, `paneroundo`, `panerorecyclebin` | copy windows, the combined Activity list, Undo (D-022, D-033) |
| `app/Dialogs/` | `panerosettings`, `paneroquicksettings`, `panerofirststart`, `paneromultirename*`, `panerodestinationdialog` | one Settings window, Quick Settings, first start, Multi-Rename |
| `app/GUI/` | `panerodialogplacement`, `paneroresizeband`, `panerodriveactions`, `panerodrivefilter` | dialog placement, the window edge band on GNOME Wayland (D-053 T1), drive menus |
| `app/Help/` | `panerohelp`, `panerowhatsnew*`, `paneroshortcutsdialog`, `paneroreportproblem`, `panerosettings{archive,transfer}` | help, What's New, shortcuts, problem report, settings export and import |
| `app/QuickView/` | `QuickViewData` (decoding, no widgets) and `QuickView` (widgets) | Quick View pane (D-022, D-028); the model for a self-contained module |
| `app/ImageViewer/` | `ImageViewerData`: decoder, metadata (Exiv2), APNG, edit recipe, saver (safe write sequence), rotation (TurboJPEG, static), shared thumbnail cache, viewer/edit sessions, render engine. `ImageViewer`: canvas, viewer window, header bar, notices and floating panels, thumbnail strip, info pane, editor panel. `harness/`: fixtures, test harness, benchmark | image viewer and editor (D-023, D-034; redesign: `dev/REVIEW-2026-12.md`) |
| `app/Print/` | `PrintData`: sizes and papers, the layout (packing, problems, resolution, each photo's print crop as a `PaneroEditRecipe`), output (photo loading with saved edits, PDF, JPEG photos and sheets, printer). `Print`: the sheets view. The modes Print and Photo Sheet (headers, panel, crop step with `PaneroImageCanvas` and `PaneroCropTools`, printers, output, the question on closing unsaved work) are `ImageViewer/paneroprintmode.*`; the Save popup (name, folder, replacing) is `ImageViewer/paneroprintsavedialog.*` | Print… and Photo Sheet… in the image viewer (D-051…D-054, `dev/PRINT-PLAN.md` §9, §10) |
| `app/icons/` | the Panero app icons and the "Panero Line" toolbar icons | rendered by `dev/scripts/render-icons.sh` |
| `app/windows/`, `app/compat/`, `dev/windows/` | Windows build support | portable ZIP and installer (D-015, D-020) |

Tests: unit tests in `autotests/` (one `panero*test.cpp` per unit),
window tests in `dev/scripts/gui-*-test.sh`.

## 4. Rules every module follows

- **The GUI thread never blocks on I/O for slow paths (D-018).**
  `PaneroSlowPaths::isSlowPath()` decides; listings, previews, thumbnails,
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
| add a setting | the Settings window (`app/Dialogs/panerosettings.*`); store it in `panerorc` under a `Panero …` group |
| add an action or shortcut | the action collection (`kractions`/`krslots`, or the module's own collection) so it appears in the shortcut editor |
| add user-visible text | `i18n()`; platform words through `PANERO_TEXT` |
| touch a slow path | a worker or KIO job; never a synchronous call in the GUI thread |
| add a dependency | ask the owner first; then `debian/control`, `dev/build-deps.txt`, `debian/copyright`, `LICENSING.md` |
