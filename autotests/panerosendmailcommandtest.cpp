/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerosendmailcommand.h"

#include <QTest>

using namespace PaneroSendMailCommand;

class PaneroSendMailCommandTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void kinds()
    {
        QCOMPARE(kindOf(QStringLiteral("org.mozilla.thunderbird.desktop"), QStringLiteral("flatpak run org.mozilla.thunderbird @@u %u @@")),
                 Kind::Thunderbird);
        QCOMPARE(kindOf(QStringLiteral("thunderbird.desktop"), QStringLiteral("thunderbird %u")), Kind::Thunderbird);
        QCOMPARE(kindOf(QStringLiteral("eu.betterbird.Betterbird.desktop"), QStringLiteral("betterbird %u")), Kind::Thunderbird);
        QCOMPARE(kindOf(QStringLiteral("org.gnome.Evolution.desktop"), QStringLiteral("evolution %U")), Kind::Evolution);
        QCOMPARE(kindOf(QStringLiteral("org.kde.kmail2.desktop"), QStringLiteral("kmail -caption %c %u")), Kind::KMail);
        QCOMPARE(kindOf(QStringLiteral("claws-mail.desktop"), QStringLiteral("claws-mail %u")), Kind::Claws);
        QCOMPARE(kindOf(QStringLiteral("firefox.desktop"), QStringLiteral("firefox %u")), Kind::None);
        QCOMPARE(kindOf(QStringLiteral("org.gnome.Geary.desktop"), QStringLiteral("geary %U")), Kind::None);
    }

    void flatpakThunderbird()
    {
        const Mailer m = mailer(QStringLiteral("Thunderbird"), QStringLiteral("org.mozilla.thunderbird.desktop"),
                                QStringLiteral("/usr/bin/flatpak run --branch=stable --arch=x86_64 --command=thunderbird --file-forwarding "
                                               "org.mozilla.thunderbird @@u %u @@"),
                                QStringLiteral("org.mozilla.thunderbird"));
        QCOMPARE(m.kind, Kind::Thunderbird);
        QCOMPARE(m.command,
                 (QStringList{QStringLiteral("/usr/bin/flatpak"), QStringLiteral("run"), QStringLiteral("--branch=stable"),
                              QStringLiteral("--arch=x86_64"), QStringLiteral("--command=thunderbird"), QStringLiteral("org.mozilla.thunderbird")}));
        const QStringList c = compose(m, QStringLiteral("a.jpg, b's.jpg"),
                                      {QStringLiteral("/run/user/1000/doc/1a2b/a.jpg"), QStringLiteral("/home/me/Pictures/b's, 2.jpg")});
        QCOMPARE(c.mid(0, 6), m.command);
        QCOMPARE(c.at(6), QStringLiteral("-compose"));
        QCOMPARE(c.at(7),
                 QStringLiteral("subject='a.jpg, b\u2019s.jpg',attachment='file:///run/user/1000/doc/1a2b/a.jpg,file:///home/me/Pictures/b%27s%2C%202.jpg'"));
        QCOMPARE(c.size(), 8);
    }

    void evolution()
    {
        const Mailer m = mailer(QStringLiteral("Evolution"), QStringLiteral("org.gnome.Evolution.desktop"), QStringLiteral("evolution %U"), QString());
        QCOMPARE(m.kind, Kind::Evolution);
        QCOMPARE(m.command, QStringList{QStringLiteral("evolution")});
        const QStringList c = compose(m, QStringLiteral("two & more"), {QStringLiteral("/home/me/a b.pdf"), QStringLiteral("/home/me/c.txt")});
        QCOMPARE(c,
                 (QStringList{QStringLiteral("evolution"),
                              QStringLiteral("mailto:?subject=two%20%26%20more&attach=file%3A%2F%2F%2Fhome%2Fme%2Fa%2520b.pdf&attach=file%3A%2F%2F%2Fhome%2Fme%2Fc.txt")}));
    }

    void kmailAndClaws()
    {
        const Mailer k = mailer(QStringLiteral("KMail"), QStringLiteral("org.kde.kmail2.desktop"), QStringLiteral("kmail -caption %c %u"), QString());
        QCOMPARE(k.command, QStringList{QStringLiteral("kmail")});
        QCOMPARE(compose(k, QStringLiteral("x"), {QStringLiteral("/a"), QStringLiteral("/b")}),
                 (QStringList{QStringLiteral("kmail"), QStringLiteral("--subject"), QStringLiteral("x"), QStringLiteral("--attach"), QStringLiteral("/a"),
                              QStringLiteral("--attach"), QStringLiteral("/b")}));
        const Mailer c = mailer(QStringLiteral("Claws Mail"), QStringLiteral("claws-mail.desktop"), QStringLiteral("env A=1 claws-mail %u"), QString());
        QCOMPARE(compose(c, QStringLiteral("x"), {QStringLiteral("/a"), QStringLiteral("/b")}),
                 (QStringList{QStringLiteral("env"), QStringLiteral("A=1"), QStringLiteral("claws-mail"), QStringLiteral("--compose"),
                              QStringLiteral("mailto:?subject=x"), QStringLiteral("--attach"), QStringLiteral("/a"), QStringLiteral("/b")}));
    }

    void notAMailer()
    {
        QCOMPARE(mailer(QStringLiteral("Firefox"), QStringLiteral("firefox.desktop"), QStringLiteral("firefox %u"), QString()).kind, Kind::None);
        QVERIFY(compose(Mailer(), QStringLiteral("x"), {QStringLiteral("/a")}).isEmpty());
        // a Flatpak whose command does not name it
        QCOMPARE(mailer(QStringLiteral("T"), QStringLiteral("t.desktop"), QStringLiteral("thunderbird %u"), QStringLiteral("org.example.T")).kind, Kind::None);
    }
};

QTEST_GUILESS_MAIN(PaneroSendMailCommandTest)

#include "panerosendmailcommandtest.moc"
