/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// The F2 switch's change of mimeapps.list (PaneroDefaultPrograms::apply): on and
// off again, with and without a previous handler; the user's other entries stay.
// The tools made the default once (makeToolsDefaultOnce), Photos too (D-064 P1).

#include "panerodefaultprograms.h"

#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

class PaneroDefaultProgramsTest : public QObject
{
    Q_OBJECT

private:
    static QString value(const QString &file, const char *group, const QString &key)
    {
        KConfig config(file, KConfig::SimpleConfig);
        return KConfigGroup(&config, group).readEntry(key, QStringLiteral("<none>"));
    }

    static void write(const QString &file, const QByteArray &text)
    {
        QFile out(file);
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write(text);
    }

private Q_SLOTS:
    void onAndOffRestoresThePreviousHandler()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("mimeapps.list"));
        write(file,
              "[Default Applications]\napplication/pdf=org.gnome.Evince.desktop\ntext/plain=org.gnome.TextEditor.desktop\n"
              "[Added Associations]\napplication/pdf=org.gnome.Evince.desktop;\n");
        const QString panero = QStringLiteral("io.github.norbcraft.panero.pdf.desktop");
        QMap<QString, QString> previous;
        QVERIFY(PaneroDefaultPrograms::apply(file, panero, {QStringLiteral("application/pdf")}, true, &previous));
        QCOMPARE(value(file, "Default Applications", QStringLiteral("application/pdf")), panero);
        QCOMPARE(value(file, "Added Associations", QStringLiteral("application/pdf")), panero + QStringLiteral(";org.gnome.Evince.desktop;"));
        QCOMPARE(value(file, "Default Applications", QStringLiteral("text/plain")), QStringLiteral("org.gnome.TextEditor.desktop"));
        QCOMPARE(previous.value(QStringLiteral("application/pdf")), QStringLiteral("org.gnome.Evince.desktop"));

        // on again: Panero's own entry is not remembered as the previous one
        QVERIFY(PaneroDefaultPrograms::apply(file, panero, {QStringLiteral("application/pdf")}, true, &previous));
        QCOMPARE(previous.value(QStringLiteral("application/pdf")), QStringLiteral("org.gnome.Evince.desktop"));

        QVERIFY(PaneroDefaultPrograms::apply(file, panero, {QStringLiteral("application/pdf")}, false, &previous));
        QCOMPARE(value(file, "Default Applications", QStringLiteral("application/pdf")), QStringLiteral("org.gnome.Evince.desktop"));
        QCOMPARE(value(file, "Added Associations", QStringLiteral("application/pdf")), QStringLiteral("org.gnome.Evince.desktop;"));
        QCOMPARE(value(file, "Default Applications", QStringLiteral("text/plain")), QStringLiteral("org.gnome.TextEditor.desktop"));
    }

    void withoutAPreviousHandlerTheDesktopChoosesAgain()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("mimeapps.list"));
        const QString panero = QStringLiteral("io.github.norbcraft.panero.imageviewer.desktop");
        const QStringList types{QStringLiteral("image/jpeg"), QStringLiteral("image/png")};
        QMap<QString, QString> previous;
        QVERIFY(PaneroDefaultPrograms::apply(file, panero, types, true, &previous));
        QCOMPARE(value(file, "Default Applications", QStringLiteral("image/png")), panero);
        QCOMPARE(previous.value(QStringLiteral("image/jpeg"), QStringLiteral("<unset>")), QString());
        QVERIFY(PaneroDefaultPrograms::apply(file, panero, types, false, &previous));
        QCOMPARE(value(file, "Default Applications", QStringLiteral("image/jpeg")), QStringLiteral("<none>"));
        QCOMPARE(value(file, "Added Associations", QStringLiteral("image/png")), QStringLiteral("<none>"));
    }

    void anotherProgramChosenMeanwhileStays()
    {
        // the user chose another program after switching on: off leaves it
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("mimeapps.list"));
        const QString panero = QStringLiteral("io.github.norbcraft.panero.pdf.desktop");
        QMap<QString, QString> previous;
        QVERIFY(PaneroDefaultPrograms::apply(file, panero, {QStringLiteral("application/pdf")}, true, &previous));
        {
            KConfig config(file, KConfig::SimpleConfig);
            KConfigGroup(&config, "Default Applications").writeEntry(QStringLiteral("application/pdf"), QStringLiteral("okular.desktop"));
        }
        QVERIFY(PaneroDefaultPrograms::apply(file, panero, {QStringLiteral("application/pdf")}, false, &previous));
        QCOMPARE(value(file, "Default Applications", QStringLiteral("application/pdf")), QStringLiteral("okular.desktop"));
    }

    void photosOnceAlsoForThoseWhoHadTheTools()
    {
        // D-064 P1: a user of 0.8.0~dev.2 had the tools made default ("Tools Made
        // Default") and Photos left alone; the next start makes Photos the default
        // once, and leaves the switch the user set for PDF
        QTemporaryDir dir;
        qputenv("XDG_CONFIG_HOME", dir.filePath(QStringLiteral("config")).toUtf8());
        qputenv("XDG_DATA_HOME", dir.filePath(QStringLiteral("data")).toUtf8());
        qputenv("XDG_DATA_DIRS", dir.filePath(QStringLiteral("share")).toUtf8());
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("config"))));
        QVERIFY(QDir().mkpath(dir.filePath(QStringLiteral("share/applications"))));
        write(dir.filePath(QStringLiteral("share/applications/io.github.norbcraft.panero.imageviewer.desktop")),
              "[Desktop Entry]\nType=Application\nName=Photos\nExec=true\nMimeType=image/jpeg;image/png;\n");
        write(dir.filePath(QStringLiteral("share/applications/io.github.norbcraft.panero.pdf.desktop")),
              "[Desktop Entry]\nType=Application\nName=PDF\nExec=true\nMimeType=application/pdf;\n");
        const QString file = dir.filePath(QStringLiteral("config/mimeapps.list"));
        write(file, "[Default Applications]\nimage/jpeg=org.gnome.Loupe.desktop\n");
        KSharedConfig::Ptr config = KSharedConfig::openConfig();
        config->reparseConfiguration();
        KConfigGroup group(config, "Panero Integration");
        group.writeEntry("Tools Made Default", true);
        group.writeEntry("Default Program pdf", false);
        group.sync();

        PaneroDefaultPrograms::makeToolsDefaultOnce();
        const QString photos = QStringLiteral("io.github.norbcraft.panero.imageviewer.desktop");
        QCOMPARE(value(file, "Default Applications", QStringLiteral("image/jpeg")), photos);
        QCOMPARE(value(file, "Default Applications", QStringLiteral("application/pdf")), QStringLiteral("<none>"));
        QCOMPARE(group.readEntry("Photos Made Default", false), true);

        // once: Photos switched off by the user stays off at the next start
        QVERIFY(PaneroDefaultPrograms::setEnabled(QStringLiteral("photos"), false).isEmpty());
        QCOMPARE(value(file, "Default Applications", QStringLiteral("image/jpeg")), QStringLiteral("org.gnome.Loupe.desktop"));
        PaneroDefaultPrograms::makeToolsDefaultOnce();
        QCOMPARE(value(file, "Default Applications", QStringLiteral("image/jpeg")), QStringLiteral("org.gnome.Loupe.desktop"));

        // the switch says what is true (review 4-14): another PDF program chosen in the
        // desktop's settings turns it off, and it can be turned on again
        const QString pdf = QStringLiteral("io.github.norbcraft.panero.pdf.desktop");
        QVERIFY(PaneroDefaultPrograms::setEnabled(QStringLiteral("pdf"), true).isEmpty());
        QVERIFY(PaneroDefaultPrograms::isEnabled(QStringLiteral("pdf")));
        {
            KConfig apps(file, KConfig::SimpleConfig);
            KConfigGroup(&apps, "Default Applications").writeEntry(QStringLiteral("application/pdf"), QStringLiteral("okular.desktop"));
        }
        QVERIFY(!PaneroDefaultPrograms::isEnabled(QStringLiteral("pdf")));
        QVERIFY(PaneroDefaultPrograms::setEnabled(QStringLiteral("pdf"), true).isEmpty());
        QCOMPARE(value(file, "Default Applications", QStringLiteral("application/pdf")), pdf);
        QVERIFY(PaneroDefaultPrograms::isEnabled(QStringLiteral("pdf")));
        // … and Panero chosen there turns it on
        QVERIFY(!PaneroDefaultPrograms::isEnabled(QStringLiteral("photos")));
        {
            KConfig apps(file, KConfig::SimpleConfig);
            for (const char *type : {"image/jpeg", "image/png"})
                KConfigGroup(&apps, "Default Applications").writeEntry(type, photos);
        }
        QVERIFY(PaneroDefaultPrograms::isEnabled(QStringLiteral("photos")));
    }

    void oneKindOfFileElsewhereLeavesTheSwitchOn()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(QStringLiteral("mimeapps.list"));
        const QString panero = QStringLiteral("io.github.norbcraft.panero.imageviewer.desktop");
        const QStringList types{QStringLiteral("image/jpeg"), QStringLiteral("image/png"), QStringLiteral("image/svg+xml")};
        write(file,
              "[Default Applications]\nimage/jpeg=io.github.norbcraft.panero.imageviewer.desktop\n"
              "image/png=io.github.norbcraft.panero.imageviewer.desktop;gimp.desktop\nimage/svg+xml=org.inkscape.Inkscape.desktop\n");
        QVERIFY(PaneroDefaultPrograms::isDefault(file, panero, types));
        write(file,
              "[Default Applications]\nimage/jpeg=org.gnome.Loupe.desktop\nimage/png=io.github.norbcraft.panero.imageviewer.desktop\n"
              "image/svg+xml=io.github.norbcraft.panero.imageviewer.desktop\n");
        QVERIFY(!PaneroDefaultPrograms::isDefault(file, panero, types));
        QVERIFY(!PaneroDefaultPrograms::isDefault(dir.filePath(QStringLiteral("none")), panero, types));
    }
};

QTEST_GUILESS_MAIN(PaneroDefaultProgramsTest)
#include "panerodefaultprogramstest.moc"
