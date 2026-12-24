/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroimport.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <QXmlStreamReader>

#include <KConfigCore/KConfig>
#include <KConfigCore/KConfigGroup>

class PaneroImportTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    PaneroImport::Paths m_paths;
    int m_case = 0;

    static void writeFile(const QString &path, const QByteArray &content)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(content);
    }
    static QByteArray hashOf(const QString &path)
    {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly))
            return QByteArray();
        return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256);
    }

private Q_SLOTS:
    void init()
    {
        QVERIFY(m_dir.isValid());
        const QString base = m_dir.path() + QStringLiteral("/case-") + QString::number(++m_case);
        m_paths.krusaderConfig = base + QStringLiteral("/config/krusaderrc");
        m_paths.paneroConfig = base + QStringLiteral("/config/panerorc");
        m_paths.krusaderData = base + QStringLiteral("/data/krusader");
        m_paths.paneroData = base + QStringLiteral("/data/panero");
        m_paths.pendingFlag = base + QStringLiteral("/config/panero-import-krusader.pending");
    }

    void noKrusaderConfig()
    {
        QStringList copied;
        QString error;
        QVERIFY(!PaneroImport::krusaderSettingsExist(m_paths));
        QVERIFY(!PaneroImport::importKrusaderSettings(m_paths, &copied, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!QFile::exists(m_paths.paneroConfig));
    }

    void importCopiesAndKeepsOriginals()
    {
        writeFile(m_paths.krusaderConfig, "[Look&Feel]\nMouse Selection=2\n");
        writeFile(m_paths.krusaderData + QStringLiteral("/krbookmarks.xml"), "<xbel/>\n");
        writeFile(m_paths.krusaderData + QStringLiteral("/sub dir/useractions.xml"), "<KrusaderUserActions/>\n");
        const QByteArray cfgHash = hashOf(m_paths.krusaderConfig);
        const QByteArray bmHash = hashOf(m_paths.krusaderData + QStringLiteral("/krbookmarks.xml"));

        QStringList copied;
        QString error;
        QVERIFY2(PaneroImport::importKrusaderSettings(m_paths, &copied, &error), qPrintable(error));
        QCOMPARE(copied.size(), 3);

        // originals untouched
        QCOMPARE(hashOf(m_paths.krusaderConfig), cfgHash);
        QCOMPARE(hashOf(m_paths.krusaderData + QStringLiteral("/krbookmarks.xml")), bmHash);

        // copies present, config marked as imported
        KConfig imported(m_paths.paneroConfig, KConfig::SimpleConfig);
        QCOMPARE(KConfigGroup(&imported, "Look&Feel").readEntry("Mouse Selection", 0), 2);
        QVERIFY(!KConfigGroup(&imported, "Panero").readEntry("Imported From Krusader", QString()).isEmpty());
        QVERIFY(QFile::exists(m_paths.paneroData + QStringLiteral("/krbookmarks.xml")));
        QVERIFY(QFile::exists(m_paths.paneroData + QStringLiteral("/sub dir/useractions.xml")));
    }

    void existingPaneroFilesAreBackedUp()
    {
        writeFile(m_paths.krusaderConfig, "[A]\nx=1\n");
        writeFile(m_paths.paneroConfig, "[B]\ny=2\n");
        QString error;
        QVERIFY2(PaneroImport::importKrusaderSettings(m_paths, nullptr, &error), qPrintable(error));
        const QStringList backups = QDir(QFileInfo(m_paths.paneroConfig).absolutePath())
            .entryList({QStringLiteral("panerorc.before-krusader-import-*")}, QDir::Files);
        QCOMPARE(backups.size(), 1);
        KConfig backup(QFileInfo(m_paths.paneroConfig).absolutePath() + QLatin1Char('/') + backups.first(),
                       KConfig::SimpleConfig);
        QCOMPARE(KConfigGroup(&backup, "B").readEntry("y", 0), 2);
    }

    void panerosOwnGroupsStay()
    {
        // review 4-7: the choices about default programs, and what else only Panero knows
        writeFile(m_paths.krusaderConfig, "[Look&Feel]\nToolbar=1\n");
        writeFile(m_paths.paneroConfig,
                  "[Look&Feel]\nToolbar=0\n[Panero Integration]\nText Default Offered=true\n"
                  "[Panero Previous Programs text][Types]\ntext/plain=gedit.desktop\n[Panero Pins]\nPins=/a,/b\n");
        QString error;
        QVERIFY2(PaneroImport::importKrusaderSettings(m_paths, nullptr, &error), qPrintable(error));
        const KConfig config(m_paths.paneroConfig, KConfig::SimpleConfig);
        QCOMPARE(config.group("Look&Feel").readEntry("Toolbar", 0), 1);
        QCOMPARE(config.group("Panero Integration").readEntry("Text Default Offered", false), true);
        QCOMPARE(config.group("Panero Previous Programs text").group("Types").readEntry("text/plain"), QStringLiteral("gedit.desktop"));
        QCOMPARE(config.group("Panero Pins").readEntry("Pins", QStringList()).size(), 2);
        QCOMPARE(config.group("Panero").readEntry("Krusader Import Offered", false), true);
    }

    void pendingImportRunsOnceAndRemovesFlag()
    {
        writeFile(m_paths.krusaderConfig, "[A]\nx=1\n");
        QString error;
        QVERIFY(!PaneroImport::runPendingImport(m_paths, &error)); // nothing scheduled
        QVERIFY(PaneroImport::schedulePendingImport(m_paths));
        QVERIFY(QFile::exists(m_paths.pendingFlag));
        QVERIFY2(PaneroImport::runPendingImport(m_paths, &error), qPrintable(error));
        QVERIFY(!QFile::exists(m_paths.pendingFlag));
        QVERIFY(QFile::exists(m_paths.paneroConfig));
    }

    // The sample user actions come from Krusader too: none may take a key or run as root
    // in a new profile (Ctrl+E was "Edit as root").
    void sampleActionsAreHarmless()
    {
        QFile f(QString::fromUtf8(PANERO_SOURCE_DIR "/app/useraction_examples.xml"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QXmlStreamReader xml(&f);
        int actions = 0;
        QString name;
        while (!xml.atEnd()) {
            if (xml.readNext() != QXmlStreamReader::StartElement)
                continue;
            if (xml.name() == QLatin1String("action")) {
                ++actions;
                name = xml.attributes().value(QStringLiteral("name")).toString();
            }
            QVERIFY2(xml.name() != QLatin1String("defaultshortcut"), qPrintable(name + QStringLiteral(" has a key")));
            if (xml.name() != QLatin1String("command"))
                continue;
            QVERIFY2(!xml.attributes().hasAttribute(QStringLiteral("run_as")), qPrintable(name + QStringLiteral(" runs as another user")));
            const QString command = xml.readElementText();
            QVERIFY2(!command.contains(QLatin1String("sudo")), qPrintable(command));
        }
        QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
        QVERIFY(actions > 5);
    }
};

QTEST_GUILESS_MAIN(PaneroImportTest)
#include "paneroimporttest.moc"
