/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "panerodefaultprograms.h"

#include <KConfig>
#include <KConfigGroup>
#include <KDesktopFile>
#include <KLocalizedString>
#include <KService/KApplicationTrader>
#include <KService/KService>
#include <KSharedConfig>

#include <QSet>
#include <QStandardPaths>

namespace
{
const char *const Group = "Panero Integration";
const char *const DefaultsGroup = "Default Applications";
const char *const AddedGroup = "Added Associations";

QString enabledKey(const QString &id)
{
    return QStringLiteral("Default Program ") + id;
}

/// the entries Panero replaced, per MIME type (an empty value: there was none)
KConfigGroup previousGroup(const QString &id)
{
    return KConfigGroup(KSharedConfig::openConfig(), QStringLiteral("Panero Previous Programs ") + id);
}

QString mimeAppsFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/mimeapps.list");
}

QStringList typesOf(const QString &desktopId)
{
    // read from the launcher itself: KService's database may be rebuilt first
    // after an installation, which the first start must not wait for
    const QString path = QStandardPaths::locate(QStandardPaths::ApplicationsLocation, desktopId);
    if (path.isEmpty())
        return QStringList();
    // a tool that is not built has a hidden launcher without types
    return KDesktopFile(path).desktopGroup().readXdgListEntry("MimeType");
}

/// The type a switch names comes first ("photos": JPEG, not the launcher's first one, APNG)
QStringList mainTypesFirst(QStringList types)
{
    for (const QString &type : {QStringLiteral("image/jpeg"), QStringLiteral("video/mp4"), QStringLiteral("text/plain")}) {
        if (types.removeAll(type) > 0)
            types.prepend(type);
    }
    return types;
}

QStringList entries(const KConfigGroup &group, const QString &type)
{
    return group.readEntry(type, QString()).split(QLatin1Char(';'), Qt::SkipEmptyParts);
}
}

QList<PaneroDefaultPrograms::Program> PaneroDefaultPrograms::programs()
{
    QList<Program> list;
    const auto add = [&list](const QString &id, const QString &text, const QString &desktopId) {
        if (!typesOf(desktopId).isEmpty()) {
            Program program;
            program.id = id;
            program.text = text;
            program.desktopId = desktopId;
            list << program;
        }
    };
    add(QStringLiteral("photos"), i18n("Open photos with Panero Photos"), QStringLiteral("io.github.norbcraft.panero.imageviewer.desktop"));
    // listed with its MIME type only when Panero PDF is built (app/Tools/CMakeLists.txt)
    add(QStringLiteral("pdf"), i18n("Open PDFs with Panero PDF"), QStringLiteral("io.github.norbcraft.panero.pdf.desktop"));
    // listed with its MIME types (video, audio) only when Panero Player is built
    add(QStringLiteral("player"), i18n("Open videos and music with Panero Player"), QStringLiteral("io.github.norbcraft.panero.player.desktop"));
    // listed with its MIME types (text, Markdown, code) only when Panero Text is built
    add(QStringLiteral("text"), i18n("Open text files with Panero Text"), QStringLiteral("io.github.norbcraft.panero.text.desktop"));
    return list;
}

bool PaneroDefaultPrograms::isDefault(const QString &file, const QString &desktopId, const QStringList &types)
{
    if (types.isEmpty())
        return false;
    KConfig mimeApps(file, KConfig::SimpleConfig);
    const KConfigGroup defaults(&mimeApps, DefaultsGroup);
    int ours = 0;
    for (const QString &type : types) {
        if (defaults.readEntry(type, QString()).section(QLatin1Char(';'), 0, 0) == desktopId)
            ++ours;
        else if (type == types.first())
            return false; // PDF, JPEG, MP4, plain text: what the switch names
    }
    return ours * 2 > types.size();
}

bool PaneroDefaultPrograms::isEnabled(const QString &id)
{
    for (const Program &program : programs()) {
        if (program.id == id)
            return isDefault(mimeAppsFile(), program.desktopId, mainTypesFirst(typesOf(program.desktopId)));
    }
    return false;
}

QString PaneroDefaultPrograms::otherProgramName(const QString &id)
{
    for (const Program &program : programs()) {
        if (program.id != id)
            continue;
        const QStringList types = typesOf(program.desktopId);
        const QString previous = previousGroup(id).readEntry(types.value(0), QString()).section(QLatin1Char(';'), 0, 0);
        KService::Ptr service = previous.isEmpty() ? KService::Ptr() : KService::serviceByStorageId(previous);
        if (!service) {
            for (const KService::Ptr &candidate : KApplicationTrader::queryByMimeType(types.value(0))) {
                if (candidate->storageId() != program.desktopId && !candidate->storageId().startsWith(QLatin1String("io.github.norbcraft.panero"))) {
                    service = candidate;
                    break;
                }
            }
        }
        return service ? service->name() : QString();
    }
    return QString();
}

