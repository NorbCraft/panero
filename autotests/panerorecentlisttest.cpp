/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerorecentlist.h"

#include <QTest>

using PaneroRecentList::Item;

class PaneroRecentListTest : public QObject
{
    Q_OBJECT

private:
    static QDateTime at(const QString &iso)
    {
        return QDateTime::fromString(iso, Qt::ISODate).toUTC();
    }
    static Item item(const QString &path, const QString &iso, bool folder = false)
    {
        Item i;
        i.url = QUrl::fromLocalFile(path);
        i.when = at(iso);
        i.folder = folder;
        return i;
    }

private Q_SLOTS:
    void readsLocalItemsNewestFirst()
    {
        // as GLib writes it: microseconds, namespaces, applications
        const QByteArray xml =
            "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
            "<xbel version=\"1.0\"\n"
            "      xmlns:bookmark=\"http://www.freedesktop.org/standards/desktop-bookmarks\"\n"
            "      xmlns:mime=\"http://www.freedesktop.org/standards/shared-mime-info\">\n"
            "  <bookmark href=\"file:///tmp/old.pdf\" added=\"2026-11-01T08:00:00.100000Z\" modified=\"2026-11-01T08:00:00.200000Z\" visited=\"2026-11-01T08:00:00.100000Z\">\n"
            "    <info><metadata owner=\"http://freedesktop.org\"><mime:mime-type type=\"application/pdf\"/>\n"
            "      <bookmark:applications><bookmark:application name=\"evince\" exec=\"'evince %u'\" modified=\"2026-11-01T08:00:00.200000Z\" count=\"1\"/></bookmark:applications>\n"
            "    </metadata></info>\n"
            "  </bookmark>\n"
            "  <bookmark href=\"file:///tmp/My%20Photos\" added=\"2026-11-03T09:00:00Z\" modified=\"2026-11-03T09:00:00Z\" visited=\"2026-11-05T12:30:00.999999Z\">\n"
            "    <info><metadata owner=\"http://freedesktop.org\"><mime:mime-type type=\"inode/directory\"/></metadata></info>\n"
            "  </bookmark>\n"
            "  <bookmark href=\"https://example.invalid/page\" added=\"2026-11-06T09:00:00Z\" modified=\"2026-11-06T09:00:00Z\" visited=\"2026-11-06T09:00:00Z\"/>\n"
            "  <bookmark href=\"file:///tmp/new.txt\" added=\"2026-11-04T10:00:00.5Z\" modified=\"2026-11-04T10:00:00.5Z\" visited=\"2026-11-04T10:00:00.5Z\"/>\n"
            "</xbel>\n"
            "\n";
        const QList<Item> items = PaneroRecentList::readXbel(xml);
        QCOMPARE(items.size(), 3); // the web address is left out
        QCOMPARE(items.at(0).url.toLocalFile(), QStringLiteral("/tmp/My Photos"));
        QVERIFY(items.at(0).folder);
        QCOMPARE(items.at(0).when, at(QStringLiteral("2026-11-05T12:30:00.999Z")));
        QCOMPARE(items.at(1).url.toLocalFile(), QStringLiteral("/tmp/new.txt"));
        QVERIFY(!items.at(1).folder);
        QCOMPARE(items.at(2).url.toLocalFile(), QStringLiteral("/tmp/old.pdf"));
        QCOMPARE(items.at(2).when, at(QStringLiteral("2026-11-01T08:00:00.200Z")));
    }

    void limitAndBrokenXml()
    {
        QByteArray xml = "<xbel version=\"1.0\">";
        for (int i = 0; i < 30; ++i)
            xml += QStringLiteral("<bookmark href=\"file:///tmp/f%1\" added=\"2026-11-01T08:%2:00Z\"/>").arg(i).arg(i, 2, 10, QLatin1Char('0')).toUtf8();
        xml += "<bookmark href=\"file:///tmp/cut\" added="; // cut off in the middle
        const QList<Item> items = PaneroRecentList::readXbel(xml, 5);
        QCOMPARE(items.size(), 5);
        QCOMPARE(items.first().url.toLocalFile(), QStringLiteral("/tmp/f29"));
        QVERIFY(PaneroRecentList::readXbel(QByteArray()).isEmpty());
        QVERIFY(PaneroRecentList::readXbel("not xml at all").isEmpty());
    }

    void mergeKeepsTheNewerAndHonoursHiddenAndCleared()
    {
        const QList<Item> own = {item(QStringLiteral("/tmp/a"), QStringLiteral("2026-11-10T10:00:00Z"), true),
                                 item(QStringLiteral("/tmp/b/"), QStringLiteral("2026-11-02T10:00:00Z"), true),
                                 item(QStringLiteral("/tmp/hidden"), QStringLiteral("2026-11-11T10:00:00Z"), true)};
        const QList<Item> desktop = {item(QStringLiteral("/tmp/b"), QStringLiteral("2026-11-09T10:00:00Z"), true),
                                     item(QStringLiteral("/tmp/c.pdf"), QStringLiteral("2026-11-08T10:00:00Z")),
                                     item(QStringLiteral("/tmp/old.pdf"), QStringLiteral("2026-10-01T10:00:00Z"))};
        const QSet<QString> hidden{QUrl::fromLocalFile(QStringLiteral("/tmp/hidden")).toString()};
        QList<Item> items = PaneroRecentList::merge(own, desktop, hidden, at(QStringLiteral("2026-10-15T00:00:00Z")), 8);
        QCOMPARE(items.size(), 3);
        QCOMPARE(items.at(0).url.toLocalFile(), QStringLiteral("/tmp/a"));
        QCOMPARE(items.at(1).url.adjusted(QUrl::StripTrailingSlash).toLocalFile(), QStringLiteral("/tmp/b")); // once, the newer time
        QCOMPARE(items.at(1).when, at(QStringLiteral("2026-11-09T10:00:00Z")));
        QCOMPARE(items.at(2).url.toLocalFile(), QStringLiteral("/tmp/c.pdf"));
        // taken out of the list: known again by its mark, the name is not kept (review 8-11)
        const QString mark = PaneroRecentList::mark(QUrl::fromLocalFile(QStringLiteral("/tmp/hidden")).toString());
        QVERIFY(!mark.contains(QStringLiteral("hidden")));
        items = PaneroRecentList::merge(own, desktop, {mark}, at(QStringLiteral("2026-10-15T00:00:00Z")), 8);
        QCOMPARE(items.size(), 3);
        QCOMPARE(items.at(0).url.toLocalFile(), QStringLiteral("/tmp/a"));
        // the count, and no clearing
        items = PaneroRecentList::merge(own, desktop, {}, QDateTime(), 2);
        QCOMPARE(items.size(), 2);
        QCOMPARE(items.at(0).url.toLocalFile(), QStringLiteral("/tmp/hidden"));
    }
};

QTEST_GUILESS_MAIN(PaneroRecentListTest)
#include "panerorecentlisttest.moc"
