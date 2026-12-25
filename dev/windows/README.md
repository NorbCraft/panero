# Panero on Windows

A native Windows x64 build of Panero that keeps the twin-panel layout and the
Panero look, with Windows drive, folder and file icons. Since preview 11 it is
built from the same code base as the Linux version (D-019): Windows-specific
code sits behind `Q_OS_WIN` / CMake `WIN32`, and every pull request and every
push to `main` or `feature/windows-*` is built and tested on Windows. The
experiment that started it is D-015. What the first public version has is
decided in D-077, how it is done in D-078. The sections from "Preview 11
fixes" on are older; they say how those parts came to be and still hold,
unless a section before them says otherwise.

## Toolchain

- **MSYS2 UCRT64**: GCC (MinGW-w64), CMake, Ninja, Qt 5.15 (KDE patch collection)
  from the live MSYS2 repository.
- **KDE Frameworks 5.116**, the final KF5 release. MSYS2 removed the KF5 (`*-qt5`)
  packages from its database after moving to KF6. The final builds are still
  served by `repo.msys2.org`. `install-kf5.sh` downloads the 34 files listed in
  `kf5-packages.sha256`, checks every SHA-256 and installs them with `pacman -U`.
  The dependency closure and DLL imports were checked against the live
  repository on 2026-11-20 (`kf5-closure.py`). The only unresolved import is
  `kwalletd5.exe` → `libgpgmepp-6.dll`, a daemon Panero does not use.
  `syntax-highlighting-qt5` (Quick View's code colours, preview 13) was added on
  2026-11-24, `ktexteditor-qt5` (Panero Text) and `kfilemetadata-qt5` on 2026-12-25.
  GitHub's cache keeps the files between two builds. Qt Multimedia (Quick View's
  player) is still in the live repository (`qt5-multimedia`).
- If the files ever disappear from the mirror, rebuild them from the MSYS2
  `MINGW-packages` history, or move Panero to Qt 6 / KF6 (MSYS2 ships KF6).
- **Picture formats:** Qt reads JPEG, PNG, WebP, TIFF … HEIC (iPhone), AVIF, JPEG XL, RAW,
  Photoshop and others are KDE's `kimageformats`, built from its source by
  `kimageformats.sh`: MSYS2's old file for Qt 5 asks for older libraries than MSYS2 has.
  Until 2026-12-25 they were missing, and Panero offered itself for files it could not show.