bool PaneroDefaultPrograms::apply(const QString &file, const QString &desktopId, const QStringList &types, bool on, QMap<QString, QString> *previous)
{
    KConfig mimeApps(file, KConfig::SimpleConfig);
    KConfigGroup defaults(&mimeApps, DefaultsGroup);
    KConfigGroup added(&mimeApps, AddedGroup);
    for (const QString &type : types) {
        const QString entry = defaults.readEntry(type, QString());
        const bool ours = entry.section(QLatin1Char(';'), 0, 0) == desktopId;
        QStringList apps = entries(added, type);
        if (on) {
            if (!ours) {
                previous->insert(type, entry);
                defaults.writeEntry(type, desktopId);
            }
            // listed as an application for the type too, as the specification asks
            if (!apps.contains(desktopId)) {
                apps.prepend(desktopId);
                added.writeEntry(type, apps.join(QLatin1Char(';')) + QLatin1Char(';'));
            }
        } else {
            if (ours) {
                const QString before = previous->value(type);
                if (before.isEmpty())
                    defaults.deleteEntry(type); // the desktop's own choice again
                else
                    defaults.writeEntry(type, before);
            }
            if (apps.removeAll(desktopId) > 0) {
                if (apps.isEmpty())
                    added.deleteEntry(type);
                else
                    added.writeEntry(type, apps.join(QLatin1Char(';')) + QLatin1Char(';'));
            }
        }
    }
    return mimeApps.sync();
}

namespace
{
/// The "done" key of makeToolsDefaultOnce() for @p id: one for PDF and Player
/// (0.8.0~dev.1), one for Photos (the owner's test of dev.2, D-064) and one for Text
/// (Phase 31): a key of its own lets those who had the others get it at their next start.
const char *madeDefaultKey(const QString &id)
{
    if (id == QLatin1String("photos"))
        return "Photos Made Default";
    if (id == QLatin1String("text"))
        return "Text Made Default";
    return "Tools Made Default";
}
}

void PaneroDefaultPrograms::makeToolsDefaultOnce()
{
    KConfigGroup group(KSharedConfig::openConfig(), Group);
    if (group.readEntry("Tools Made Default", false) && group.readEntry("Photos Made Default", false)
        && group.readEntry("Text Made Default", false))
        return; // all done: no launcher is read
    QSet<QString> found;
    for (const Program &program : programs()) {
        const char *key = madeDefaultKey(program.id);
        if (group.readEntry(key, false))
            continue;
        found << QString::fromLatin1(key);
        // a switch the user has set is left alone
        if (group.hasKey(enabledKey(program.id)))
            continue;
        const QString error = setEnabled(program.id, true);
        if (!error.isEmpty())
            qWarning("Panero: %s", qPrintable(error));
    }
    // a tool whose launcher is not installed yet (an AppImage before it is added to
    // the menu) is not listed: the next start tries again
    for (const QString &key : qAsConst(found))
        group.writeEntry(key.toLatin1().constData(), true);
    if (!found.isEmpty())
        group.sync();
}

bool PaneroDefaultPrograms::madeDefaultAtFirstStart(const QString &id)
{
    const KConfigGroup group(KSharedConfig::openConfig(), Group);
    if (group.hasKey(enabledKey(id)))
        return false;
    return !group.readEntry(madeDefaultKey(id), false);
}

void PaneroDefaultPrograms::keep(const QString &id)
{
    KConfigGroup group(KSharedConfig::openConfig(), Group);
    group.writeEntry(enabledKey(id), isEnabled(id));
    group.sync();
}

QString PaneroDefaultPrograms::setEnabled(const QString &id, bool on)
{
    Program program;
    for (const Program &candidate : programs()) {
        if (candidate.id == id)
            program = candidate;
    }
    if (program.id.isEmpty())
        return i18n("This tool's launcher is not installed, so the desktop cannot start it for its files.");
    const QStringList types = typesOf(program.desktopId);
    KConfigGroup remembered = previousGroup(id);
    QMap<QString, QString> previous;
    for (const QString &type : types) {
        if (remembered.hasKey(type))
            previous.insert(type, remembered.readEntry(type, QString()));
    }
    if (!apply(mimeAppsFile(), program.desktopId, types, on, &previous))
        return i18n("Could not write %1.", mimeAppsFile());
    if (on) {
        for (auto it = previous.constBegin(); it != previous.constEnd(); ++it)
            remembered.writeEntry(it.key(), it.value());
    } else {
        remembered.deleteGroup();
    }
    KConfigGroup group(KSharedConfig::openConfig(), Group);
    group.writeEntry(enabledKey(id), on);
    group.sync();
    if (qEnvironmentVariableIsSet("PANERO_UI_TRACE"))
        fprintf(stderr, "ui: default program %s %s (%d types)\n", qPrintable(id), on ? "on" : "off", int(types.size()));
    return QString();
}
