/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROVIEWERCHROME_H
#define PANEROVIEWERCHROME_H

#include <QTimer>
#include <QWidget>

#include <functional>

class QLabel;
class QToolButton;

/// A rounded, slightly translucent panel in the theme's window colour for
/// controls over the photo; readable in light and dark themes and over black.
class PaneroFloatingPanel : public QWidget
{
public:
    explicit PaneroFloatingPanel(QWidget *parent, int radius = 10);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    int m_radius;
};

/**
 * Short messages over the bottom of the photo, since the header bar layout
 * has no status bar (D-037): what was saved or copied, with an optional
 * action such as Undo. A message is shown only after the work it reports
 * has finished.
 */
class PaneroViewerNotice : public PaneroFloatingPanel
{
public:
    /// Floats over @p area, a sibling in the same parent widget.
    PaneroViewerNotice(QWidget *area, QWidget *parent);
    void showMessage(const QString &text, const QString &actionText = QString(), const std::function<void()> &action = {});
    /// Work in progress; appears only if it takes longer than a moment and
    /// stays until replaced or dismissed.
    void showBusy(const QString &text);
    void dismiss();
    /// Space kept free at the bottom of the area (for example for a strip).
    void setBottomMargin(int margin);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void place();
    void present(const QString &text, const QString &actionText, int timeout);
    QWidget *m_area;
    QLabel *m_text;
    QToolButton *m_action;
    QTimer m_hide;
    QTimer m_delay;
    QString m_busyText;
    std::function<void()> m_callback;
    int m_bottomMargin = 0;
};

#endif // PANEROVIEWERCHROME_H