## Build locally (Windows, MSYS2 UCRT64 shell)

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pkgconf,extra-cmake-modules,qt5-base,qt5-svg,qt5-tools,qt5-winextras,qt5-imageformats,qt5-multimedia,qt5-declarative,gettext-tools,zlib,bzip2,xz,dbus,exiv2,libjpeg-turbo,libraw,libheif,libavif,libjxl,openexr,poppler-qt5,poppler-data,qpdf,mpv,ffmpeg} curl
dev/windows/install-kf5.sh
dev/windows/kimageformats.sh build "$MINGW_PREFIX"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DPANERO_QUICKVIEW_PDF=ON -DPANERO_PLAYER=ON -DPANERO_TEXT=ON
ninja -C build && (cd build && QT_QPA_PLATFORM=offscreen ctest --output-on-failure)
dev/windows/package.sh build stage dist      # -> dist/panero-<version>-windows-x64/Panero, for panero.iss
```

## Does it compile? Check it on Linux

```sh
dev/windows/cross-check.sh
dev/windows/cross-check.sh -DPANERO_QUICKVIEW_PDF=ON -DPANERO_PLAYER=ON -DPANERO_TEXT=ON
```

compiles and links Panero, its tools and its tests for Windows in a container
(Docker): Debian's MinGW (UCRT) with MSYS2's libraries, which
`cross-packages.py` downloads once (199 packages, 374 MiB, checked against the
list and `kf5-packages.sha256`). The first time takes a few minutes, later only what
changed is compiled. It needs neither Windows nor a push, so run it before one that
touches much. It does not replace CI: the package, the installer and the window
tests are made on Windows. Two differences to there: Debian's compiler does not have
MSYS2's `setjmp`, so libjpeg-turbo is linked as a DLL; and links stand in for the
header folders `KIO` and `kio`, which are one folder on Windows.

Then `dev/windows/wine-check.sh tests` runs the unit tests of that build in Wine and
`dev/windows/wine-check.sh pictures` starts the main window and each tool with a file
and takes pictures (`build/windows-check/wine/`). Wine is not Windows: Explorer's menu,
cloud folders, printers and the title bar still need a real one.

## Does it work? Try it on Linux

`dev/windows/wine-check.sh tests [name…]` runs the unit tests of that build in Wine, all of
them in about a minute; `pictures` starts the main window and each tool. Run
`dev/scripts/make-fixtures.sh` before, or the tests of PDF and Player are skipped. Wine has
no printer, no phone, no Recycle Bin, no rights of files and no file operation of
Explorer's: those tests are skipped there and run on GitHub's Windows.

## The folder and the installer

`package.sh` builds a self-contained folder: `panero.exe`, the tools' programs
(`panero-photos.exe` …), `kioslave5.exe`/`kiod5.exe` (KIO 5 runs workers out of process),
`qpdf.exe`, Trim's helper, every DLL that they and the plugins import (followed recursively
with `objdump -p`), `plugins/` (Qt's, the tools, the KIO workers with Panero's `krarc` and
`mtp`), `data/` (UI files, Breeze icons as `icontheme.rcc`), `licenses/` and `qt.conf`. It
also writes `filetypes.iss`, the entries for "Open with", from `filetypes.txt`. People get
only the installer (D-077 W13); the folder is for the tests.

## CI

`.github/workflows/windows.yml` (the Linux workflow `ci.yml` is separate):

- Triggers: every pull request, pushes to `main` and `feature/windows-*`, manual runs, and
  `workflow_call` from the release workflow. A push stops the run of the push before.
- `windows-build`: build (with ccache), the folder, the installer (artifacts
  `panero-windows-x64-folder` and `panero-windows-x64-setup`), the test files, then `ctest`.
  The tests come last, so that a failed one still leaves an installer to look at.
- `windows-gui-test`, on three fresh computers at the same time (`window`, `tools`,
  `installer`), without MSYS2 (`C:\msys64` is renamed, `PATH` has only Windows' folders).
  `launch-test.ps1` runs, on disposable files, with a new profile for each:
  - `gui-test.py`: the first start, every loaded module comes from Panero's folder or
    Windows, the title bar, the panels, F-keys, Recycle Bin, Explorer's menu, a real Cloud
    Files folder (`cloud-provider.py`), archives, Quick Settings;
  - `quickview-test.py`, `jobs-gui-test.py`: Quick View; progress, Undo, marks;
  - `tools-gui-test.py`: one Panero, the four tools as "Open with" starts them, F4, Dark
    at once and after the restart, with a dark title bar.

  `installer-test.ps1`: install, start, install again, "Open with", the Start menu,
  Explorer's menu with and without its tick, uninstall. Screenshots, logs and lists:
  the artifacts `panero-windows-test-results-…`.
- Only the test scripts changed? `gh workflow run windows.yml --ref <branch> -f
  folder_from=<number of an earlier run>` tests that run's folder and installer, without the
  build (the folder is kept for three days).
- `release.yml` calls it on a tag; the installer is added to the release beside the `.deb`.

## What is different on Windows

- **One Panero** (`app/windows/paneropipe.*`): a named pipe that only the same user can open
  does what D-Bus does on Linux: a second start gives its folder to the first one and ends;
  "New Window" is a second process, as on Linux.
- **The tools** have a small program each (`app/windows/launcher.cpp`), because Windows names
  a program after its file. The windows have IDs of their own for the taskbar
  (`app/Tools/panerotoolidentity.*`), the same as their entries in the Start menu.
- **Open with:** the installer offers the tools and changes no default (only the user can,
  in Windows' settings; Settings › Windows Integration has the button). "Open in Panero" in
  Explorer's menu is a tick in the installer; on Windows 11 it is under "Show more options".
- **Files of an administrator** (D-078): `PaneroAccess` asks Windows what the user may do;
  `PaneroAdminFiles` lets Windows' file operation do the step, which asks "Do you want to
  allow…". Nothing of Panero's runs with administrator rights.
- **Phones:** `app/windows/phone/`, a KIO worker `mtp:/` over Windows Portable Devices.
  `PaneroPhoneTree` (paths, cache, replacing) knows nothing of Windows and is tested on both.
- **Printing** (`app/Print/panerowinprinter.*`): Panero's page draws through GDI; "Printer
  Settings…" opens the printer's window. With `PANERO_PRINT_TEST_FILE` "Microsoft Print to
  PDF" writes there without asking (tests).
- **Saving:** Windows replaces no file that is open, and `QTemporaryFile::close()` keeps it
  open: `PaneroSafeWriter::release()` first. A file held by a virus scanner for a moment is
  tried again for 1.5 s.
- **A log-off with unsaved work** is held up with a text on Windows' own screen
  (`WM_QUERYENDSESSION`); the work is kept as on Linux.
- **Archives as folders** (`plugins/krarc`): 7-Zip writes and reads its console in the code
  page of DOS and separates folders with `\`; `-sccUTF-8` and `/` make it the same as on
  Linux. Files are opened with `_wopen(…, _O_BINARY)`: Windows' text mode changes line ends
  and stops at a Ctrl+Z. The password question goes over a pipe of the Panero that started
  the worker (`archives-<process id>`), and ends when the worker does.
- **Small screens:** `PaneroToolIdentity::show()` keeps a tool's first window inside the free part of
  the screen; Windows itself does not.
- **Icons:** `data/icontheme.rcc` is Breeze and `data/icontheme-dark.rcc` Breeze Dark, both
  inside the program's folder; the tools' own icons are in `data/icons/hicolor`, which needs an
  `index.theme` there (`app/icons/windows/hicolor/`).
- Text that a helper program writes ends in CR LF unless it switches its output to binary.
- **Thumbnails:** KDE's thumbnail programs do not exist on Windows, so the Thumbnails view
  and the preview menu showed icons only. `PaneroThumbnailJob` draws them with Panero's own
  photo reader, Player and PDF (on Linux with `PANERO_OWN_THUMBNAILS=1`, for
  `dev/scripts/gui-thumbnails-test.sh`).
- **Checksums** (`app/Dialogs/panerohash.*`): calculated by Panero with Windows' own library;
  the files are those `md5sum` and the others write and read.
- **The program's folder:** on Windows Panero stays at the top of the disk
  (`PaneroPaths::leaveStartFolder()`), never in a panel's folder: KIO names the top of a drive
  "C:", which Windows reads as the folder the program is in on that drive. Names from the
  command line begin at `PaneroPaths::startFolder()`. KDE's file watcher sees nothing under
  "C:" either, so the tree and the panels watch the top of a drive with `QFileSystemWatcher`.
- **Shared folders:** `PaneroSlowPaths::serverMount()` answers `//server/share` or the drive
  letter of one ("Z:/"), and with it all that Linux does for servers works: listing, free space
  and the tree in the background, a look every 5 s in place of a watcher, no icons read from
  the files. Its name ("Films (\\nas)") and icon come without asking the server. In Wine
  a folder `dosdevices/unc/nas/Films` is the share `\\nas\Films`.
