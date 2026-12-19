/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PANEROWHEELSTEPS_H
#define PANEROWHEELSTEPS_H

#include <QPoint>
#include <QWheelEvent>

/**
 * The wheel and the touchpad browse Photos one item at a time: a wheel notch is
 * one step; a touchpad gesture is one step once it has moved far enough, and its
 * momentum adds nothing. The photo and the video page use the same steps, so the
 * wheel goes on past a video (owner, 0.8.0~dev.2).
 */
class PaneroWheelSteps
{
public:
    /// +1 for the next item, -1 for the previous one, 0 for none (yet).
    int take(const QWheelEvent *event)
    {
        int delta = event->angleDelta().y() != 0 ? event->angleDelta().y() : event->angleDelta().x();
        if (event->phase() != Qt::NoScrollPhase) {
            if (event->phase() == Qt::ScrollBegin || event->phase() == Qt::ScrollEnd) {
                m_gesture = {};
                m_browsed = false;
            }
            if (event->phase() == Qt::ScrollMomentum || event->phase() == Qt::ScrollEnd || m_browsed)
                return 0;
            m_gesture += event->pixelDelta().isNull() ? event->angleDelta() : event->pixelDelta();
            delta = qAbs(m_gesture.x()) > qAbs(m_gesture.y()) ? m_gesture.x() : m_gesture.y();
            if (qAbs(delta) < 48)
                delta = 0;
            m_browsed = delta != 0;
        }
        return delta > 0 ? -1 : delta < 0 ? 1 : 0;
    }

private:
    QPoint m_gesture;
    bool m_browsed = false;
};

#endif // PANEROWHEELSTEPS_H
