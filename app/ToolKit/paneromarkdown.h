/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROMARKDOWN_H
#define PANEROMARKDOWN_H

#include <QString>
#include <QUrl>

/// Markdown files shown formatted (TOOLS-SPEC §8): Quick View and Panero Text.
namespace PaneroMarkdown
{
/// The local file an image or a link of a Markdown file refers to: a relative path
/// (against @p baseDir) or a file: URL. Empty for anything else (web, data:): images
/// load only from local paths, so showing a file never reaches the network.
QString localPath(const QString &baseDir, const QUrl &url);
}

#endif // PANEROMARKDOWN_H
