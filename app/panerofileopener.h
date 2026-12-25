/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROFILEOPENER_H
#define PANEROFILEOPENER_H

#include <QUrl>

/**
 * View (F3) and Edit (F4) for one file, from everywhere in Panero: the panels, Find,
 * Locate, Synchronize Folders, the preview pop-up and user actions (D-069; Krusader's
 * own viewer and editor windows are gone). A picture opens in Panero Photos, a PDF in
 * Panero PDF, a video or a song in Panero Player, everything else in Panero Text: text
 * to read and edit, any other file as its bytes. Files on servers and phones open in
 * Panero Text too; their pictures, videos and documents with the program that Enter uses.
 */
namespace PaneroFileOpener
{
enum class As {
    Suitable, ///< the tool for the file's type
    Text, ///< as text, whatever it is
    Bytes ///< as bytes
};

void view(const QUrl &url, As as = As::Suitable);
/// With the program the user set (Settings › Editor), or Panero's own tools.
void edit(const QUrl &url);
/// No editor program of the user's own is set.
bool builtInEditor();
}

#endif // PANEROFILEOPENER_H
