/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMAGESIMILARMODE_H
#define PANEROIMAGESIMILARMODE_H

#include "paneroimagesimilar.h"

#include <QFutureWatcher>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QSet>
#include <QStringList>

class PaneroModeBar;
class QAction;
class QDockWidget;
class QLabel;
class QMainWindow;
class QPushButton;
class QToolButton;
class QVBoxLayout;
class QWidget;

/**
 * Similar Photos (PH-8, TOOLS-SPEC §4.3), a mode of Photos like Convert:
 * the photos of the folder are read on workers (local folders only), the
 * ones taken within seconds of each other with the same view are grouped
 * in the panel on the right, the sharpest of each group starred. "Keep the
 * Best" marks the others of a group (or of every group); the header's main
 * button moves the marked photos to the Trash, and Undo brings them back.
 * A thumbnail shows its photo.
 */
class PaneroSimilarMode : public QObject
{
    Q_OBJECT
public:
    explicit PaneroSimilarMode(QMainWindow *window);
    ~PaneroSimilarMode() override;

    /// Looks at @p photos (the folder's, in the strip's order).
    void begin(const QStringList &photos);
    void end();
    bool active() const
    {
        return m_active;
    }
    /// The marks changed: the panel and the main button follow.
    void setMarks(const QSet<QString> &marks);
    /// Photos left the folder (trashed): they leave their groups.
    void removePhotos(const QStringList &paths);

Q_SIGNALS:
    void leaveRequested();
    void showRequested(const QString &path);
    /// Mark @p mark and unmark @p unmark (Keep the Best).
    void markRequested(const QStringList &mark, const QStringList &unmark);
    /// Move @p paths, the marked photos of the groups shown here, to the Trash.
    void trashRequested(const QStringList &paths);

private:
    struct Analysed {
        PaneroImageSimilar::Photo photo;
        QImage thumbnail;
    };
    static Analysed analyse(const QString &path);
    void analysed();
    void fill();
    void keepBest(const QVector<QVector<int>> &groups);
    /// The marked photos of the groups: photos marked elsewhere are not this mode's business.
    QStringList markedHere() const;
    void updateMarks();

    QMainWindow *m_window;
    PaneroModeBar *m_bar = nullptr;
    QLabel *m_title = nullptr;
    QAction *m_trash = nullptr;
    QWidget *m_trashButton = nullptr;
    QDockWidget *m_dock = nullptr;
    QLabel *m_status = nullptr;
    QWidget *m_groupsBox = nullptr;
    QVBoxLayout *m_groupsLayout = nullptr;
    QPushButton *m_keepAll = nullptr;
    QFutureWatcher<Analysed> m_watcher;
    QVector<PaneroImageSimilar::Photo> m_photos;
    QHash<QString, QImage> m_thumbnails;
    QVector<QVector<int>> m_groups;
    QHash<QString, QToolButton *> m_buttons;
    QSet<QString> m_marks;
    int m_skipped = 0; ///< photos in network or cloud folders
    int m_total = 0;
    bool m_active = false;
};

#endif // PANEROIMAGESIMILARMODE_H
