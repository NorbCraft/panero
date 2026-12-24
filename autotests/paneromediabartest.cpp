/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// The bar below a film: its sound button says "scroll to change" only where the wheel
// changes the volume (review 7-17).

#include "../app/ToolKit/paneromediabar.h"

#include <QAction>
#include <QApplication>
#include <QTest>
#include <QToolButton>
#include <QWheelEvent>

class PaneroMediaBarTest : public QObject
{
    Q_OBJECT

private:
    static bool wheel(QWidget *widget)
    {
        QWheelEvent event(QPointF(5, 5), widget->mapToGlobal(QPoint(5, 5)), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        event.ignore();
        QApplication::sendEvent(widget, &event);
        return event.isAccepted();
    }

private Q_SLOTS:
    void theTipIsTrue()
    {
        PaneroMediaBar quickView;
        quickView.setVolume(70);
        QVERIFY(!quickView.muteButton()->defaultAction()->toolTip().contains(QLatin1String("scroll")));
        QVERIFY(quickView.muteButton()->defaultAction()->toolTip().contains(QLatin1String("Mute (M)")));

        PaneroMediaBar player;
        int volume = 70;
        connect(&player, &PaneroMediaBar::volumeStepRequested, this, [&volume, &player](int step) {
            volume += step;
            player.setVolume(volume);
        });
        player.setVolume(volume);
        QVERIFY(player.muteButton()->defaultAction()->toolTip().contains(QLatin1String("volume 70% (scroll to change)")));
        wheel(player.muteButton());
        QCOMPARE(volume, 75);
    }
};

QTEST_MAIN(PaneroMediaBarTest)
#include "paneromediabartest.moc"
