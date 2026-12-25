/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROFOLDERTILES_H
#define PANEROFOLDERTILES_H

#include <QHash>
#include <QListView>
#include <QPixmap>
#include <QPointer>

class PaneroFolderList;
class QTimer;
namespace KIO
{
class PreviewJob;
}

/**
 * The thumbnails view of Panero's file chooser, with the look and the sizes of the
 * panels' Thumbnails view. The pictures come from the desktop's thumbnail programs
 * (KIO::PreviewJob: processes of their own, and the cache every file manager shares),
 * only for the files on the screen. On a cloud drive only pictures up to 32 MiB are
 * read, as in the panels (D-030); on phones and network drives the icons stay.
 */
class PaneroFolderTiles : public QListView
{
    Q_OBJECT
public:
    explicit PaneroFolderTiles(PaneroFolderList *files, QWidget *parent = nullptr);
    ~PaneroFolderTiles() override;

    static constexpr int DefaultSize = 96;
    void setThumbnailSize(int size);
    int thumbnailSize() const { return iconSize().width(); }
    /// The next size up (1) or down (-1); false when there is none.
    bool zoom(int direction);

    /// The file's picture; null while there is none.
    QPixmap thumbnail(const QString &name) const;

protected:
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    struct Thumbnail {
        qint64 modified;
        qint64 size;
        QPixmap picture; ///< null: there is none for this file
    };
    void later(); ///< asks for the pictures on the screen once the view rests
    void request();
    void stop();
    void keep(const QString &name, const QPixmap &picture);

    PaneroFolderList *m_files;
    QString m_folder;
    QHash<QString, Thumbnail> m_thumbnails;
    QPointer<KIO::PreviewJob> m_job;
    QTimer *m_rest;
};

#endif // PANEROFOLDERTILES_H
