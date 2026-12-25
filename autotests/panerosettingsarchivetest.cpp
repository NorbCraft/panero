/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Settings export / import (D-024): what an export contains (never the cloud
// configuration), the round trip, and the checks of an import - path
// traversal, absolute paths, links and unexpected names reject the whole file.
// Everything happens in temporary folders.

#include "panerosettingsarchive.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

#include <KArchive/KCompressionDevice>
#include <KI18n/KLocalizedString>

using namespace PaneroSettingsArchive;

namespace
{
void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(data);
}

QByteArray readFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<missing>");
}

struct RawEntry {
    QByteArray name;
    QByteArray data;
    char type; // '0' file, '2' symlink, '5' folder
    QByteArray link;
};

void putOctal(QByteArray &header, int offset, int width, qint64 value)
{
    const QByteArray digits = QByteArray::number(value, 8).rightJustified(width - 1, '0');
    for (int i = 0; i < width - 1; ++i)
        header[offset + i] = digits.at(i);
    header[offset + width - 1] = '\0';
}

/// A gzip-compressed tar written byte by byte, so names like "../x" or "/etc/x"
/// really are in the file (KTar would clean them up when writing).
QString rawTarGz(const QString &dir, const QString &fileName, const QList<RawEntry> &entries)
{
    QByteArray tar;
    for (const RawEntry &e : entries) {
        QByteArray header(512, '\0');
        for (int i = 0; i < e.name.size() && i < 100; ++i)
            header[i] = e.name.at(i);
        putOctal(header, 100, 8, e.type == '5' ? 0755 : 0644);
        putOctal(header, 108, 8, 0);
        putOctal(header, 116, 8, 0);
        putOctal(header, 124, 12, e.type == '0' ? e.data.size() : 0);
        putOctal(header, 136, 12, 1700000000);
        for (int i = 148; i < 156; ++i)
            header[i] = ' ';
        header[156] = e.type;
        for (int i = 0; i < e.link.size() && i < 100; ++i)
            header[157 + i] = e.link.at(i);
        const char magic[] = "ustar";
        for (int i = 0; i < 6; ++i)
            header[257 + i] = magic[i];
        header[263] = '0';
        header[264] = '0';
        unsigned sum = 0;
        for (int i = 0; i < 512; ++i)
            sum += static_cast<unsigned char>(header.at(i));
        const QByteArray chk = QByteArray::number(sum, 8).rightJustified(6, '0');
        for (int i = 0; i < 6; ++i)
            header[148 + i] = chk.at(i);
        header[154] = '\0';
        header[155] = ' ';
        tar += header;
        if (e.type == '0') {
            tar += e.data;
            if (e.data.size() % 512)
                tar += QByteArray(512 - e.data.size() % 512, '\0');
        }
    }
    tar += QByteArray(1024, '\0');
    const QString path = dir + QLatin1Char('/') + fileName;
    KCompressionDevice dev(new QFile(path), true, KCompressionDevice::GZip);
    if (!dev.open(QIODevice::WriteOnly))
        return QString();
    dev.write(tar);
    dev.close();
    return path;
}

RawEntry file(const char *name, const QByteArray &data = QByteArray("x"))
{
    return RawEntry{QByteArray(name), data, '0', QByteArray()};
}

RawEntry manifest()
{
    return file("PANERO-SETTINGS.txt", "Panero settings export\nVersion: 0.1.1\n");
}
} // namespace

Q_DECLARE_METATYPE(RawEntry)

class PaneroSettingsArchiveTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_tmp;
    Locations m_source;
    Locations m_target;

