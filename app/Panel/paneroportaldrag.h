/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROPORTALDRAG_H
#define PANEROPORTALDRAG_H

#include <QList>
#include <QMimeData>
#include <QString>
#include <QUrl>

#include <memory>

/**
 * Files dragged or copied out of Panero also reach sandboxed applications
 * (Flatpak, Snap): an attachment in the Flatpak Thunderbird, a website in the
 * Flatpak Firefox (D-022, D-048).
 *
 * A sandbox sees only some folders, so the plain paths in text/uri-list are
 * "not found" there. GTK file managers therefore also offer the files through
 * the desktop's document portal: they register them with the FileTransfer
 * portal and put its key into "application/vnd.portal.filetransfer"; the
 * receiving application asks the portal for the files and gets copies of the
 * paths it may read. Qt 5 does not do this, so Panero does it here.
 *
 * - The files are registered in a worker thread (opening a file on a cloud
 *   drive asks the drive; the GUI thread must not wait, D-018). The key is
 *   handed out only when it is complete: a receiver that asks earlier waits
 *   briefly for it, so it never gets a key without files.
 * - The transfer is not stopped after the first read (GTK 4 makes a new one per
 *   read; Mozilla applications read the files more than once per drop). It ends
 *   a minute after the drag or clipboard data is gone, or when Panero quits.
 * - Without a portal (or on Windows) only text/uri-list is offered.
 */
class PaneroPortalMimeData : public QMimeData
{
public:
    /// text/uri-list for @p urls; the portal key for the local files among them.
    explicit PaneroPortalMimeData(const QList<QUrl> &urls);
    ~PaneroPortalMimeData() override;

    QStringList formats() const override;
    bool hasFormat(const QString &mimeType) const override;

    /// The transfer key, waiting up to @p timeoutMs for the registration
    /// (empty when the portal refused the files).
    QString portalKey(int timeoutMs = 3000) const;

    struct State;

protected:
    QVariant retrieveData(const QString &mimeType, QVariant::Type type) const override;

private:
    std::shared_ptr<State> m_state; ///< shared with the worker; null without portal
};

namespace PaneroPortalDrag
{
static const char *const MimeType = "application/vnd.portal.filetransfer";

/// Drag or clipboard data for @p urls (see PaneroPortalMimeData).
QMimeData *createMimeData(const QList<QUrl> &urls);
/// The same, keeping every format of @p base (KDE's own URL list, a cut mark ...);
/// takes ownership of @p base.
QMimeData *wrap(QMimeData *base);
}

#endif // PANEROPORTALDRAG_H
