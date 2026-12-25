/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// FM-8: the requests of org.freedesktop.impl.portal.FileChooser as Panero's chooser
// takes them, its answers, and the switch's changes to portals.conf. Every file is in
// a temporary folder: the test stops before writing if the user file is elsewhere.

#include "paneroportalconfig.h"
#include "paneroportalrequest.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QTest>

using namespace PaneroPortal;

namespace
{
Filter filter(const QString &name, uint type, const QString &pattern)
{
    Filter f;
    f.name = name;
    FilterRule rule;
    rule.type = type;
    rule.pattern = pattern;
    f.rules << rule;
    return f;
}

QByteArray bytes(const QString &path)
{
    return QFile::encodeName(path) + '\0';
}

void write(const QString &path, const QByteArray &text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(text);
}

QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
}

class PaneroPortalDialogTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        registerTypes();
    }

    void mnemonics()
    {
        QCOMPARE(qtMnemonic(QStringLiteral("_Open")), QStringLiteral("&Open"));
        QCOMPARE(qtMnemonic(QStringLiteral("Save__As")), QStringLiteral("Save_As"));
        QCOMPARE(qtMnemonic(QStringLiteral("A&B")), QStringLiteral("A&&B"));
    }

    void patternsFromRules()
    {
        QCOMPARE(patterns(filter(QStringLiteral("Text"), 0, QStringLiteral("*.txt"))), QStringList{QStringLiteral("*.txt")});
        QVERIFY(patterns(filter(QStringLiteral("PNG"), 1, QStringLiteral("image/png"))).contains(QStringLiteral("*.png")));
        const QStringList images = patterns(filter(QStringLiteral("Images"), 1, QStringLiteral("image/*")));
        QVERIFY(images.contains(QStringLiteral("*.jpg")) && images.contains(QStringLiteral("*.png")));
        // no patterns: every file, never none
        QVERIFY(patterns(filter(QStringLiteral("All"), 1, QStringLiteral("application/octet-stream"))).isEmpty());
        QVERIFY(patterns(filter(QStringLiteral("All"), 0, QStringLiteral("*"))).isEmpty());
    }

    void openRequest()
    {
        QVariantMap options;
        options.insert(QStringLiteral("accept_label"), QStringLiteral("_Upload"));
        options.insert(QStringLiteral("multiple"), true);
        const QList<Filter> list{filter(QStringLiteral("Images"), 1, QStringLiteral("image/png")), filter(QStringLiteral("Text"), 0, QStringLiteral("*.txt"))};
        options.insert(QStringLiteral("filters"), QVariant::fromValue(list));
        options.insert(QStringLiteral("current_filter"), QVariant::fromValue(list.at(1)));
        options.insert(QStringLiteral("current_folder"), bytes(QStringLiteral("/tmp/a b")));
        const QJsonObject request = chooserRequest(Method::OpenFile, QStringLiteral("x11:3a00005"), QString(), options);
        QCOMPARE(request.value(QStringLiteral("kind")).toString(), QStringLiteral("open"));
        QCOMPARE(request.value(QStringLiteral("title")).toString(), QStringLiteral("Open File"));
        QCOMPARE(request.value(QStringLiteral("accept")).toString(), QStringLiteral("&Upload"));
        QCOMPARE(request.value(QStringLiteral("multiple")).toBool(), true);
        QCOMPARE(request.value(QStringLiteral("filters")).toArray().size(), 2);
        QCOMPARE(request.value(QStringLiteral("filter")).toInt(), 1);
        QCOMPARE(request.value(QStringLiteral("folder")).toString(), QStringLiteral("/tmp/a b"));
        QCOMPARE(request.value(QStringLiteral("parent")).toString(), QStringLiteral("x11:3a00005"));

        // a current filter that is not in the list is added to it
        QVariantMap other;
        other.insert(QStringLiteral("filters"), QVariant::fromValue(QList<Filter>{list.at(0)}));
        other.insert(QStringLiteral("current_filter"), QVariant::fromValue(list.at(1)));
        int current = -1;
        QCOMPARE(filters(other, &current).size(), 2);
        QCOMPARE(current, 1);

        QVariantMap folder;
        folder.insert(QStringLiteral("directory"), true);
        const QJsonObject choose = chooserRequest(Method::OpenFile, QString(), QStringLiteral("Pick"), folder);
        QCOMPARE(choose.value(QStringLiteral("kind")).toString(), QStringLiteral("folder"));
        QCOMPARE(choose.value(QStringLiteral("title")).toString(), QStringLiteral("Pick"));
        QVERIFY(!choose.contains(QStringLiteral("filters")));
    }

    void saveRequests()
    {
        QVariantMap options;
        options.insert(QStringLiteral("current_name"), QStringLiteral("report.pdf"));
        options.insert(QStringLiteral("current_folder"), bytes(QStringLiteral("/tmp")));
        QJsonObject request = chooserRequest(Method::SaveFile, QString(), QString(), options);
        QCOMPARE(request.value(QStringLiteral("kind")).toString(), QStringLiteral("save"));
        QCOMPARE(request.value(QStringLiteral("name")).toString(), QStringLiteral("report.pdf"));
        QCOMPARE(request.value(QStringLiteral("folder")).toString(), QStringLiteral("/tmp"));
        QCOMPARE(request.value(QStringLiteral("accept")).toString(), QStringLiteral("Save"));

        // saving an existing file again: its folder and name
        options.insert(QStringLiteral("current_file"), bytes(QStringLiteral("/srv/notes/old.txt")));
        request = chooserRequest(Method::SaveFile, QString(), QString(), options);
        QCOMPARE(request.value(QStringLiteral("name")).toString(), QStringLiteral("old.txt"));
        QCOMPARE(request.value(QStringLiteral("folder")).toString(), QStringLiteral("/srv/notes"));

        // a program proposes a name, not another folder than the one shown (review 4-6)
        options.remove(QStringLiteral("current_file"));
        options.insert(QStringLiteral("current_name"), QStringLiteral("~/secret/./x.desktop"));
        request = chooserRequest(Method::SaveFile, QString(), QString(), options);
        QCOMPARE(request.value(QStringLiteral("name")).toString(), QStringLiteral("x.desktop"));
        QCOMPARE(request.value(QStringLiteral("folder")).toString(), QStringLiteral("/tmp"));

        QVariantMap many;
        many.insert(QStringLiteral("files"), QVariant::fromValue(QList<QByteArray>{bytes(QStringLiteral("one.txt")), bytes(QStringLiteral("dir/two.txt"))}));
        request = chooserRequest(Method::SaveFiles, QString(), QString(), many);
        QCOMPARE(request.value(QStringLiteral("kind")).toString(), QStringLiteral("savefiles"));
        QCOMPARE(request.value(QStringLiteral("files")).toArray().size(), 2);
        QCOMPARE(request.value(QStringLiteral("files")).toArray().at(1).toString(), QStringLiteral("two.txt"));
    }

    void answers()
    {
        QVariantMap options;
        const QList<Filter> list{filter(QStringLiteral("Images"), 1, QStringLiteral("image/png")), filter(QStringLiteral("All"), 0, QStringLiteral("*"))};
        options.insert(QStringLiteral("filters"), QVariant::fromValue(list));
        Choice choice;
        choice.id = QStringLiteral("encoding");
        choice.label = QStringLiteral("Encoding");
        choice.initial = QStringLiteral("utf8");
        ChoiceOption utf8, latin1;
        utf8.id = QStringLiteral("utf8");
        utf8.label = QStringLiteral("UTF-8");
        latin1.id = QStringLiteral("latin1");
        latin1.label = QStringLiteral("Latin 1");
        choice.options = {utf8, latin1};
        Choice box; // no options: a check box
        box.id = QStringLiteral("backup");
        box.label = QStringLiteral("Keep a copy");
        box.initial = QStringLiteral("false");
        options.insert(QStringLiteral("choices"), QVariant::fromValue(QList<Choice>{choice, box}));
        const QJsonArray offered = chooserRequest(Method::SaveFile, QString(), QString(), options).value(QStringLiteral("choices")).toArray();
        QCOMPARE(offered.size(), 2);
        QCOMPARE(offered.at(0).toObject().value(QStringLiteral("value")).toString(), QStringLiteral("utf8"));
        QCOMPARE(offered.at(0).toObject().value(QStringLiteral("options")).toArray().at(1).toObject().value(QStringLiteral("id")).toString(), QStringLiteral("latin1"));
        QVERIFY(offered.at(1).toObject().value(QStringLiteral("options")).toArray().isEmpty());

        QJsonObject answer;
        answer.insert(QStringLiteral("response"), 0);
        answer.insert(QStringLiteral("paths"), QJsonArray{QStringLiteral("/tmp/a b.png"), QStringLiteral("/tmp/c.png")});
        answer.insert(QStringLiteral("filter"), 0);
        answer.insert(QStringLiteral("choices"), QJsonObject{{QStringLiteral("encoding"), QStringLiteral("latin1")}});
        const QVariantMap results = portalResults(Method::OpenFile, options, answer);
        QCOMPARE(results.value(QStringLiteral("uris")).toStringList(),
                 (QStringList{QStringLiteral("file:///tmp/a%20b.png"), QStringLiteral("file:///tmp/c.png")}));
        QCOMPARE(results.value(QStringLiteral("current_filter")).value<Filter>().name, QStringLiteral("Images"));
        QCOMPARE(results.value(QStringLiteral("choices")).value<QList<ChoiceAnswer>>().value(0).value, QStringLiteral("latin1"));
        // one the dialog did not answer keeps the program's value
        QCOMPARE(results.value(QStringLiteral("choices")).value<QList<ChoiceAnswer>>().value(1).value, QStringLiteral("false"));
        QCOMPARE(results.value(QStringLiteral("writable")).toBool(), true);

        QVariantMap many;
        many.insert(QStringLiteral("files"), QVariant::fromValue(QList<QByteArray>{bytes(QStringLiteral("one.txt")), bytes(QStringLiteral("two.txt"))}));
        QJsonObject folder;
        folder.insert(QStringLiteral("response"), 0);
        folder.insert(QStringLiteral("paths"), QJsonArray{QStringLiteral("/tmp/out")});
        QCOMPARE(portalResults(Method::SaveFiles, many, folder).value(QStringLiteral("uris")).toStringList(),
                 (QStringList{QStringLiteral("file:///tmp/out/one.txt"), QStringLiteral("file:///tmp/out/two.txt")}));
        QVERIFY(!portalResults(Method::SaveFiles, many, folder).contains(QStringLiteral("writable")));

        QJsonObject cancel;
        cancel.insert(QStringLiteral("response"), 1);
        QVERIFY(portalResults(Method::OpenFile, options, cancel).isEmpty());
    }

    void configText()
    {
        using namespace PaneroPortalConfig;
        const QString gnome = QStringLiteral("[preferred]\ndefault=gnome;gtk;\norg.freedesktop.impl.portal.Secret=gnome-keyring;\n");
        QCOMPARE(fileChooserBackends(gnome), (QStringList{QStringLiteral("gnome"), QStringLiteral("gtk")}));
        const QString on = withPanero(gnome, QStringList());
        // Panero alone on its line (the portal does not keep a line's order); the others are remembered
        QCOMPARE(fileChooserBackends(on), QStringList{QStringLiteral("panero")});
        QCOMPARE(previousFileChoosers(on), (QStringList{QStringLiteral("gnome"), QStringLiteral("gtk")}));
        QVERIFY(on.contains(QStringLiteral("org.freedesktop.impl.portal.Secret=gnome-keyring;")));
        QCOMPARE(withoutPanero(on), gnome);

        // a line for the dialogs is replaced, and comes back
        const QString own = QStringLiteral("# mine\n[preferred]\ndefault=kde;\norg.freedesktop.impl.portal.FileChooser=gtk;\n\n[other]\nx=1");
        const QString ownOn = withPanero(own, QStringList());
        QCOMPARE(fileChooserBackends(ownOn), QStringList{QStringLiteral("panero")});
        QCOMPARE(previousFileChoosers(ownOn), QStringList{QStringLiteral("gtk")});
        QCOMPARE(withoutPanero(ownOn), own);

        // no [preferred]: a section is added and taken out again, with or without a last line break
        for (const QString &text : {QStringLiteral("# nothing\n"), QStringLiteral("# nothing")}) {
            const QString added = withPanero(text, QStringList{QStringLiteral("gtk")});
            QCOMPARE(fileChooserBackends(added), QStringList{QStringLiteral("panero")});
            QCOMPARE(withoutPanero(added), text);
        }
        // a new file keeps every other portal as the desktop had it
        const QString fresh = withPanero(QString(), QStringList{QStringLiteral("gnome"), QStringLiteral("gtk")});
        QVERIFY(fresh.contains(QStringLiteral("default=gnome;gtk;")));
        QCOMPARE(fileChooserBackends(fresh).value(0), QStringLiteral("panero"));

        QCOMPARE(candidates({QStringLiteral("zorin"), QStringLiteral("gnome")}, {QStringLiteral("/a"), QStringLiteral("/b")}),
                 (QStringList{QStringLiteral("/a/zorin-portals.conf"), QStringLiteral("/a/gnome-portals.conf"), QStringLiteral("/a/portals.conf"),
                              QStringLiteral("/b/zorin-portals.conf"), QStringLiteral("/b/gnome-portals.conf"), QStringLiteral("/b/portals.conf")}));
    }

    void theSwitch()
    {
        using namespace PaneroPortalConfig;
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString root = tmp.path();
        qputenv("HOME", QFile::encodeName(root + QStringLiteral("/home")));
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(root + QStringLiteral("/config")));
        qputenv("XDG_CONFIG_DIRS", QFile::encodeName(root + QStringLiteral("/etc-xdg")));
        qputenv("XDG_DATA_HOME", QFile::encodeName(root + QStringLiteral("/data")));
        qputenv("XDG_DATA_DIRS", QFile::encodeName(root + QStringLiteral("/share")));
        qputenv("XDG_CURRENT_DESKTOP", "Test:GNOME");
        qputenv("XDG_DESKTOP_PORTAL_DIR", QFile::encodeName(root + QStringLiteral("/portals")));
        // the safety rule: nothing is written outside the temporary folder
        QVERIFY(userFile().startsWith(root + QLatin1Char('/')));
        QCOMPARE(userFile(), root + QStringLiteral("/config/xdg-desktop-portal/test-portals.conf"));

        // the desktop's own configuration (before the system's folders)
        const QByteArray system = "[preferred]\ndefault=gnome;gtk;\n";
        write(root + QStringLiteral("/etc-xdg/xdg-desktop-portal/gnome-portals.conf"), system);
        write(root + QStringLiteral("/portals/gtk.portal"), "[portal]\nDBusName=org.freedesktop.impl.portal.desktop.gtk\nInterfaces=org.freedesktop.impl.portal.FileChooser;\nUseIn=gnome\n");
        QVERIFY(!isInstalled());
        QVERIFY(!setEnabled(true).isEmpty()); // not installed: an error, nothing written
        QVERIFY(!QFile::exists(userFile()));

        write(root + QStringLiteral("/portals/panero.portal"), "[portal]\nDBusName=org.freedesktop.impl.portal.desktop.panero\nInterfaces=org.freedesktop.impl.portal.FileChooser;\n");
        QVERIFY(isInstalled());
        QVERIFY(!isEnabled());
        QCOMPARE(legacyFileChoosers(currentDesktops()), QStringList{QStringLiteral("gtk")});
        QCOMPARE(setEnabled(true), QString());
        QVERIFY(isEnabled());
        QCOMPARE(effectiveFile(), userFile());
        QVERIFY(read(userFile()).startsWith(ownMarker().toUtf8()));
        QCOMPARE(fallbackBackends(), (QStringList{QStringLiteral("gnome"), QStringLiteral("gtk")}));
        QCOMPARE(setEnabled(false), QString());
        QVERIFY(!QFile::exists(userFile()));
        QVERIFY(!isEnabled());
        QCOMPARE(read(root + QStringLiteral("/etc-xdg/xdg-desktop-portal/gnome-portals.conf")), system); // never changed

        // the user's own file: changed in place, given back as it was
        const QByteArray mine = "[preferred]\ndefault=gtk;\n";
        write(userFile(), mine);
        QCOMPARE(setEnabled(true), QString());
        QVERIFY(isEnabled());
        QCOMPARE(fallbackBackends(), QStringList{QStringLiteral("gtk")});
        QCOMPARE(setEnabled(false), QString());
        QCOMPARE(read(userFile()), mine);
    }
};

QTEST_GUILESS_MAIN(PaneroPortalDialogTest)

#include "paneroportaldialogtest.moc"
