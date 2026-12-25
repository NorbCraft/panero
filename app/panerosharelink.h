/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROSHARELINK_H
#define PANEROSHARELINK_H

#include <QString>

class QWidget;

/**
 * Copy Share Link (FM-9, TOOLS-SPEC §5.6): a link to a file or folder on a
 * connected OneDrive, Google Drive or Dropbox, made by the service through
 * `rclone link`, goes to the clipboard with a notice "Link copied · anyone
 * with the link can view". A small pop-up asks first, on every service (D-070
 * Q4). Where the service takes an expiry (OneDrive, Dropbox), it offers one; a
 * service that refuses it (a plan without expiring links) is offered the link
 * without one.
 *
 * rclone runs as its own process (never in the GUI thread), with Panero's
 * configuration (PaneroRclone::prepare). The link itself is never written
 * to a trace or a log.
 */
namespace PaneroShareLink
{
enum class Kind {
    None, ///< not on a drive whose service makes links
    Plain, ///< a link without expiry (Google Drive)
    WithExpiry, ///< an expiry can be chosen first (OneDrive, Dropbox)
};

/// What @p localPath (a file or folder in a mounted cloud drive) offers.
/// Cheap: compares with the mount folders, reads no file.
Kind kind(const QString &localPath);

/// Asks (with the expiry for WithExpiry), then makes the link and copies it.
void copy(QWidget *window, const QString &localPath);
}

#endif // PANEROSHARELINK_H
