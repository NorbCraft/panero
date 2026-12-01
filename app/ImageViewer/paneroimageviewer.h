/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMAGEVIEWER_H
#define PANEROIMAGEVIEWER_H

#include "paneroimagedecoder.h"

#include <QMainWindow>
#include <QSet>
#include <QStringList>

class PaneroImageCanvas;
class PaneroThumbStrip;
class QAction;
class QLabel;
class QStackedWidget;
class QToolBar;
class QToolButton;
class QTimer;

class PaneroImageViewer : public QMainWindow
{
    Q_OBJECT

public:
    static bool supportsPath(const QString &path);
    explicit PaneroImageViewer(const QStringList &paths, int current);
    void showViewer();
    void enableShowInManager();
    void setMarkedPhotos(const QSet<QString> &marks);
    const QSet<QString> &markedPhotos() const { return m_marked; }
    void finishDelete(const QString &path, bool removed);

Q_SIGNALS:
    void finished(const QStringList &paths, int current);
    void markChanged(const QString &path, bool marked);
    void deleteRequested(const QString &path);
    void showInManager(const QString &path, const QSet<QString> &marks);

protected:
    void closeEvent(QCloseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void openPhoto(int row, bool allowSlowRead = false, int page = 0);
    void browse(int step, bool wrap = false);
    void display(const PaneroImageFrame &frame);
    void updateStatus();
    void toggleFullScreen();
    void positionExitControl();
    void loadRemotePhoto();
    void advanceAnimation();
    void toggleMark(int row);
    void updateFileActions();

    QStringList m_paths;
    QSet<QString> m_marked;
    QString m_pendingDelete;
    int m_current;
    PaneroImageDecoder m_decoder;
    PaneroImageCanvas *m_canvas = nullptr;
    PaneroThumbStrip *m_strip = nullptr;
    QStackedWidget *m_pages = nullptr;
    QWidget *m_messagePage = nullptr;
    QLabel *m_message = nullptr;
    QToolBar *m_toolbar = nullptr;
    QToolButton *m_load = nullptr;
    QToolButton *m_exitFullScreen = nullptr;
    QAction *m_previous = nullptr;
    QAction *m_next = nullptr;
    QAction *m_thumbnails = nullptr;
    QAction *m_mark = nullptr;
    QAction *m_delete = nullptr;
    QAction *m_info = nullptr;
    QToolButton *m_previousPage = nullptr;
    QToolButton *m_nextPage = nullptr;
    QLabel *m_pageLabel = nullptr;
    QTimer *m_animationTimer = nullptr;
    QVector<QPair<QImage, int>> m_animation;
    int m_animationFrame = 0;
    int m_loopsLeft = 0;
    int m_page = 0;
    QSize m_originalSize;
    QSize m_loadedSize;
    bool m_waiting = false;
    bool m_allowSlowRead = false;
    bool m_requestedFull = false;
};

#endif // PANEROIMAGEVIEWER_H
