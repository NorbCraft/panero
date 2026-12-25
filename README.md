# Panero

**Panero is an independent fork of Krusader. It is not affiliated with or endorsed by KDE or the Krusader maintainers.**

Panero is a native twin-panel (commander-style) file manager for Linux and
Windows, built with C++, Qt 5 and KDE Frameworks 5. It keeps Krusader's mature file-management
engine and adds a modern look, a workflow familiar to Total Commander and
Windows Explorer users, cloud drives, and tools of its own for photos, PDF
files, video and music, and text. The primary targets are **Zorin OS 18 (Ubuntu
24.04 base)** and **Windows 11**, both on x86_64; no KDE Plasma desktop is required.

**Panero is a public beta.** It is used every day on Zorin OS, but it is
new to Windows and other systems: please [report](https://github.com/NorbCraft/panero/issues)
what does not work. The release notes list the known limitations.

- Source code and releases: <https://github.com/NorbCraft/panero>
- Bug reports for Panero: <https://github.com/NorbCraft/panero/issues>
  (please do not report Panero problems to the Krusader project)
- Based on Krusader 2.8.1 (<https://krusader.org/>,
  <https://invent.kde.org/utilities/krusader>)

![Panero in light mode, commander style: two marked files in red, the cursor row framed in blue, pins and the folder tree on the left, photos in the right panel](docs/screenshots/details-light.png)

| Dark appearance | Thumbnails | The menu for the marked files |
|---|---|---|
| ![Panero in dark mode](docs/screenshots/details-dark.png) | ![Photos as thumbnails](docs/screenshots/thumbnails.png) | ![Context menu with copy, move, compress and more](docs/screenshots/context-menu.png) |

## What it does

- **Two panels or one**, each also in commander style (the right mouse button
  marks files, as in Total Commander); chosen on the welcome page and in Quick
  Settings.
- **Copy, move and delete safely:** operations run in the background with
  their progress under the **Activity** button, Ctrl+Z undoes them, and
  permanent deletion always asks.
- **Cloud drives** (OneDrive, Google Drive, Dropbox and more through a bundled
  rclone) as folders, with files kept offline on request.
- **Phones and tablets** as drives, **SFTP and SMB** shares, archives as
  folders.
- **Quick View** (Ctrl+Q) shows the file under the cursor: photos, PDF pages,
  documents, video, music, archives and code.
- **Panero Photos**: a photo viewer with an editor (light, color, crop, markup),
  stars and marks, slideshow, similar photos, and printing.
- **Panero PDF**: reads, searches, marks up, fills in, signs with a drawn or
  typed signature, reorders and combines PDF files.
- **Panero Player**: video and music, with a lossless Trim.
- **Panero Text**: text, code and Markdown, also very large files and files on
  servers.
- **Multi-Rename** (Ctrl+M), folder comparison and synchronization, duplicate
  files, and what takes the space on a drive.
- **Panero as your default file manager**, and drag and drop into other
  applications, Flatpak ones included.

## Installing

This page describes the current source. The last release, 0.4.0, does not have
Panero's own tools (Photos, PDF, Player and Text) yet; the next one brings them.

### Windows

Download `panero-<version>-windows-x64-setup.exe` from the
[Releases page](https://github.com/NorbCraft/panero/releases) and run it (Windows 11,
64 bit). It is not signed yet: when **Windows protected your PC** appears, choose
**More info**, then **Run anyway**. What is different on Windows is in the
[User Guide](USER-GUIDE.md#panero-for-windows).

### Linux

Download `panero_<version>_amd64.deb` from the
[Releases page](https://github.com/NorbCraft/panero/releases) and open it with
the Software installer, or install it from a terminal (this resolves
dependencies from the Ubuntu/Zorin archives):

```bash
sudo apt install ./panero_<version>_amd64.deb
```

On other distributions, or without installing, use the AppImage
`Panero-<version>-x86_64.AppImage` from the same page (not every release has
one; 0.4.0 does):

```bash
chmod +x Panero-<version>-x86_64.AppImage
./Panero-<version>-x86_64.AppImage
```

It runs on Ubuntu 24.04 and on distributions of the same age or newer (glibc
2.39 or later: Linux Mint 22, Zorin OS 18, Debian 13, Fedora 40) and needs FUSE 3
(`fusermount3`), which current desktops have. It uses the same settings as
the `.deb`. For a menu entry and updates, open it with Gear Lever or
AppImageLauncher; the AppImage carries update information for both.

Panero installs next to an existing Krusader without touching its files or its
settings. Its configuration lives in `~/.config/panerorc` and
`~/.local/share/panero/`. On the first start Panero offers to copy an existing
Krusader configuration; Krusader's own files are never changed.

## Building from source

On Ubuntu 24.04 or a derivative:

```bash
sudo apt install $(grep -v '^#' dev/build-deps.txt)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build && (cd build && ctest --output-on-failure)
```

`dev/build-deps.txt` lists every build and test package. What comes out of
these commands runs from a staged install, without parts that the packages add:
the rclone for cloud drives, the Papirus icons and the Inter font. The package
with everything is built with `dev/scripts/build-deb.sh` (it needs Docker) and
installed with `apt install ./dist/panero_*.deb`. `CONTRIBUTING.md` covers this,
running a build with an isolated test profile and the window tests.

## License and credits

Panero is free software, licensed like Krusader under the **GNU General Public
License version 2 or (at your option) any later version** (GPL-2.0-or-later).
Some files carry other compatible licenses; see `LICENSES/`, the SPDX headers in
each file, and `LICENSING.md` for the complete licensing and attribution
overview, including third-party components and assets.

Krusader was created by Shie Erlich and Rafi Yanai and developed by the
Krusader Krew and many contributors (see `AUTHORS`, `CREDITS` and the
original documents in `doc/krusader/`). Panero preserves their copyright notices and credits.
The Panero name and icon are not trademark-cleared; other, unrelated software
named "PANERO" exists.

## Using Panero

See [USER-GUIDE.md](USER-GUIDE.md) (also Help › User Guide) for the ways of
working, marks and the cursor, Activity, the sidebar, phones, cloud drives,
Panero Photos, and the settings.

## Reporting problems

Open an [issue](https://github.com/NorbCraft/panero/issues/new/choose); Help ›
Report a Problem copies the version and system details for it. Security
problems: see [SECURITY.md](SECURITY.md). Please do not report Panero problems
to the Krusader project.

## For contributors and agents

Start with `CONTRIBUTING.md` (build, test, conventions) and
`dev/ARCHITECTURE.md` (how the code is organized). The plan, decisions and
work log are in `dev/`; `AGENTS.md` gives the reading order. Krusader's own
project documents are kept in `doc/krusader/`.
