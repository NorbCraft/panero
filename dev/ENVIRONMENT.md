# Development machine

The machine Panero is developed and tested on, and the one-time setup
steps. Building, testing and packaging: `CONTRIBUTING.md`.

## Main host (checked 2026-12-01)

| Item | Value |
|---|---|
| OS | Zorin OS 18.1 (Ubuntu 24.04 "noble" base), the primary target platform |
| Hardware | x86_64, 16 threads, 31 GiB RAM; a 3840×1600 monitor |
| Session | GNOME on Wayland (`zorin:GNOME`); Panero runs through XWayland there by default (D-031) |
| Krusader | distro `2:2.8.1-0ubuntu3` installed; the owner's `~/.config/krusaderrc` is real — **never modify it** |
| sudo | needs the owner's password; privileged steps are batched into one script for the owner |
| Docker | available (user in the `docker` group) for clean-container package builds and tests |
| libvirt/qemu | available (user in the `libvirt` group); a Windows 11 VM for Windows rounds (`dev/windows/vm.sh`) |
| Tools | `gh`, CMake, Ninja, GCC, Xvfb, xdotool, ImageMagick, lintian, reuse, rsvg-convert, KDiff3 (installed by `dev/scripts/bootstrap-host.sh`) |

Libraries and programs without sudo (the build tree, never committed):
Poppler-Qt5's headers come from `build/verify-0.1.2-release/sdk/usr`
(the runtime library is installed); qpdf 11.9 for Panero PDF's page work
was unpacked from the Ubuntu packages into `build/sdk-qpdf/usr/bin/qpdf`
(2026-12-11). KTextEditor's headers and CMake files for Panero Text
(2026-12-22) were unpacked from `libkf5texteditor-dev` (and its
`libkf5syntaxhighlighting-dev`, `apt-get download`, no install) into the
same SDK folder; its `.so` link points to the installed
`libKF5TextEditor.so.5`. KWayland's (`libkf5wayland-dev`, for the dialog
above other programs' windows on Wayland, D-069) are in `build/sdk`
(`dev/scripts/local-sdk.sh libkf5wayland-dev libkf5waylandserver5
libkf5waylandclient5`); the build is configured with
`-DKF5Wayland_DIR=$PWD/build/sdk/usr/lib/x86_64-linux-gnu/cmake/KF5Wayland`.
A new machine installs `libpoppler-qt5-dev`, `libkf5texteditor-dev`,
`libkf5wayland-dev` and `qpdf` instead (`bootstrap-host.sh` lists
them, from `dev/build-deps.txt`).

Window tests run under Xvfb with `QT_QPA_PLATFORM=xcb`. The owner's desktop
is Wayland, so Wayland-specific behaviour (app ID, activation) is checked
in a headless GNOME Shell and reported as such.

## One-time setup on a new machine

1. Clone and add the upstream remote (`CONTRIBUTING.md` section 1).
2. Toolchain, as the owner, once:
   `sudo bash dev/scripts/bootstrap-host.sh` (distribution packages only;
   it also adds the user to the `docker` group). Log out and in again so
   the group applies.
3. GitHub access, as the owner, in their own terminal:
   `gh auth login --hostname github.com --git-protocol https --web --scopes workflow`
   (browser device-code flow; the token stays in the desktop keyring),
   then `gh auth setup-git`. The `workflow` scope is needed to push
   `.github/workflows/*`. Check with `gh auth status`. No tokens in chat
   or in the repository.
4. Commit identity, per repository only:

   ```bash
   git config user.name "Norbert Szabo"
   git config user.email "349977413+NorbCraft@users.noreply.github.com"
   ```

Optional VS Code extensions for a human: `ms-vscode.cmake-tools`,
`llvm-vs-code-extensions.vscode-clangd`, `github.vscode-github-actions`.
