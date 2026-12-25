/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERODOCUMENTPORTAL_H
#define PANERODOCUMENTPORTAL_H

#include <QString>
#include <QStringList>

/**
 * The desktop's document portal: files for sandboxed programs (Flatpak, Snap), which see
 * only some folders. Used for dragged and copied files (PaneroPortalMimeData) and for
 * attachments (PaneroSendMail).
 *
 * A file is handed over as an open handle. The bus takes 16 handles in one message and
 * throws out a program that sends more: Panero was cut off from the desktop then until
 * it was started again (review 4-1). Everything goes in groups here. The calls block:
 * use them in a worker.
 */
namespace PaneroDocumentPortal
{
/// The most handles in one message.
constexpr int FilesPerMessage = 16;
/// More files than this are not registered for a drag or the clipboard.
constexpr int MostFiles = 5000;

/// The portal runs or can be started (asked once).
bool isAvailable();
/// A transfer with @p paths, read-only and for several reads: its key; empty when refused.
QString startTransfer(const QStringList &paths);
/// The files of a transfer are no longer offered.
void stopTransfer(const QString &key);
/// @p files as the Flatpak @p appId sees them, read-only. A file it can read anyway keeps
/// its path. Empty when the portal refused.
QStringList forFlatpak(const QString &appId, const QStringList &files, QString *error = nullptr);
}

#endif // PANERODOCUMENTPORTAL_H
