/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROIMAGEVIEWER_H
#define PANEROIMAGEVIEWER_H

#include "paneroimagedecoder.h"

#include <QMainWindow>
#include <QStringList>

class PaneroImageCanvas;
class PaneroThumbStrip;
class QAction;
class QLabel;
class QStackedWidget;
class QToolBar;
class QToolButton;

class PaneroImageViewer : public QMainWindow
{
    Q_OBJECT

public:
    static bool supportsPath(const QString &path);
    explicit PaneroImageViewer(const QStringList &paths, int current);
    void showViewer();

Q_SIGNALS:
    void finished(const QStringList &paths, int current);

protected:
    void closeEvent(QCloseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void openPhoto(int row, bool allowSlowRead = false);
    void browse(int step, bool wrap = false);
    void display(const PaneroImageFrame &frame);
    void updateStatus();
    void toggleFullScreen();
    void positionExitControl();
    void loadRemotePhoto();

    const QStringList m_paths;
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
    QSize m_originalSize;
    QSize m_loadedSize;
    bool m_waiting = false;
    bool m_allowSlowRead = false;
    bool m_requestedFull = false;
};

#endif // PANEROIMAGEVIEWER_H
