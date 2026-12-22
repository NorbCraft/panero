/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROFULLSCREEN_H
#define PANEROFULLSCREEN_H

#include <QList>
#include <QObject>
#include <QPointer>

class QTimer;
class QWidget;

/**
 * Full screen's floating controls (tool kit, TOOLS-SPEC §1.1, M4): while
 * active, the controls appear when the mouse moves over the content and
 * hide, with the cursor, after 2 s without movement, unless the mouse is
 * on one of them or a menu is open. Where the controls sit is the tool's
 * own business (controlsShownChanged).
 */
class PaneroFullScreen : public QObject
{
    Q_OBJECT

public:
    /// @p content is the widget whose mouse movement shows the controls (a viewport).
    PaneroFullScreen(QWidget *content, QObject *parent);
    void setControls(const QList<QWidget *> &controls);
    /// While the mouse is over @p widget (for example the strip), the controls stay.
    void keepShownOver(QWidget *widget);
    /// Entering full screen: the content follows the mouse; the tool then
    /// calls showControls(true). Leaving: the controls hide and the cursor returns.
    void setActive(bool active);
    bool isActive() const
    {
        return m_active;
    }
    bool controlsShown() const
    {
        return m_shown;
    }
    void showControls(bool shown);

Q_SIGNALS:
    void controlsShownChanged(bool shown);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QWidget *m_content;
    QList<QPointer<QWidget>> m_controls;
    QList<QPointer<QWidget>> m_keepShown;
    QTimer *m_timer;
    bool m_active = false;
    bool m_shown = true;
};

#endif // PANEROFULLSCREEN_H
