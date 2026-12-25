/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROVIEWSWITCH_H
#define PANEROVIEWSWITCH_H

#include <QFrame>

class QToolButton;

/**
 * "Details | Thumbnails": two buttons in one frame, the view in use is marked. A click
 * anywhere in it changes to the other view. The toolbar of the main window and the Open
 * and Save dialog have the same one (owner, 0.12.0~dev.3).
 */
class PaneroViewSwitch : public QFrame
{
    Q_OBJECT
public:
    explicit PaneroViewSwitch(QWidget *parent);

    QToolButton *details() const { return m_details; }
    QToolButton *thumbnails() const { return m_thumbnails; }
    /// Marks the view in use; emits nothing.
    void setThumbnails(bool on);
    /// Both halves equally big (after a change of icons or texts).
    void makeEqual();

Q_SIGNALS:
    void clicked();

private:
    QToolButton *m_details;
    QToolButton *m_thumbnails;
    bool m_on = false;
};

#endif // PANEROVIEWSWITCH_H