private Q_SLOTS:
    void initTestCase()
    {
        KLocalizedString::setApplicationDomain("panero");
        QVERIFY(m_tmp.isValid());
        m_source.configDir = m_tmp.path() + QStringLiteral("/a/config");
        m_source.dataDir = m_tmp.path() + QStringLiteral("/a/share");
        m_target.configDir = m_tmp.path() + QStringLiteral("/b/config");
        m_target.dataDir = m_tmp.path() + QStringLiteral("/b/share");
        // Panero's settings ...
        writeFile(m_source.configDir + QStringLiteral("/panerorc"), "[Look&Feel]\nShow Hidden=true\n");
        writeFile(m_source.dataDir + QStringLiteral("/kxmlgui5/panero/paneroui.rc"), "<gui version=\"35\" name=\"panero\"/>\n");
        writeFile(m_source.dataDir + QStringLiteral("/panero/krbookmarks.xml"), "<xbel/>\n");
        writeFile(m_source.dataDir + QStringLiteral("/panero/useractions.xml"), "<KrusaderUserActions/>\n");
        // ... and what an export must never contain
        writeFile(m_source.configDir + QStringLiteral("/panero/cloud/rclone.conf"), "[Drive]\ntoken = secret\n");
        writeFile(m_source.configDir + QStringLiteral("/panero/cloud/panero-cloud.key"), "secret");
        writeFile(m_source.configDir + QStringLiteral("/rclone/rclone.conf"), "[Other]\ntoken = secret\n");
        writeFile(m_source.configDir + QStringLiteral("/krusaderrc"), "[Look&Feel]\n");
        writeFile(m_source.dataDir + QStringLiteral("/panero/offline/copy.xml"), "<offline/>\n");
        writeFile(m_source.dataDir + QStringLiteral("/panero/krbookmarks.xml.before-import"), "<old/>\n");
        writeFile(m_source.dataDir + QStringLiteral("/kxmlgui5/panero/paneroui.rc.bak"), "<old/>\n");
        writeFile(m_source.dataDir + QStringLiteral("/kxmlgui5/krusader/krusaderui.rc"), "<gui/>\n");
    }

    void namesAndTargets()
    {
        QVERIFY(isAllowedFileName(QStringLiteral("PANERO-SETTINGS.txt")));
        QVERIFY(isAllowedFileName(QStringLiteral("config/panerorc")));
        QVERIFY(isAllowedFileName(QStringLiteral("kxmlgui5/panero/paneroui.rc")));
        QVERIFY(isAllowedFileName(QStringLiteral("data/panero/krbookmarks.xml")));
        QVERIFY(!isAllowedFileName(QStringLiteral("config/krusaderrc")));
        QVERIFY(!isAllowedFileName(QStringLiteral("config/panero/cloud/rclone.conf")));
        QVERIFY(!isAllowedFileName(QStringLiteral("data/panero/offline/copy.xml")));
        QVERIFY(!isAllowedFileName(QStringLiteral("data/panero/../../evil.xml")));
        QVERIFY(!isAllowedFileName(QStringLiteral("data/panero/.hidden.xml")));
        QVERIFY(!isAllowedFileName(QStringLiteral("/config/panerorc")));
        QVERIFY(!isAllowedFileName(QStringLiteral("kxmlgui5/panero/paneroui.rc.bak")));
        QVERIFY(isAllowedFolderName(QStringLiteral("data/panero")));
        QVERIFY(!isAllowedFolderName(QStringLiteral("data/panero/offline")));
        QCOMPARE(targetPath(QStringLiteral("config/panerorc"), m_target), m_target.configDir + QStringLiteral("/panerorc"));
        QCOMPARE(targetPath(QStringLiteral("kxmlgui5/panero/paneroui.rc"), m_target),
                 m_target.dataDir + QStringLiteral("/kxmlgui5/panero/paneroui.rc"));
        QCOMPARE(targetPath(QStringLiteral("data/panero/krbookmarks.xml"), m_target),
                 m_target.dataDir + QStringLiteral("/panero/krbookmarks.xml"));
        QCOMPARE(targetPath(QStringLiteral("data/panero/../x.xml"), m_target), QString());
        QCOMPARE(targetPath(QStringLiteral("PANERO-SETTINGS.txt"), m_target), QString());
    }

    void collectsOnlySettings()
    {
        const QVector<Item> items = collect(m_source);
        QStringList names;
        for (const Item &i : items)
            names << i.archiveName;
        QCOMPARE(names, QStringList({QStringLiteral("config/panerorc"), QStringLiteral("kxmlgui5/panero/paneroui.rc"),
                                     QStringLiteral("data/panero/krbookmarks.xml"), QStringLiteral("data/panero/useractions.xml")}));
    }

    void roundTrip()
    {
        const QString archive = m_tmp.path() + QStringLiteral("/export.tar.gz");
        QString error;
        QVERIFY2(writeArchive(archive, collect(m_source), QStringLiteral("0.1.1"), Lists::LeaveOut, &error), qPrintable(error));
        QVERIFY(QFileInfo::exists(archive));
        QCOMPARE(QDir(m_tmp.path()).entryList({QStringLiteral("export*")}, QDir::Files | QDir::Hidden), QStringList{QStringLiteral("export.tar.gz")});
        // no secret in the file
        KCompressionDevice gz(new QFile(archive), true, KCompressionDevice::GZip);
        QVERIFY(gz.open(QIODevice::ReadOnly));
        const QByteArray tar = gz.readAll();
        QVERIFY(!tar.contains("secret"));
        QVERIFY(!tar.contains("rclone"));
        QVERIFY(!tar.contains("offline"));

        Contents contents;
        QVERIFY2(readArchive(archive, m_target, &contents, &error), qPrintable(error));
        QVERIFY(contents.manifest.contains(QStringLiteral("Version: 0.1.1")));
        QCOMPARE(contents.items.size(), 4);
        for (const Item &i : contents.items)
            QCOMPARE(i.localPath, targetPath(i.archiveName, m_target));

        const QString stageDir = m_tmp.path() + QStringLiteral("/stage");
        QVERIFY2(stage(archive, contents, stageDir, &error), qPrintable(error));
        QCOMPARE(readFile(stageDir + QStringLiteral("/config/panerorc")), QByteArray("[Look&Feel]\nShow Hidden=true\n"));
        QCOMPARE(readFile(stageDir + QStringLiteral("/data/panero/krbookmarks.xml")), QByteArray("<xbel/>\n"));
        QCOMPARE(readFile(stageDir + QStringLiteral("/kxmlgui5/panero/paneroui.rc")),
                 QByteArray("<gui version=\"35\" name=\"panero\"/>\n"));
        QVERIFY(!QFileInfo::exists(stageDir + QStringLiteral("/PANERO-SETTINGS.txt")));
    }

    void onlyTheUserMayReadTheExport() // review 8-17: names of folders and servers are in it
    {
#ifdef Q_OS_WIN
        QSKIP("Windows has no such rights");
#endif
        const QString archive = m_tmp.path() + QStringLiteral("/rights.tar.gz");
        writeFile(archive, "an older export"); // everyone may read this one
        QFile::setPermissions(archive, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);
        QString error;
        QVERIFY2(writeArchive(archive, collect(m_source), QStringLiteral("0.1.1"), Lists::LeaveOut, &error), qPrintable(error));
        QVERIFY(readFile(archive).size() > 100);
        const QFile::Permissions others = QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther;
        QVERIFY(!(QFile::permissions(archive) & others));

        // a folder that cannot be written to: the message, nothing left
        const QString missing = m_tmp.path() + QStringLiteral("/not-there/export.tar.gz");
        QVERIFY(!writeArchive(missing, collect(m_source), QStringLiteral("0.1.1"), Lists::LeaveOut, &error));
        QVERIFY(!error.isEmpty());
    }

    void leavesOutWhatTheUserDid() // review 8-11
    {
        const QByteArray settings = "[Look&Feel]\nShow Hidden=true\n\n[Panero]\nWay=1\n";
        const QByteArray personal = "[Look&Feel]\nShow Hidden=true\n\n"
                                    "[Panero]\nRecent Destinations=/home/me/doctor\nWay=1\n"
                                    "[Panero Recent]\nUrls=file:///home/me/doctor\n"
                                    "[Private]\nPopularUrls=file:///home/me/doctor\ncmdline history[$e]=rm doctor\n"
                                    "[Startup][Left Tab Bar][Tabs][Tab0][History]\nEntrys=file:///home/me/doctor\n"
                                    "[Text Places]\ndoctor=3\n"
                                    "[Search]\nContainsText History=doctor\nSearchFor Completion=doctor\n"
                                    "[PDF]\nRecent Files=/home/me/doctor.pdf\nChooser Folders=/home/me/doctor\n";
        QCOMPARE(withoutPersonal(settings), settings);
        const QByteArray kept = withoutPersonal(personal);
        QVERIFY2(!kept.contains("doctor"), kept.constData());
        QVERIFY(kept.startsWith(settings));

        Locations source;
        source.configDir = m_tmp.path() + QStringLiteral("/p/config");
        source.dataDir = m_tmp.path() + QStringLiteral("/p/share");
        writeFile(source.configDir + QStringLiteral("/panerorc"), personal);
        for (const Lists lists : {Lists::LeaveOut, Lists::Include}) {
            const QString archive = m_tmp.path() + QStringLiteral("/personal.tar.gz");
            QString error;
            QVERIFY2(writeArchive(archive, collect(source), QStringLiteral("1"), lists, &error), qPrintable(error));
            Contents contents;
            QVERIFY2(readArchive(archive, m_target, &contents, &error), qPrintable(error));
            const QString stageDir = m_tmp.path() + QStringLiteral("/personal-stage");
            QVERIFY2(stage(archive, contents, stageDir, &error), qPrintable(error));
            QCOMPARE(readFile(stageDir + QStringLiteral("/config/panerorc")).contains("doctor"), lists == Lists::Include);
        }
    }

    void importKeepsEveryOlderFile() // review 8-12
    {
#ifdef Q_OS_WIN
        QSKIP("the import is a script for /bin/sh");
#endif
        const QString dir = m_tmp.path() + QStringLiteral("/i"), target = dir + QStringLiteral("/config/panerorc");
        const QString stageDir = dir + QStringLiteral("/stage");
        writeFile(target, "mine");
        const auto import = [&](const QByteArray &data, const QString &limit) {
            QDir(stageDir).removeRecursively();
            writeFile(stageDir + QStringLiteral("/config/panerorc"), data);
            QProcess sh; // with a limit: a disk that is full after a few bytes
            sh.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), limit + QString::fromLatin1(importScript()), QStringLiteral("import"),
                                                 QStringLiteral("99999999"), QStringLiteral("true"), stageDir,
                                                 QStringLiteral("config/panerorc"), target});
            return sh.waitForFinished();
        };
        QVERIFY(import("first import", QString()));
        QCOMPARE(readFile(target), QByteArray("first import"));
        QVERIFY(import("second import", QString()));
        QCOMPARE(readFile(target), QByteArray("second import"));
        QCOMPARE(readFile(target + QStringLiteral(".before-import")), QByteArray("mine"));
        QCOMPARE(readFile(target + QStringLiteral(".before-import-2")), QByteArray("first import"));
        QVERIFY(QFileInfo::exists(stageDir + QStringLiteral("/applied")));

        QVERIFY(import(QByteArray(20000, 'x'), QStringLiteral("ulimit -f 4\n")));
        QCOMPARE(readFile(target), QByteArray("second import"));
        QCOMPARE(readFile(stageDir + QStringLiteral("/failed")), QByteArray("config/panerorc\n"));
        QVERIFY(!QFileInfo::exists(target + QStringLiteral(".new")));
    }

    void importWithoutAShell() // Windows: the next Panero does it (PaneroRestart)
    {
        const QString dir = m_tmp.path() + QStringLiteral("/w"), target = dir + QStringLiteral("/config/panerorc");
        const QString other = dir + QStringLiteral("/data/new/krbookmarks.xml"), stageDir = dir + QStringLiteral("/stage");
        writeFile(target, "mine");
        const QVector<QPair<QString, QString>> files = {{QStringLiteral("config/panerorc"), target},
                                                        {QStringLiteral("data/panero/krbookmarks.xml"), other}};
        for (const QByteArray data : {"first import", "second import"}) {
            writeFile(stageDir + QStringLiteral("/config/panerorc"), data);
            writeFile(stageDir + QStringLiteral("/data/panero/krbookmarks.xml"), "<marks/>");
            putInPlace(stageDir, files);
            QCOMPARE(readFile(target), data);
        }
        QCOMPARE(readFile(other), QByteArray("<marks/>"));
        QCOMPARE(readFile(target + QStringLiteral(".before-import")), QByteArray("mine"));
        QCOMPARE(readFile(target + QStringLiteral(".before-import-2")), QByteArray("first import"));
        QVERIFY(QFileInfo::exists(stageDir + QStringLiteral("/applied")));

        QDir(stageDir).removeRecursively();
        writeFile(stageDir + QStringLiteral("/config/panerorc"), "third import");
        putInPlace(stageDir, files); // (without the bookmarks)
        QCOMPARE(readFile(target), QByteArray("third import"));
        QCOMPARE(readFile(other), QByteArray("<marks/>"));
        QCOMPARE(readFile(stageDir + QStringLiteral("/failed")), QByteArray("data/panero/krbookmarks.xml\n"));
    }

    void importWritesThroughALink()
    {
#ifdef Q_OS_WIN
        QSKIP("the import is a script for /bin/sh");
#endif
        const QString dir = m_tmp.path() + QStringLiteral("/l"), dotfile = dir + QStringLiteral("/dotfiles/panerorc");
        const QString target = dir + QStringLiteral("/config/panerorc"), stageDir = dir + QStringLiteral("/stage");
        writeFile(dotfile, "mine");
        QVERIFY(QDir().mkpath(dir + QStringLiteral("/config")) && QFile::link(dotfile, target));
        writeFile(stageDir + QStringLiteral("/config/panerorc"), "imported");
        QProcess sh;
        sh.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), QString::fromLatin1(importScript()), QStringLiteral("import"),
                                             QStringLiteral("99999999"), QStringLiteral("true"), stageDir, QStringLiteral("config/panerorc"), target});
        QVERIFY(sh.waitForFinished());
        QVERIFY(QFileInfo(target).isSymLink());
        QCOMPARE(readFile(dotfile), QByteArray("imported"));
        QCOMPARE(readFile(target + QStringLiteral(".before-import")), QByteArray("mine"));
    }

    void acceptsAHandMadeExport()
    {
        const QString path = rawTarGz(m_tmp.path(), QStringLiteral("hand.tar.gz"),
                                      {manifest(), RawEntry{"config/", QByteArray(), '5', QByteArray()},
                                       file("config/panerorc", "[A]\nb=c\n")});
        Contents contents;
        QString error;
        QVERIFY2(readArchive(path, m_target, &contents, &error), qPrintable(error));
        QCOMPARE(contents.items.size(), 1);
        QCOMPARE(contents.items.at(0).localPath, m_target.configDir + QStringLiteral("/panerorc"));
    }

    void rejects_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<QList<RawEntry>>("entries");
        QTest::newRow("parent folder") << "traversal.tar.gz"
                                       << QList<RawEntry>{manifest(), file("config/panerorc"), file("../evil.xml")};
        QTest::newRow("parent inside a path") << "traversal2.tar.gz"
                                              << QList<RawEntry>{manifest(), file("data/panero/../../../.bashrc")};
        QTest::newRow("deep traversal to config") << "traversal3.tar.gz"
                                                  << QList<RawEntry>{manifest(), file("config/../../../../etc/panerorc")};
        QTest::newRow("absolute path") << "absolute.tar.gz"
                                       << QList<RawEntry>{manifest(), file("/etc/passwd"), file("config/panerorc")};
        QTest::newRow("absolute path with an allowed name")
            << "absolute2.tar.gz" << QList<RawEntry>{manifest(), file("/home/x/.config/panerorc")};
        QTest::newRow("unexpected file") << "unexpected.tar.gz"
                                         << QList<RawEntry>{manifest(), file("config/panerorc"), file("config/krusaderrc")};
        QTest::newRow("cloud configuration") << "cloud.tar.gz"
                                             << QList<RawEntry>{manifest(), file("config/panero/cloud/rclone.conf")};
        QTest::newRow("subfolder of data") << "subfolder.tar.gz"
                                           << QList<RawEntry>{manifest(), file("data/panero/offline/copy.xml")};
        QTest::newRow("unexpected top folder") << "folder.tar.gz"
                                               << QList<RawEntry>{manifest(), RawEntry{"bin/", QByteArray(), '5', QByteArray()},
                                                                  file("config/panerorc")};
        QTest::newRow("symbolic link") << "link.tar.gz"
                                       << QList<RawEntry>{manifest(), RawEntry{"data/panero/krbookmarks.xml", QByteArray(), '2',
                                                                               QByteArray("/etc/passwd")}};
        QTest::newRow("no manifest") << "nomanifest.tar.gz" << QList<RawEntry>{file("config/panerorc")};
        QTest::newRow("foreign manifest") << "foreign.tar.gz"
                                          << QList<RawEntry>{file("PANERO-SETTINGS.txt", "something else"), file("config/panerorc")};
        QTest::newRow("manifest only") << "empty.tar.gz" << QList<RawEntry>{manifest()};
    }

    void rejects()
    {
        QFETCH(QString, name);
        QFETCH(QList<RawEntry>, entries);
        const QString path = rawTarGz(m_tmp.path(), name, entries);
        QVERIFY(!path.isEmpty());
        Contents contents;
        QString error;
        QVERIFY2(!readArchive(path, m_target, &contents, &error), "the archive must be rejected");
        QVERIFY(!error.isEmpty());
        QVERIFY(contents.items.isEmpty());
        qInfo() << name << "->" << error;
        // nothing was written to the target locations
        QVERIFY(!QFileInfo::exists(m_target.configDir));
        QVERIFY(!QFileInfo::exists(m_target.dataDir));
    }

    void rejectsNonArchives()
    {
        const QString path = m_tmp.path() + QStringLiteral("/not-an-archive.tar.gz");
        writeFile(path, "this is plain text, not gzip");
        Contents contents;
        QString error;
        QVERIFY(!readArchive(path, m_target, &contents, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!readArchive(m_tmp.path() + QStringLiteral("/missing.tar.gz"), m_target, &contents, &error));
    }
};

QTEST_GUILESS_MAIN(PaneroSettingsArchiveTest)

#include "panerosettingsarchivetest.moc"
