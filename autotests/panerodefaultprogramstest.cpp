/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// The F2 switch's change of mimeapps.list (PaneroDefaultPrograms::apply): on and
// off again, with and without a previous handler; the user's other entries stay.

#include "panerodefaultprograms.h"

#include <KConfig>
#include <KConfigGroup>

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
};

QTEST_GUILESS_MAIN(PaneroDefaultProgramsTest)
#include "panerodefaultprogramstest.moc"
