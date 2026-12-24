/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/ToolKit/panerostrip.h"

#include <QAbstractItemModel>
#include <QIcon>
#include <QTest>
#include <QTimer>

/// The strip of thumbnails under a photo, a PDF or a video.
class PaneroStripTest : public QObject
{
    Q_OBJECT

private:
    class Provider : public PaneroStripProvider
    {
    public:
        void requestThumbnail(const QString &key, QObject *context, const std::function<void(const QImage &)> &done) override
        {
            asked << key;
            QTimer::singleShot(1, context, [done]() {
                QImage image(32, 32, QImage::Format_RGB32);
                image.fill(Qt::red);
                done(image);
            });
        }
        QIcon placeholder(const QString &) const override
        {
            return QIcon();
        }
        QString toolTip(const QString &key) const override
        {
            return key;
        }
        QStringList asked;
    };

private Q_SLOTS:
    /// On a wide screen every thumbnail that shows is read, not only the first 24 (review 5-14).
    void fillsAWideWindow()
    {
        QStringList keys;
        for (int i = 0; i < 300; ++i)
            keys << QStringLiteral("photo%1").arg(i);
        auto *provider = new Provider;
        PaneroStrip strip(provider, keys);
        strip.resize(3840, strip.sizeHint().height());
        strip.show();
        QVERIFY(QTest::qWaitForWindowExposed(&strip));
        const auto missing = [&strip]() {
            int count = 0;
            for (int row = 0; row < strip.model()->rowCount(); ++row) {
                const QModelIndex index = strip.model()->index(row, 0);
                if (strip.viewport()->rect().intersects(strip.visualRect(index)))
                    count += index.data(Qt::DecorationRole).userType() == QMetaType::QPixmap ? 0 : 1;
            }
            return count;
        };
        // (asking for the picture here would ask for the thumbnail too: look once, at the end)
        int before = -1;
        while (before != provider->asked.size()) {
            before = provider->asked.size();
            QTest::qWait(300);
        }
        QVERIFY2(before > 35, qPrintable(QString::number(before)));
        QCOMPARE(missing(), 0);
        // those far away are left alone
        QVERIFY2(before < 80, qPrintable(QString::number(before)));
        QCOMPARE(provider->asked.size(), before);
    }
};

QTEST_MAIN(PaneroStripTest)

#include "panerostriptest.moc"
