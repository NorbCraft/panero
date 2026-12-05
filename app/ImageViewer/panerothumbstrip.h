/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROTHUMBSTRIP_H
#define PANEROTHUMBSTRIP_H

#include <QHash>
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
    /// Print mode (D-052, D-053 S4): the badges show which photos are in the
    /// print (+ to add, ✓ added, green ✓ cropped; markRequested toggles) and
    /// their copies; the viewer's marks come back with setMarks when it ends.
    void setPrintMode(bool on, const QSet<QString> &included = {}, const QHash<QString, int> &copies = {},
                      const QSet<QString> &cropped = {});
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
    QSet<QString> m_marks;
    bool m_print = false;
};

#endif // PANEROTHUMBSTRIP_H
