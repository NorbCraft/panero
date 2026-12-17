/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMPORTVIEW_H
#define PANEROIMPORTVIEW_H

#include "paneroimportscan.h"

#include <QHash>
#include <QPixmap>
#include <QPointer>
#include <QSet>
#include <QWidget>

class KFileItem;
class QCheckBox;
class QLabel;
class QListView;
class QPushButton;
class QStackedWidget;
class QStandardItemModel;
class QTimer;
class QToolButton;
class PaneroHeaderButton;
class PaneroPanelNotice;
namespace KIO
{
class PreviewJob;
}

/**
 * The Import view (PH-2, TOOLS-SPEC §4.1): a mode of the panel area that
 * shows a device's photos and videos, the newest first, with the new ones
 * ticked and those imported before dimmed ("Imported"). Below: where they go
 * (Pictures/YYYY-MM, "Change…") and "Delete from the device after
 * importing". Import starts PaneroImportRun; the view stays and shows the
 * result.
 */
class PaneroImportView : public QWidget
{
    Q_OBJECT
public:
    PaneroImportView(const QUrl &device, QWidget *parent);
    ~PaneroImportView() override;

    QUrl device() const
    {
        return m_device;
    }
    /// Lists the device again (after an import elsewhere, or a new look).
    void rescan();
    /// Shows what @p scan found (the panel's notice already looked).
    void useScan(const PaneroImportScan *scan);

Q_SIGNALS:
    void closeRequested();
    /// Show the imported files in the panel.
    void showFolder(const QUrl &url);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void scanned(const PaneroImportScan *scan);
    void fill();
    void updateSelection();
    void selectNew();
    void selectAll(bool on);
    void changeDestination();
    void updateDestination();
    void startImport();
    void imported(const QVector<int> &copied, int deleted, int written, bool cancelled, const QString &firstFile);
    void requestPreviews();
    void gotPreview(const KFileItem &item, const QPixmap &preview);
    QString destination() const;

    const QUrl m_device;
    const QString m_deviceName;
    PaneroImportScan *m_scan = nullptr;
    QVector<PaneroImportItem> m_items;
    QStackedWidget *m_pages;
    QLabel *m_status; ///< looking / nothing found
    QListView *m_list;
    QStandardItemModel *m_model;
    QLabel *m_title;
    QLabel *m_selection;
    PaneroHeaderButton *m_importButton;
    QAction *m_import;
    QLabel *m_destination;
    QPushButton *m_change;
    QCheckBox *m_deleteAfter;
    PaneroPanelNotice *m_notice;
    QString m_destinationRoot; ///< empty: Pictures
    bool m_running = false;
    QTimer *m_previewTimer;
    QPointer<KIO::PreviewJob> m_previews;
    QSet<int> m_previewAsked;
    QHash<int, QPixmap> m_previewOf; ///< the thumbnails, to dim them once imported
};

#endif // PANEROIMPORTVIEW_H
