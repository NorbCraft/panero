/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMPORTPANEL_H
#define PANEROIMPORTPANEL_H

#include <QObject>
#include <QPointer>
#include <QUrl>

class QVBoxLayout;
class QWidget;
class PaneroImportScan;
class PaneroImportView;
class PaneroPanelNotice;

/**
 * Import in a file panel (PH-2, TOOLS-SPEC §4.1). When the panel shows a
 * phone, a camera or a card with a camera folder (DCIM), a notice on top of
 * the panel says what is new there ("12 new photos and 3 videos on Pixel 7
 * · Import…"); Import… turns the panel area into the Import view until it
 * is closed. One per panel; the panel stays as it is underneath.
 */
class PaneroImportPanel : public QObject
{
    Q_OBJECT
public:
    /// The notice goes on top of @p layout, the panel's client area; @p
    /// content (the view and its splitter) is hidden while Import shows.
    PaneroImportPanel(QWidget *area, QVBoxLayout *layout, QWidget *content);

    /// The panel's folder changed.
    void setUrl(const QUrl &url);
    /// Opens Import for the device the panel shows; false when it shows none.
    bool open();
    bool isOpen() const;
    void close();

Q_SIGNALS:
    /// The panel should go to @p url (Show after an import).
    void showFolder(const QUrl &url);
    /// The Import view closed: the panel's view gets the keys again.
    void closed();

private:
    void scanned();
    QStringList mounts(const QUrl &url) const;

    QWidget *m_area;
    QVBoxLayout *m_layout;
    QPointer<QWidget> m_content;
    QWidget *m_noticeBox;
    PaneroPanelNotice *m_notice;
    QUrl m_device; ///< the device the panel is on; empty: none
    QPointer<PaneroImportScan> m_scan;
    QPointer<PaneroImportView> m_view;
    QMetaObject::Connection m_focusGuard;
};

#endif // PANEROIMPORTPANEL_H
