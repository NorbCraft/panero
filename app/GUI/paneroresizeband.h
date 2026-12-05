/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANERORESIZEBAND_H
#define PANERORESIZEBAND_H

#include <QObject>

/**
 * Easy window edges on GNOME Wayland (D-053 T1).
 *
 * GNOME gives Wayland windows no title bar, so Qt draws QGnomePlatform's,
 * whose resize border is one pixel wide. This application-wide filter adds
 * an 8 px band inside the left, right and bottom edges of every resizable
 * window (22 px at the corners): the pointer shows the resize arrows there
 * and a press hands the resize to GNOME (QWindow::startSystemResize), as
 * the edge of a GNOME window does. Over a scroll bar the band is 3 px, so
 * the scroll bar stays usable.
 */
class PaneroResizeBand : public QObject
{
    Q_OBJECT
public:
    /// Installs the filter when Panero is a Wayland window with GNOME's title
    /// bar (or PANERO_RESIZE_BAND=1, for tests). Call after QApplication.
    static void install();
    /// The edges @p x, @p y lie on in a window of @p width × @p height
    /// (0 when none); @p band is the band's width. For the unit test.
    static int edgesAt(double x, double y, int width, int height, int band);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    explicit PaneroResizeBand(QObject *parent);
    /// @p shape: a Qt::CursorShape, or -1 for none.
    void setCursor(int shape);

    int m_cursor = -1;
};

#endif
