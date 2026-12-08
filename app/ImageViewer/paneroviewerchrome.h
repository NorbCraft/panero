/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROVIEWERCHROME_H
#define PANEROVIEWERCHROME_H

#include <QTimer>
#include <QToolButton>
#include <QWidget>

#include <functional>

class QLabel;
class QToolBar;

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

/// A flat button for floating controls: no frame, a rounded highlight on
/// hover and press (a circle when @p radius is at least half its height).
class PaneroFlatButton : public QToolButton
{
public:
    PaneroFlatButton(QAction *action, QWidget *parent, int iconSize = 20, int radius = 6);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    int m_radius;
};

/**
 * A header bar button drawn in one piece (owner, V3.1 test): Edit with the
 * accent colour, or Zoom and Print with a menu chevron inside the button. Both
 * follow the bar's icon size and text position, so every button of the bar
 * has the same height. Without icons the button shows its text, because
 * Edit is the main command and the zoom level is the information.
 */
class PaneroHeaderButton : public QToolButton
{
public:
    enum class Kind { Accent, Menu };
    PaneroHeaderButton(Kind kind, QWidget *parent);
    /// Follows @p bar's icon size and text position from now on.
    void follow(QToolBar *bar);
    /// Applies a text position; icons-only shows the text.
    void applyStyle(Qt::ToolButtonStyle style);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    Kind m_kind;
};

/// An icon that always gives a pixmap of the requested size (smaller theme
/// sizes are centred), so labels under icons line up in the header bar.
QIcon paneroUniformIcon(const QIcon &icon);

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