- **"C:" is not "C:\"** but the folder a program is in on that drive, and `QDir::cleanPath()`
  makes "/C:" of "/C:/": `PaneroPaths::pathOf()` for the path of a panel's address.
- **Commands** (`app/UserAction/panerocommand.*`): the command line and user actions run
  through `cmd.exe`. `KrServices::quote()` writes names as it needs them (`KShell::quoteArg()`,
  where a "%" is the variable `PERCENT_SIGN`), paths have `\`, a shared folder gets a drive
  letter for the time of the command (`pushd`), and Kill ends the programs too, not only
  `cmd.exe`.
- **Taken out, because it cannot work there:** Locate, the terminal in the window, Mount
  Manager, Connect to Server (Open Network Path instead), Disconnect, Import Krusader
  Settings, "Run as different user", and their settings. "Top of the Drive" is the root
  folder's action. A function that is only for Linux is taken out of the menus with
  `takeAction()`, never left there to fail.

## Windows-specific code

- `app/compat/panero_win32_compat.h`: POSIX names that MinGW lacks (uid/gid,
  `lstat`, mode bits). Force-included on Windows only.
- `app/Panel/panerowinshell.*`: Explorer drive names and the shell icons for
  drives, folders and files (cached per extension), used by the file list, the
  folder tree, the drive button and the pins.
- `app/Panel/panerowinshellmenu.*` (preview 12, D-019): Explorer's right-click
  menu, see "Explorer right-click menu" below. Built on Windows only.
- `app/panerowording.h`: `PANERO_TEXT(linux, windows)` for the words Windows
  uses: Recycle Bin (toolbar, menus, F8/Del question and button, progress,
  settings), "Panero Settings" for the Konfigurator window and in messages,
  Windows Terminal / PowerShell and Notepad in the F9/F4 tooltips.
- `app/GUI/mediabutton.cpp`: the drive menu lists drive letters (Alt+F1 /
  Alt+F2 open the left / right list, on every platform since preview 11).
- `app/Panel/panerodrivebar.cpp` (drive buttons, off by default): drive letters
  from `QStorageInfo` in a worker thread, polled every 5 s; no cloud entries.
- `app/main.cpp`: no D-Bus on Windows, so no remote control. Plugins are found through
  `qt.conf`.
- `app/krusader.cpp`: the main window is a plain `Qt::Window` on Windows (see
  below); no welcome box, no first-run Konfigurator / tool search; the default
  window size also applies on the first run.
- `app/FileSystem/panerocloudfiles.*` (preview 12, D-020): the providers' sync
  folders and their Cloud Files placeholders, see "Cloud folders" below.
- Not built on Windows: the cloud backend `app/Cloud` (rclone mounts need FUSE;
  Secret Service keyring, `panero-cloud-key`, rclone's unix-socket remote
  control) and its two test suites, the ISO worker (Linux CD-ROM ioctls) and the
  handbook. Cloud on Windows uses the OneDrive / Google Drive / Dropbox app
  folders instead (D-020). `PaneroSlowPaths` is still built (it has no cloud
  mounts to find there).
- Linux keeps its behaviour: experiment changes that would alter it (first-run
  window size, job error dialogs, the internal-editor warning, viewer and lister
  captions as local paths) are Windows-only.

## Preview 11 fixes (owner reports)

- **Window buttons**: the main window showed only "?" and a grey ×. Upstream
  creates it with `Qt::Window | Qt::WindowTitleHint |
  Qt::WindowContextHelpButtonHint`; any explicit title-bar hint makes Qt use
  exactly the hints given, so Windows got a title, a help button and a disabled
  close button, and UI Automation even reported the window as a dialog. X11 and
  Wayland window managers ignore these hints. Windows now gets a plain
  `Qt::Window` (minimize, maximize, close). GUI test: `title-bar-*`,
  `window-maximized`, `window-minimized`.
- **Pin icons**: pins used the theme icons (only drive pins had the shell
  icon). They now use the shell icons when Icons = System, like the file list
  and the tree. GUI test: `pins-shell-icons*`.
- **Right panel outline**: the CI screenshots (`outline-*`, with each panel
  active, by Tab and by mouse, normal and maximized) show the outline drawn on
  both panels, but the right card sat on the last pixel column of the window
  (maximized: of the screen), so the window border or the screen edge hides
  its right side and corners, while the left card sits beside the dock
  separator. Windows now keeps a 6 px margin on the right
  (`krusaderview.cpp`); the GUI test requires the outline on both sides of the
  active panel, none on the other, and at least 3 px to the window edge.
- **Windows words and first run**: see above. GUI test:
  `toolbar-recycle-bin-menu`, `f8-confirm`, `context-menu-recycle-bin`,
  `settings-window`, `first-run-main-window`.

Screenshots from the CI run that verified these fixes are in
`dev/windows/screenshots/p11-*.png` (the older ones there show the
experiment, including the dialog-style title bar it fixed).

## Preview 12 (D-020)

### Folder icons (owner report: no icon on `inetpub`, `PerfLogs`, `Windows`)

The folders without an icon were exactly the plain ones: `Program Files` and
`Users` have a `desktop.ini`, so each got its own icon; every other folder
shared one cache entry, "folder". That entry held the `QIcon` that
`QFileIconProvider` made for the *first* plain folder Panero painted: a lazy
icon engine bound to that folder's path, which asks the shell (in Qt's helper
thread, with a time-out) only when a pixmap is drawn, with the shell's overlay
handlers (OneDrive installs several). When that call gave no icon (time-out
while the shell extensions load, a folder the shell cannot read), the panel
cached the empty pixmap for every plain folder, and the tree asked the same
path again. The runner does not show the failure (the baseline run of the old
code with this GUI test, run 45155135836, draws all icons), so this is the mechanism
that fits the report, not a reproduction. Fix (`panerowinshell.cpp`): Panero
calls `SHGetFileInfo` itself; the shared folder and file-type icons come from
the name only (`SHGFI_USEFILEATTRIBUTES`, nothing is read from disk, no
overlays), per-path icons are made at once and checked, an empty result falls
back to the kind's icon and then to the theme icon, and the panel never caches
an empty pixmap. CI: `p12-c-drive-*.png`.

### Cloud folders

- Found by Panero (`PaneroCloudFiles::syncRoots`, re-read every 5 s, registry
  and settings only): registered Cloud Files sync roots
  (`HKLM` and `HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\SyncRootManager\*`,
  `DisplayNameResource`, `UserSyncRoots\<user SID>`), `%OneDrive%`,
  `%OneDriveConsumer%` ("OneDrive - Personal"), `%OneDriveCommercial%`, Google
  Drive for desktop (`HKCU\Software\Google\DriveFS` `PerAccountPreferences`
  `mount_point_path`, else `DefaultMountPoint`; the drive letter is a streaming
  drive) and Dropbox (`%LOCALAPPDATA%\Dropbox\info.json`). Only folders that
  exist are listed.
- Sidebar: a Cloud section with each folder's shell icon and name while at
  least one is connected (Quick Settings' "Show the Cloud section" is still
  hidden on Windows; the setting defaults to on). Click: open in the active
  panel; right-click: Open in Active Panel, Open in Other Panel, Pin.
- Never downloading while browsing: inside a sync folder Panero takes the file
  type from the extension only, reads no `desktop.ini` / `.directory`, extracts
  no per-file icons (`.exe`, `.lnk`, ...) from placeholders (the type's icon
  instead), makes no previews and shows nothing in the per-panel preview/view
  page for placeholders (`RECALL_ON_DATA_ACCESS` or `OFFLINE`). Everything on
  Google Drive's streaming drive counts as a placeholder. Enter, F3 and F4 open
  the file and may download it, as in Explorer.
- Badges from the attributes (the Linux drawing, `PaneroCloudFiles::decorate`):
  cloud = online only, green outline check = available on this device, green
  filled check = always kept. Folders show their own pin state.
- Context menu (all selected items inside a sync folder): "Always Keep on This
  Device" (a check box as in Explorer; `CfSetPinState` PINNED, recursive for
  folders; unchecking clears the pin) and "Free Up Space" (UNPINNED). The
  provider then downloads / frees the files. Without the Cloud Files API the
  attributes are set with `SetFileAttributes`.
- Folder tree: a sync folder is never drawn faded as hidden.
- Tests: `panerocloudfilestest` (attributes -> placeholder / badge, pin
  actions, registry / JSON parsing, merge and order, badge drawing; Linux and
  Windows). GUI test phase C: `cloud-provider.py` registers a real sync root
  with `CfRegisterSyncRoot` in the runner's profile (`PaneroTestCloud`),
  creates placeholders with `CfCreatePlaceholders` and stays connected, logging
  every `FETCH_DATA` callback with the requesting process. Checks: the Cloud
  section lists it, browsing (painting, cursor over every file, entering a
  sub-folder, context menus, both offline actions on a file and a folder)
  causes no `FETCH_DATA` from Panero and leaves every placeholder online-only;
  F3 does download (positive control). The test's registry entry is written to
  `HKCU` when `CfRegisterSyncRoot` alone creates none (OneDrive registers
  through the shell's `StorageProviderSyncRootManager`, which needs an app
  package).

### Installer

`panero.iss` (Inno Setup 6): per user without administrator rights
(`%LOCALAPPDATA%\Programs\Panero`), Start menu entry, optional desktop icon,
uninstaller, fixed `AppId` {57A1DB5D-E2D2-41F6-804E-6A302AA64E0D} so a newer
installer upgrades in place (program `plugins`, `data` and DLLs are replaced
completely; a running Panero is closed first). Settings live in the profile
(`%LOCALAPPDATA%\panerorc`, ...), so upgrades and uninstalling keep them. No
background update service. `installer-test.ps1` (fresh runner, after the GUI
test): `/VERYSILENT /CURRENTUSER` install, files, Start menu entry, `HKCU`
uninstall entry, nothing machine-wide, start from the installed folder (every
module from there or Windows), install again (one uninstall entry, settings
with a marker kept), silent uninstall (folder, shortcut and entry gone,
settings kept).

### Explorer right-click menu (D-019)

Right-click (held right button, the menu key or Shift+F10) on files and folders
shows the real Windows shell context menu of the targets (the marked items, or
the item under the cursor); on empty space, the folder's background menu.
`app/Panel/panerowinshellmenu.*`:

- Built in the GUI thread (its OLE / single-threaded COM apartment):
  `SHParseDisplayName` + `IShellFolder::BindToObject` for the panel folder,
  `ParseDisplayName` for the names, `GetUIObjectOf(IID_IContextMenu)` for the
  items, `CreateViewObject(IID_IContextMenu)` for the background;
  `QueryContextMenu` with `CMF_NORMAL | CMF_CANRENAME`, plus
  `CMF_EXTENDEDVERBS` while Shift is held (as in Explorer). Shown with
  `TrackPopupMenuEx`; while it is open the main window is subclassed
  (`SetWindowSubclass`) and passes `WM_INITMENUPOPUP`, `WM_DRAWITEM`,
  `WM_MEASUREITEM` and `WM_MENUCHAR` to `IContextMenu3::HandleMenuMsg2` (or
  `IContextMenu2`), so "Open with", "Send to", "New", 7-Zip and other
  extensions fill their submenus. All interfaces and PIDLs are released.
- Shell commands run with `InvokeCommand` (`CMINVOKECOMMANDINFOEX`, Unicode,
  the panel folder as `lpDirectory`, the menu point, Ctrl / Shift masks), then
  the panel is refreshed (at once, after 0.7 s and 2.5 s: some commands finish
  in the background). Delete therefore goes to the Recycle Bin as in Explorer
  (Shift+Delete in the menu: permanently). Two verbs are Panero's way:
  `rename` starts Panero's rename in place (several items: Multi-Rename), and
  `open` on one folder enters it in the panel instead of opening Explorer.
- Panero's items on top (command ids from 0x8000, the shell's are 1..0x7FFF):
  Copy to other panel (F5), Move to other panel (F6), Copy Path / Copy Paths
  (Windows paths with backslashes), Open Terminal Here, inside a sync folder
  "Always Keep on This Device" (check box) and "Free Up Space", and
  "Panero Menu", which opens Panero's full previous menu (Preview, User
  Actions, Link Handling, ...). The background menu has Copy Path, Open
  Terminal Here and Panero Menu.
- The offline actions are only added when the provider has none of its own:
  not for OneDrive and Dropbox folders (their shell extensions add them in the
  Windows language), and not when the menu already has an item such as
  "Always keep on this device", "Free up space", "Make available offline" or
  "Make online-only" (`PaneroCloudFiles::isProviderOfflineItem`, unit-tested).
  The test provider on the runner adds none, so Panero's are shown there.
- Building the menu reads no file contents: the GUI test registers
  placeholders and opens the menu on a placeholder file, a placeholder folder,
  several placeholders and the sync folder's background; the provider logs no
  `FETCH_DATA` from Panero and every placeholder stays online-only.
- Panero's own menu is used for everything that is not a plain local folder
  (archives, the Recycle Bin, search results, FTP / SFTP / SMB through KIO), and
  when the shell gives no menu. `PANERO_NO_EXPLORER_MENU=1` always shows
  Panero's menu; `PANERO_DEBUG_EXPLORER_MENU=1` logs the menus (texts and
  canonical verbs), the choice and the `InvokeCommand` result.
- Linux is unchanged (the file is built on Windows only).

GUI test (phase B, disposable files; phase C, placeholders): the menu on a
file, a folder, two marked files and the background has the shell's items
("Open with", "Send to", "Properties"; "New" on the background) and Panero's;
Copy to other panel copies through the F5 dialog; Copy Path gives
`C:\pt\work\left\alpha.txt`; the shell's "Copy as path" works; New > Folder
creates a folder (the IContextMenu3 submenu) and the panel shows it; the shell's
Rename starts Panero's rename in place; the shell's Delete moves the folder to
the Recycle Bin; Properties opens the Windows properties; Open on a folder
enters it; "Panero Menu" opens Panero's menu with "Move to Recycle Bin".

Screenshots (CI run 45169504569), `dev/windows/screenshots/p12-explorer-menu-*.png`:
`file`, `folder`, `several`, `background`, `copy-dialog` (Copy to other panel),
`new-submenu` (New > Folder, Shortcut, ... from the shell's New handler),
`rename` (Panero's rename in place after the shell's Rename), `after-delete`,
`properties`, `open-folder`, `panero-menu` (Panero's previous menu),
`cloud-several` (three placeholders: the offline actions on top),
`cloud-background`.

Needs the owner's PC: that OneDrive's own "Always keep on this device" / "Free
up space" show and Panero's are not added in a OneDrive folder (also with a
non-English Windows); third-party extensions with owner-drawn items (TortoiseGit,
WinRAR, ...); the menu position at display scaling above 100 % (the runner
runs at 100 %); and that releasing a held right button on a real mouse never
picks an item (the menu opens at the pointer).

### Needs the owner's PC (real OneDrive)

- Whether the OneDrive folder in the owner's tree carries the hidden attribute
  (`attrib "%OneDrive%"` in a command prompt); Panero now draws a sync folder
  normally even then, but a hidden folder is only listed when hidden folders
  are shown.
- The names and icons Panero shows for real OneDrive / Google Drive / Dropbox
  accounts, and that OneDrive downloads / frees files after "Always Keep on
  This Device" / "Free Up Space".

### Screenshots (CI run 45159458206)

`dev/windows/screenshots/p12-*.png`: `c-drive-folders`, `c-drive-folders-end`
(Windows, Users) and `c-drive-tree` (every folder with its icon, no overlay
arrows); `cloud-section`, `cloud-entry-menu` (Open in Active / Other Panel,
Pin); `cloud-folder-badges`, `cloud-badges-zoom` (always kept: filled check,
downloaded: outline check, online only: cloud); `cloud-context-menu`,
`cloud-always-keep-folder`; `cloud-f3-download` (F3 downloads, as in
Explorer); `profile-with-cloud-folder` (the sync folder as a normal folder in
the panel and the tree); `installed-panero` (started from
`%LOCALAPPDATA%\Programs\Panero`).

## Preview 13: file operations (D-022)

Same code as Linux (`app/JobMan`); the Windows differences:

- **Progress window and jobs button**: every copy/move/delete/pack job gets
  Panero's progress window (`PaneroJobWindow`: what and where, bar, amount,
  speed, time left, Pause/Resume, Keep in Background, Cancel; the close button
  and Esc keep it in the background) and the jobs button with the progress
  ring appears on the main toolbar while jobs run. When a job kept in the
  background ends, a tray message (Windows notification) appears for a few
  seconds; clicking it brings Panero to the front. No KNotification (no D-Bus).
- **Move to Recycle Bin** runs in a worker thread (`PaneroRecycleJob`,
  `QFile::moveToTrash` = `IFileOperation` with `FOFX_RECYCLEONDELETE`), with
  progress and Cancel (stops after the item being moved); it used to block
  the window. Errors are listed as before.
- **Undo (Ctrl+Z)**: copy, move, rename and new folder through KIO's
  FileUndoManager, as on Linux. Moves to the Recycle Bin are undone by
  Panero (`PaneroUndo`, `PaneroRecycleBin::restore`): for every item it
  recorded, the `$R...` item in `<drive>\$Recycle.Bin\<user SID>` is put back
  at its original path after its `$I...` record confirmed the original path
  and the deletion time (if Windows did not report the recycled path, the
  record is searched by original path + time); the `$I` record is removed and
  Explorer is notified. Nothing else in the Recycle Bin is touched; an item
  whose original path exists again is not restored (message).
- Unit test `panerojobstest` (`recycleBinRestore`): a file the test made is
  moved to the Recycle Bin and restored by Undo (skipped where a drive has no
  Recycle Bin).

## Developer VM (D-022)

The owner's Windows 11 VM is reachable over SSH from the host only, after the owner has run
`dev/windows/vm-access.sh` once on the host. Without that access the owner tests an installer
by hand: `dev/windows/give-installer.sh` offers the newest one of `dist/` to the VM's network.
`dev/windows/vm.sh` reads the connection from `~/.config/panero-dev/vm.env`
(never committed) and works in clones under the VM root folder, one per helper
(`sync <name> [ref]`, `build`, `stage`, `run`, `gui`, `get`; see the script's
header). Rules: nothing outside the VM root is changed; the owner's Panero
settings, Recycle Bin contents, Explorer registrations and other data are left
alone; OneDrive only inside `test-panero` at its top, only own files, removed
afterwards. `gui` needs a logged-in desktop session (a scheduled task with
`/it`); after a cold boot of the VM the owner has to sign in once.

### GUI test on the VM (VM-safe mode)

```sh
dev/windows/vm.sh sync  <name>            # your pushed branch + local changes
dev/windows/vm.sh build <name> && dev/windows/vm.sh stage <name>
dev/windows/vm.sh gui   <name> dev/windows/vm-gui-test.ps1
dev/windows/vm.sh get   <VM root>/<name>/results/vm-gui ./vm-gui   # screenshots, gui-results.md
```

- `PANERO_TEST_PROFILE=1` (any platform): `main()` switches Qt's test mode on
  before any setting is read, so settings and data go to `~/.qttest` (Linux) or
  `%LOCALAPPDATA%\qttest` (Windows) instead of the user's `panerorc`.
  `vm-gui-test.ps1` sets it and removes only Panero's own files there before a
  run, so the first-run checks see a first run.
- `vm-gui-test.ps1` runs the staged portable folder of the clone
  (`dist\panero-*-windows-x64\Panero`), MSYS2 stays where it is (no rename, no
  `C:\pt`), PATH holds the Windows folders only, the disposable files are in
  `<clone>\vm-work`, the VM's Python 3.12 is used by its full path and psutil is
  installed into `<VM root>\vm-pydeps`.
- `gui-test.py --vm --work <dir>`: no Cloud Files test provider (nothing is
  registered in the user's profile or registry); instead a read-only check that
  the Cloud section lists the real OneDrive. The module audit only fails on
  modules from MSYS2 (Explorer's shell extensions load into Panero on a real
  PC). Only Panero's own KIO workers are stopped. Everything the test deletes to
  the Recycle Bin is removed from it again afterwards, matched by the original
  path inside the work folder (the `$I` files in `C:\$Recycle.Bin\<SID>`), so
  the bin's other contents stay as they were (checked at the end).
- CI (`launch-test.ps1`, fresh runner) runs exactly as before.

## Preview 13 (D-022)

### OneDrive folder badges

A folder shows the "available" tick only when Explorer would: everything inside
is on this device. Files keep the attribute logic. Folders
(`PaneroCloudFiles::state` → `folderState`):

- freed-up (UNPINNED) or not yet listed (RECALL_ON_OPEN) folders are online-only
  at once;
- otherwise a worker thread walks the content with `FindFirstFileEx`
  (metadata only), stops at the first online-only file or not-yet-listed folder
  (which it never opens, so nothing is fetched or hydrated), and gives up after
  50,000 entries or 8 s; the result is cached for 20 s (and re-checked after
  Panero's own pin changes); `Notifier::folderStatesChanged` repaints the views;
- until the scan answers, or when it gave up, the folder has no badge;
- always kept (PINNED) and all content local: the filled tick.

The shell's storage provider properties were checked first (VM, real OneDrive,
`IShellItem2` property store): the fast properties of a folder with only local
content and of one with an online-only file are the same
(`System.FilePlaceholderStatus` = 14, no aggregated `StorageProviderState`), so
they cannot give Explorer's folder status without the provider's slow handler.
Unit tests: `folderStates`, `scanEntries` in `panerocloudfilestest`. GUI test
phase C: the test sync folder's sub-folder with an online-only placeholder
shows the cloud badge (`p13-cloud-folder-badge`).

### Explorer's drive menu

Right-click on a drive button, a drive in the drive list (Alt+F1 / Alt+F2), the
path bar's drive button and a pinned drive shows the shell's menu of the drive
(Open, Properties, Format, Eject, BitLocker, AutoPlay, ...) with Panero's items
on top: drive buttons "Open in Other Panel", "Hide This Button" (and "Show the
Hidden Buttons"); the drive list and path bar button "Open in Other Panel",
"Open in a New Tab"; pins "Open in Other Panel", "Move Up", "Move Down",
"Unpin". The shell's "Open" opens the drive in the panel. Built with
`PaneroWinShell::ShellMenu(owner, paths, extended)` (the drive's PIDL in
"This PC" via `SHBindToParent`, no Rename) and `execItemMenu()`, which turns a
`QMenu` into the extras. Without a shell menu, or with Panero's menu chosen,
the previous Qt menus are shown. Linux keeps its own drive menus.

### Pack and unpack (7-Zip bundled)

- The ZIP and the installer contain the official 7-Zip 26.06 x64 (`7z.exe`,
  `7z.dll`, `License.txt`, `readme.txt`, `History.txt` in `Panero\7-Zip`),
  downloaded by `package.sh` from the 7-Zip GitHub release (7-zip.org as
  fallback), checked against the pinned SHA-256 and unpacked with bsdtar.
  Licence: GNU LGPL with the unRAR restriction; `licenses\7-Zip-License.txt`
  and `7-Zip-LGPL-2.1.txt` in the package, `dev/windows/7-Zip/` in the tree and
  in the release licences archive, LICENSING.md note 5.
- Tool lookup on Windows (`KrArcBaseManager::findExecutable`, used by
  `KrServices` and the krarc worker): `<Panero>\7-Zip`, `<Panero>`, then PATH.
- `KrArcHandler`: zip (pack and unpack), rar (unpack), gzip, bzip2, lzma and xz
  go through 7-Zip (`7z a -tzip`, `x`, `t`, `l -ba`; 7-Zip's exit codes), and so
  does the tar family (D-078): 7-Zip sees one layer at a time, so a `.tar.gz` is two
  of them with a pipe between (`7z a -ttar -so` | `7z a -tgzip -si`, and back
  `7z x -so` | `7z x -si -ttar`). `.tar.lzma` is only unpacked. The supported packers
  list adds these on Windows, also for settings stored by an older version.
- Archives as folders: krarc lists and extracts zip, rar, 7z, tar and the single
  compressed files through 7-Zip (there are no `zip:` / `tar:` KIO workers on
  Windows); Enter on an archive browses it. A `.tar.gz` is unpacked to a tar in the
  worker's temporary folder first, and is only read.
- Qt's own list of file types, which Windows uses, knows `.gz` but not `.tar.gz`: ask
  `KrArcHandler::nameEnding()` for an archive's ending, and `getType()` for its type.
- Konfigurator > Archives (Auto Configure): tar, zip, unzip,
  unrar, gzip, bzip2, lzma, xz "Done by 7-Zip (in the Panero folder)", 7z
  "Bundled with Panero"; rar, arj, lha, ace, rpm, dpkg stay "not found".
- Windows fixes in the pack dialog's handling: the "archive exists" question
  (it compared `/C:/...`), destinations typed with backslashes.
- GUI test phase D (CI and VM): packs a folder and two files as zip, 7z and
  tar.gz into the other panel (Alt+F5, the type chosen in the dialog), checks the
  entries with the bundled 7-Zip, unpacks each (Alt+F9) into its own folder and
  compares the files, and opens each as a folder (Enter), goes into a folder
  there, copies a file out of it byte for byte and opens a protected archive.
- Unit tests: `paneropacktest` and `panerokrarctest` run with the bundled 7-Zip (in Wine with
  `build/windows-check/7zip/7-Zip/`, the two files of the official release).

### Quick Settings: right-click menu

Quick Settings > Mouse > "Right-click menu": "Explorer menu (default)" or
"Panero menu" (`Look&Feel` / `Explorer Menu`, Windows only;
`PaneroWinShell::explorerMenuEnabled()`), for files, folders and drives.
`PANERO_NO_EXPLORER_MENU=1` still forces Panero's menu. One row in
`paneroviewcolorsdialog.cpp`. GUI test phase D: the row is there, drive buttons
switched on there get the Explorer drive menu, and "Panero menu" gives Panero's
own menu on a file. (After the merge with the Settings work the row lives in
`app/Dialogs/panerosettings.cpp` and the short Quick Settings; same key.)
