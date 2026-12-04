/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTHUMBSTRIP_H
#define PANEROTHUMBSTRIP_H

#include <QImage>
#include <QListView>
#include <QSet>

class PaneroThumbStrip : public QListView
{
    Q_OBJECT

public:
    explicit PaneroThumbStrip(const QStringList &paths, QWidget *parent = nullptr);
    /// Thumbnails already made are kept (for example after a delete).
    void setPhotos(const QStringList &paths);
    /// The photo at @p path changed on disk: its thumbnail is made again.
    void refreshPhoto(const QString &path);
    void setCurrentPhoto(int row);
    void setMarks(const QSet<QString> &marks);
    /// A decoded photo that has no thumbnail yet gives it one (D-046, cloud photos).
    void offerThumbnail(const QString &path, const QImage &image);

Q_SIGNALS:
    void photoChosen(int row);
    void markRequested(int row);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    int checkboxAt(const QPoint &point) const;
    int m_markPressed = -1;
};

#endif // PANEROTHUMBSTRIP_H
