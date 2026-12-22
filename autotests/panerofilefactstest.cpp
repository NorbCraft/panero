/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerofilefacts.h"

#include <QDataStream>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QPdfWriter>
#include <QTemporaryDir>
#include <QTest>

class PaneroFileFactsTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    /// @p seconds of silence, 8 kHz mono 16 bit
    static bool writeWav(const QString &path, int seconds)
    {
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly))
            return false;
        const quint32 rate = 8000;
        const quint32 bytes = rate * 2 * quint32(seconds);
        QDataStream out(&file);
        out.setByteOrder(QDataStream::LittleEndian);
        out.writeRawData("RIFF", 4);
        out << quint32(36 + bytes);
        out.writeRawData("WAVEfmt ", 8);
        out << quint32(16) << quint16(1) << quint16(1) << rate << quint32(rate * 2) << quint16(2) << quint16(16);
        out.writeRawData("data", 4);
        out << bytes;
        const QByteArray silence(int(bytes), '\0');
        out.writeRawData(silence.constData(), silence.size());
        return out.status() == QDataStream::Ok;
    }

private Q_SLOTS:
    void texts()
    {
        PaneroFileFacts::Facts facts;
        QCOMPARE(PaneroFileFacts::dimensionsText(facts), QString());
        facts.width = 4000;
        facts.height = 3000;
        QCOMPARE(PaneroFileFacts::dimensionsText(facts), QStringLiteral("4000 × 3000"));
        QCOMPARE(PaneroFileFacts::durationText(0), QString());
        QCOMPARE(PaneroFileFacts::durationText(0.4), QStringLiteral("0:01"));
        QCOMPARE(PaneroFileFacts::durationText(205), QStringLiteral("3:25"));
        QCOMPARE(PaneroFileFacts::durationText(3723), QStringLiteral("1:02:03"));
    }

    void camera()
    {
        QCOMPARE(PaneroFileFacts::cameraName(QStringLiteral("Canon"), QStringLiteral("Canon EOS R6")), QStringLiteral("Canon EOS R6"));
        QCOMPARE(PaneroFileFacts::cameraName(QStringLiteral("NIKON CORPORATION"), QStringLiteral("NIKON D750")), QStringLiteral("NIKON D750"));
        QCOMPARE(PaneroFileFacts::cameraName(QStringLiteral("Apple"), QStringLiteral("iPhone 12")), QStringLiteral("Apple iPhone 12"));
        QCOMPARE(PaneroFileFacts::cameraName(QStringLiteral("SONY "), QString()), QStringLiteral("SONY"));
        QCOMPARE(PaneroFileFacts::cameraName(QString(), QString()), QString());
    }

    void kinds()
    {
        if (!PaneroFileFacts::available())
            QSKIP("built without KFileMetaData");
        QVERIFY(PaneroFileFacts::mayHaveFacts(QStringLiteral("/x/a.jpg")));
        QVERIFY(PaneroFileFacts::mayHaveFacts(QStringLiteral("/x/a.pdf")));
        QVERIFY(PaneroFileFacts::mayHaveFacts(QStringLiteral("/x/a.mp3")));
        QVERIFY(PaneroFileFacts::mayHaveFacts(QStringLiteral("/x/a.mkv")));
        QVERIFY(PaneroFileFacts::mayHaveFacts(QStringLiteral("/x/a.odt")));
        QVERIFY(!PaneroFileFacts::mayHaveFacts(QStringLiteral("/x/a.txt")));
        QVERIFY(!PaneroFileFacts::mayHaveFacts(QStringLiteral("/x/a.zip")));
    }

    void readsFiles()
    {
        if (!PaneroFileFacts::available())
            QSKIP("built without KFileMetaData");
        // the package build's container has the library but not its extractor plugins
        if (!PaneroFileFacts::canRead(QStringLiteral("image/png")) || !PaneroFileFacts::canRead(QStringLiteral("application/pdf")))
            QSKIP("KFileMetaData's extractors are not installed (libkf5filemetadata-bin)");
        QVERIFY(m_dir.isValid());
        // a picture
        const QString png = m_dir.filePath(QStringLiteral("pic.png"));
        QImage image(320, 240, QImage::Format_RGB32);
        image.fill(Qt::darkCyan);
        QVERIFY(image.save(png));
        const PaneroFileFacts::Facts picture = PaneroFileFacts::read(png, QFile(png).size(), 1);
        QCOMPARE(picture.width, 320);
        QCOMPARE(picture.height, 240);
        // a PDF of two pages
        const QString pdf = m_dir.filePath(QStringLiteral("two.pdf"));
        {
            QPdfWriter writer(pdf);
            QPainter painter(&writer);
            painter.drawText(100, 100, QStringLiteral("one"));
            writer.newPage();
            painter.drawText(100, 100, QStringLiteral("two"));
        }
        QCOMPARE(PaneroFileFacts::read(pdf, QFile(pdf).size(), 1).pages, 2);
        // its text, for the search inside documents (FM-2)
        const QString text = PaneroFileFacts::documentText(pdf);
        QVERIFY2(text.contains(QLatin1String("one")) && text.contains(QLatin1String("two")), qPrintable(text));
        QVERIFY(PaneroFileFacts::documentText(m_dir.filePath(QStringLiteral("nothing.pdf"))).isEmpty());
        // sound of three seconds
        const QString wav = m_dir.filePath(QStringLiteral("quiet.wav"));
        QVERIFY(writeWav(wav, 3));
        QCOMPARE(qRound(PaneroFileFacts::read(wav, QFile(wav).size(), 1).duration), 3);
    }

    void cachedByPathSizeAndTime()
    {
        if (!PaneroFileFacts::available())
            QSKIP("built without KFileMetaData");
        if (!PaneroFileFacts::canRead(QStringLiteral("image/png")))
            QSKIP("KFileMetaData's extractors are not installed (libkf5filemetadata-bin)");
        const QString png = m_dir.filePath(QStringLiteral("cached.png"));
        QImage image(64, 48, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(png));
        const qint64 size = QFile(png).size();
        QCOMPARE(PaneroFileFacts::read(png, size, 7).width, 64);
        // a new picture under the same name: the same size and time give the remembered facts,
        // another time reads it again
        QImage bigger(64, 49, QImage::Format_RGB32);
        bigger.fill(Qt::red);
        QVERIFY(bigger.save(png));
        QCOMPARE(PaneroFileFacts::read(png, size, 7).height, 48);
        QCOMPARE(PaneroFileFacts::read(png, QFile(png).size(), 8).height, 49);
    }
};

QTEST_MAIN(PaneroFileFactsTest)

#include "panerofilefactstest.moc"
