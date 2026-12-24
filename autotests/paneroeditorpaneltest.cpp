/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Photos' editor panel: Auto Light measures on a worker, and its answer is only for the
// photo it was asked for (review 5-19).

#include "paneroeditorpanel.h"
#include "paneroeditsession.h"

#include <QStandardPaths>
#include <QTest>
#include <QToolButton>

class PaneroEditorPanelTest : public QObject
{
    Q_OBJECT

private:
    static QImage dark(int light)
    {
        QImage image(512, 400, QImage::Format_RGB32);
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
                image.setPixel(x, y, qRgb(light + x % 40, light + y % 40, light));
        return image;
    }

    static QToolButton *autoLight(PaneroEditorPanel &panel)
    {
        for (QToolButton *button : panel.findChildren<QToolButton *>())
            if (button->text() == QLatin1String("Auto Light"))
                return button;
        return nullptr;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void autoLightChangesThePhoto()
    {
        PaneroEditSession session;
        PaneroEditorPanel panel(&session, nullptr);
        panel.start(QSize(512, 400));
        panel.setAutoSource(dark(10));
        QToolButton *button = autoLight(panel);
        QVERIFY(button);
        button->click();
        QVERIFY(!button->isEnabled());
        QTRY_VERIFY(button->isEnabled());
        QVERIFY(panel.dirty());
    }

    void theAnswerIsNotForTheNextPhoto()
    {
        PaneroEditSession session;
        PaneroEditorPanel panel(&session, nullptr);
        panel.start(QSize(512, 400));
        panel.setAutoSource(dark(10));
        QToolButton *button = autoLight(panel);
        button->click();
        // → before the answer: the next photo is edited
        panel.start(QSize(512, 400));
        panel.setAutoSource(dark(120));
        QTRY_VERIFY(button->isEnabled());
        QVERIFY(!panel.dirty());
        // and it can be asked for
        button->click();
        QTRY_VERIFY(button->isEnabled());
        QVERIFY(panel.dirty());
    }
};

QTEST_MAIN(PaneroEditorPanelTest)
#include "paneroeditorpaneltest.moc"
