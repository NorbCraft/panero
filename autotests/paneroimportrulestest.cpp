/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "../app/PhotoImport/paneroimportrules.h"

#include <QTemporaryDir>
#include <QtTest>

/// Import (PH-2): which files are photos, the device, the month folder,
/// free names and the record of what was imported.
class PaneroImportRulesTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void kinds();
    void devices();
    void months();
    void freeNames();
    void record();
};

void PaneroImportRulesTest::kinds()
{
    using PaneroImportRules::Kind;
    QCOMPARE(PaneroImportRules::kindOf(QStringLiteral("IMG_0001.JPG")), Kind::Photo);
    QCOMPARE(PaneroImportRules::kindOf(QStringLiteral("IMG_0001.heic")), Kind::Photo);
    QCOMPARE(PaneroImportRules::kindOf(QStringLiteral("DSC_1.NEF")), Kind::Photo);
    QCOMPARE(PaneroImportRules::kindOf(QStringLiteral("VID_2026.mp4")), Kind::Video);
    QCOMPARE(PaneroImportRules::kindOf(QStringLiteral("IMG_0001.MOV")), Kind::Video);
    QCOMPARE(PaneroImportRules::kindOf(QStringLiteral("notes.txt")), Kind::None);
    QCOMPARE(PaneroImportRules::kindOf(QStringLiteral(".thumbdata4")), Kind::None);
    QCOMPARE(PaneroImportRules::kindOf(QStringLiteral(".trashed-1700000000-IMG_1.jpg")), Kind::None);
}

void PaneroImportRulesTest::devices()
{
    const QStringList mounts{QStringLiteral("/"), QStringLiteral("/media/me/CARD"), QStringLiteral("/home")};
    // a phone through gvfs
    QCOMPARE(PaneroImportRules::deviceRoot(QUrl::fromLocalFile(QStringLiteral("/run/user/1000/gvfs/mtp:host=Google_Pixel_7_X/Internal shared storage/DCIM")),
                                           mounts),
             QUrl::fromLocalFile(QStringLiteral("/run/user/1000/gvfs/mtp:host=Google_Pixel_7_X")));
    // a card
    QCOMPARE(PaneroImportRules::deviceRoot(QUrl::fromLocalFile(QStringLiteral("/media/me/CARD/DCIM/100CANON")), mounts),
             QUrl::fromLocalFile(QStringLiteral("/media/me/CARD")));
    QCOMPARE(PaneroImportRules::deviceRoot(QUrl::fromLocalFile(QStringLiteral("/media/me/CARD")), mounts), QUrl::fromLocalFile(QStringLiteral("/media/me/CARD")));
    // the home folder is not a device; "/" never is
    QCOMPARE(PaneroImportRules::deviceRoot(QUrl::fromLocalFile(QStringLiteral("/home/me/Pictures")), QStringList{QStringLiteral("/")}), QUrl());
    // KIO's phones
    QCOMPARE(PaneroImportRules::deviceRoot(QUrl(QStringLiteral("mtp:/Pixel 7/Internal shared storage/DCIM")), mounts), QUrl(QStringLiteral("mtp:/Pixel 7")));
    QCOMPARE(PaneroImportRules::deviceRoot(QUrl(QStringLiteral("smb://nas/photos")), mounts), QUrl());
    // names for texts
    QCOMPARE(PaneroImportRules::deviceName(QUrl::fromLocalFile(QStringLiteral("/run/user/1000/gvfs/mtp:host=vivo_V2515_10AD0B1C2D3E"))),
             QStringLiteral("vivo V2515"));
    QCOMPARE(PaneroImportRules::deviceName(QUrl::fromLocalFile(QStringLiteral("/run/user/1000/gvfs/gphoto2:host=Canon_Inc._Canon_Digital_Camera"))),
             QStringLiteral("Canon Inc. Canon Digital Camera"));
    QCOMPARE(PaneroImportRules::deviceName(QUrl::fromLocalFile(QStringLiteral("/media/me/EOS_DIGITAL"))), QStringLiteral("EOS_DIGITAL"));
    QCOMPARE(PaneroImportRules::deviceName(QUrl(QStringLiteral("mtp:/Pixel 7"))), QStringLiteral("Pixel 7"));
    QCOMPARE(PaneroImportRules::removableMounts({QStringLiteral("/"), QStringLiteral("/home"), QStringLiteral("/media/me/CARD"),
                                                 QStringLiteral("/run/media/me/SD"), QStringLiteral("/boot/efi")}),
             (QStringList{QStringLiteral("/media/me/CARD"), QStringLiteral("/run/media/me/SD")}));
}

void PaneroImportRulesTest::months()
{
    QCOMPARE(PaneroImportRules::monthFolder(QDateTime(QDate(2026, 3, 9), QTime(10, 0))), QStringLiteral("2026-03"));
    QCOMPARE(PaneroImportRules::monthFolder(QDateTime()), QString());
}

void PaneroImportRulesTest::freeNames()
{
    QSet<QString> taken{QStringLiteral("IMG_1.jpg"), QStringLiteral("IMG_1 (2).jpg"), QStringLiteral("README")};
    const auto exists = [&taken](const QString &name) {
        return taken.contains(name);
    };
    QCOMPARE(PaneroImportRules::freeName(QStringLiteral("IMG_2.jpg"), exists), QStringLiteral("IMG_2.jpg"));
    QCOMPARE(PaneroImportRules::freeName(QStringLiteral("IMG_1.jpg"), exists), QStringLiteral("IMG_1 (3).jpg"));
    QCOMPARE(PaneroImportRules::freeName(QStringLiteral("README"), exists), QStringLiteral("README (2)"));
}

void PaneroImportRulesTest::record()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = dir.filePath(QStringLiteral("sub/imported.txt"));
    QVERIFY(PaneroImportRules::readRecord(file).isEmpty());
    const QDateTime when(QDate(2026, 3, 9), QTime(10, 0), Qt::UTC);
    const QString a = PaneroImportRules::recordKey(QStringLiteral("IMG_1.jpg"), 1234, when);
    const QString b = PaneroImportRules::recordKey(QStringLiteral("IMG_2.jpg"), 99, when);
    QVERIFY(a != b);
    QVERIFY(a != PaneroImportRules::recordKey(QStringLiteral("IMG_1.jpg"), 1235, when));
    QVERIFY(PaneroImportRules::addToRecord(file, {a, b}));
    QCOMPARE(PaneroImportRules::readRecord(file), (QSet<QString>{a, b}));
    QVERIFY(PaneroImportRules::addToRecord(file, {a}));
    QCOMPARE(PaneroImportRules::readRecord(file).size(), 2);
    QVERIFY(PaneroImportRules::removeFromRecord(file, {a}));
    QCOMPARE(PaneroImportRules::readRecord(file), (QSet<QString>{b}));
}

QTEST_GUILESS_MAIN(PaneroImportRulesTest)

#include "paneroimportrulestest.moc"
