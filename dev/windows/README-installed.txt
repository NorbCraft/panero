Panero for Windows
==================

Panero is a twin-panel file manager with its own Photos, PDF, Player and Text.
It is an independent fork of Krusader, built from the same source code as the
Linux version.

Settings are in your profile and stay when Panero is updated or removed:

  %LOCALAPPDATA%\panerorc and %LOCALAPPDATA%\panero   (delete them to reset)

Different from the Linux version
--------------------------------
- Cloud drives: Panero shows the folders of OneDrive, Google Drive and Dropbox
  that their own programs keep on this computer.
- Panero's Open and Save dialog is used in Panero only, not in other programs.
- Windows has no owners, groups and permissions of the Linux kind.
- ISO images are not opened as folders.

License and source code
-----------------------
Panero is free software under the GNU General Public License, version 2 or
later. FFmpeg, which plays video and music, is under version 3 or later, and so
is this folder as a whole. The licence texts are in the "licenses" folder.

Source code of Panero:   https://github.com/NorbCraft/panero

The included libraries (Qt 5, KDE Frameworks 5, Poppler, mpv, FFmpeg and others)
are the builds of MSYS2, unchanged. licenses\LIBRARIES.txt lists each with its
version, licence and source code.

7-Zip (7z.exe, 7z.dll in the "7-Zip" folder) is the official release from
https://www.7-zip.org/ by Igor Pavlov, under the GNU LGPL with the unRAR
restriction; see licenses\7-Zip-License.txt. Its source code is at
https://www.7-zip.org/download.html .
