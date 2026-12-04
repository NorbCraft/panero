# Panero

**Panero is an independent fork of Krusader. It is not affiliated with or endorsed by KDE or the Krusader maintainers.**

Panero is a native twin-panel (commander-style) file manager for Linux, built
with C++, Qt 5 and KDE Frameworks 5. It keeps Krusader's mature file-management
engine and adds a modernised appearance and a workflow familiar to Total
Commander users. The primary target is **Zorin OS 18.1 (Ubuntu 24.04 base)**
on x86_64; no KDE Plasma desktop is required.

- Source code and releases: <https://github.com/NorbCraft/panero>
- Bug reports for Panero: <https://github.com/NorbCraft/panero/issues>
  (please do not report Panero problems to the Krusader project)
- Based on Krusader 2.8.1 (<https://krusader.org/>,
  <https://invent.kde.org/utilities/krusader>)

![Panero in light mode: marked files in red, the cursor row framed in blue, pins and folder tree on the left](docs/screenshots/details-light.png)

| Dark appearance | Thumbnails | Hold the right button: context menu for the marked files |
|---|---|---|
| ![dark](docs/screenshots/details-dark.png) | ![thumbnails](docs/screenshots/thumbnails.png) | ![context menu](docs/screenshots/context-menu.png) |

## Installing

Download `panero_<version>_amd64.deb` from the
[Releases page](https://github.com/NorbCraft/panero/releases) and open it with
the Software installer, or install it from a terminal (this resolves
dependencies from the Ubuntu/Zorin archives):

```bash
sudo apt install ./panero_0.3.0-1_amd64.deb
```

On other distributions, or without installing, use the AppImage
`Panero-<version>-x86_64.AppImage` from the same page:

```bash
chmod +x Panero-0.4.0-x86_64.AppImage
./Panero-0.4.0-x86_64.AppImage
```

It runs on Ubuntu 24.04 and on distributions of the same age or newer (glibc
2.39 or later: Linux Mint 22, Zorin OS 18, Debian 13, Fedora 40) and needs FUSE 3
(`fusermount3`), which current desktops have. It uses the same settings as
the `.deb`. For a menu entry and updates, open it with Gear Lever or
AppImageLauncher; the AppImage carries update information for both. Quick
View plays audio and video through the system's GStreamer.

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

`dev/build-deps.txt` lists every build and test package. `CONTRIBUTING.md`
covers running a build with an isolated test profile, the window tests and
building the `.deb`.

## License and credits

Panero is free software, licensed like Krusader under the **GNU General Public
License version 2 or (at your option) any later version** (GPL-2.0-or-later).
Some files carry other compatible licenses; see `LICENSES/`, the SPDX headers in
each file, and `LICENSING.md` for the complete licensing and attribution
overview, including third-party components and assets.

Krusader was created by Shie Erlich and Rafi Yanai and developed by the
Krusader Krew and many contributors (see `AUTHORS`, `CREDITS` and the
original `README`). Panero preserves their copyright notices and credits.
The Panero name and icon are not trademark-cleared; other, unrelated software
named "PANERO" exists.

## Using Panero

See [USER-GUIDE.md](USER-GUIDE.md) for marks and the cursor, the right mouse
button, pins and the folder tree, Quick Settings, cloud drives, Quick View,
the image viewer and KDiff3.

## For contributors and agents

Start with `CONTRIBUTING.md` (build, test, conventions) and
`dev/ARCHITECTURE.md` (how the code is organised). The plan, decisions and
work log are in `dev/`; `AGENTS.md` gives the reading order. Upstream's
original README is kept as `README`.
