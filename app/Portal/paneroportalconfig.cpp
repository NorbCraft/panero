/*
    SPDX-FileCopyrightText: 2026 Panero contributors

    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "paneroportalconfig.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace
{
const QString FileChooserKey = QStringLiteral("org.freedesktop.impl.portal.FileChooser");
const QString ReplacedPrefix = QStringLiteral("# Panero replaced: ");
const QString AddedLine = QStringLiteral("# Panero added the next line");
const QString AddedSection = QStringLiteral("# Panero added this section");

QString tr(const char *text)
{
    return QCoreApplication::translate("PaneroPortalConfig", text);
}

QString readText(const QString &path)
{
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromUtf8(file.readAll());
}

QString writeText(const QString &path, const QString &text)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return tr("Panero cannot make the folder %1.").arg(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(text.toUtf8()) < 0 || !file.commit())
        return tr("Panero cannot write %1: %2").arg(path, file.errorString());
    return QString();
}

QString home()
{
    return QDir::homePath();
}

QString envOr(const char *name, const QString &fallback)
{
    const QString value = qEnvironmentVariable(name);
    return value.isEmpty() ? fallback : value;
}

QStringList envList(const char *name, const QString &fallback)
{
    return envOr(name, fallback).split(QLatin1Char(':'), Qt::SkipEmptyParts);
}

QStringList chain(const QString &value)
{
    QStringList names;
    for (const QString &part : value.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString name = part.trimmed();
        if (!name.isEmpty())
            names << name;
    }
    return names;
}

QString keyOf(const QString &line)
{
    const int equals = line.indexOf(QLatin1Char('='));
    return equals < 0 ? QString() : line.left(equals).trimmed();
}

QString valueOf(const QString &line)
{
    const int equals = line.indexOf(QLatin1Char('='));
    return equals < 0 ? QString() : line.mid(equals + 1).trimmed();
}

bool isSection(const QString &line)
{
    return line.trimmed().startsWith(QLatin1Char('['));
}

/// The [preferred] section: its header's line, and the line after its last entry.
bool findPreferred(const QStringList &lines, int *header, int *end)
{
    *header = -1;
    for (int i = 0; i < lines.size(); ++i) {
        if (lines.at(i).trimmed() == QLatin1String("[preferred]")) {
            *header = i;
            break;
        }
    }
    if (*header < 0)
        return false;
    *end = *header + 1;
    for (int i = *header + 1; i < lines.size() && !isSection(lines.at(i)); ++i) {
        if (!lines.at(i).trimmed().isEmpty())
            *end = i + 1;
    }
    return true;
}

/// "Interfaces=…;" and "UseIn=…;" of a .portal file.
QStringList portalList(const QString &text, const QString &key)
{
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        if (keyOf(line) == key)
            return chain(valueOf(line));
    }
    return QStringList();
}
} // namespace

namespace PaneroPortalConfig
{
QStringList currentDesktops()
{
    QStringList desktops;
    for (const QString &desktop : qEnvironmentVariable("XDG_CURRENT_DESKTOP").split(QLatin1Char(':'), Qt::SkipEmptyParts))
        desktops << desktop.trimmed().toLower();
    desktops.removeAll(QString());
    return desktops;
}

QStringList configFolders()
{
    QStringList bases;
    bases << envOr("XDG_CONFIG_HOME", home() + QLatin1String("/.config"));
    bases << envList("XDG_CONFIG_DIRS", QStringLiteral("/etc/xdg"));
    bases << QStringLiteral("/etc");
    bases << envOr("XDG_DATA_HOME", home() + QLatin1String("/.local/share"));
    bases << envList("XDG_DATA_DIRS", QStringLiteral("/usr/local/share:/usr/share"));
    bases << QStringLiteral("/usr/share");
    QStringList folders;
    for (const QString &base : qAsConst(bases)) {
        const QString folder = QDir::cleanPath(base + QLatin1String("/xdg-desktop-portal"));
        if (!folders.contains(folder))
            folders << folder;
    }
    return folders;
}

QStringList candidates(const QStringList &desktops, const QStringList &folders)
{
    QStringList files;
    for (const QString &folder : folders) {
        for (const QString &desktop : desktops)
            files << folder + QLatin1Char('/') + desktop + QLatin1String("-portals.conf");
        files << folder + QLatin1String("/portals.conf");
    }
    return files;
}

QString effectiveFile()
{
    for (const QString &file : candidates(currentDesktops(), configFolders())) {
        if (QFileInfo(file).isFile())
            return file;
    }
    return QString();
}

QString userFile()
{
    const QStringList desktops = currentDesktops();
    return configFolders().first() + QLatin1Char('/') + (desktops.isEmpty() ? QStringLiteral("portals.conf") : desktops.first() + QLatin1String("-portals.conf"));
}

QString portalsFolder()
{
    return envOr("XDG_DESKTOP_PORTAL_DIR", QStringLiteral("/usr/share/xdg-desktop-portal/portals"));
}

bool isInstalled()
{
    return QFileInfo(portalsFolder() + QLatin1Char('/') + QLatin1String(Backend) + QLatin1String(".portal")).isFile();
}

QString ownMarker()
{
    return QStringLiteral("# Made by Panero (Settings > Desktop Integration, \"Open and Save dialogs\"); turning it off removes this file.");
}

QStringList fileChooserBackends(const QString &text)
{
    const QStringList lines = text.split(QLatin1Char('\n'));
    int header = 0;
    int end = 0;
    if (!findPreferred(lines, &header, &end))
        return QStringList();
    QStringList fallback;
    for (int i = header + 1; i < end; ++i) {
        const QString line = lines.at(i).trimmed();
        if (line.startsWith(QLatin1Char('#')))
            continue;
        if (keyOf(line) == FileChooserKey)
            return chain(valueOf(line));
        if (keyOf(line) == QLatin1String("default"))
            fallback = chain(valueOf(line));
    }
    return fallback;
}

QStringList legacyFileChoosers(const QStringList &desktops)
{
    QStringList names;
    const QDir folder(portalsFolder());
    for (const QString &file : folder.entryList({QStringLiteral("*.portal")}, QDir::Files, QDir::Name)) {
        const QString text = readText(folder.absoluteFilePath(file));
        const QString name = QFileInfo(file).completeBaseName();
        if (name == QLatin1String(Backend) || !portalList(text, QStringLiteral("Interfaces")).contains(FileChooserKey))
            continue;
        for (const QString &desktop : portalList(text, QStringLiteral("UseIn"))) {
            if (desktops.contains(desktop.toLower()) && !names.contains(name))
                names << name;
        }
    }
    if (!names.contains(QStringLiteral("gtk")) && QFileInfo(folder.absoluteFilePath(QStringLiteral("gtk.portal"))).isFile())
        names << QStringLiteral("gtk");
    return names;
}

QString withPanero(const QString &text, const QStringList &fallbackWhenNone)
{
    QStringList lines = text.isEmpty() ? QStringList() : text.split(QLatin1Char('\n'));
    // Panero alone: xdg-desktop-portal 1.18 does not keep a line's order (it takes the first
    // installed backend in its own order, the desktop's before others), so "panero;gnome;"
    // would give GNOME's dialog. The backends Panero hands over to are the ones of the line
    // replaced (previousFileChoosers); without Panero installed the desktop's come back.
    const QString line = FileChooserKey + QLatin1Char('=') + QLatin1String(Backend) + QLatin1Char(';');

    int header = 0;
    int end = 0;
    if (!findPreferred(lines, &header, &end)) {
        // no [preferred] yet: the section with the dialogs' line (and, for a new file, every other portal as before),
        // before the text's last line break so that taking it out gives the text back as it was
        QStringList section;
        section << AddedSection << QStringLiteral("[preferred]");
        if (text.trimmed().isEmpty() && !fallbackWhenNone.isEmpty())
            section << QStringLiteral("default=") + fallbackWhenNone.join(QLatin1Char(';')) + QLatin1Char(';');
        section << line;
        if (lines.isEmpty())
            lines << QString();
        int at = lines.size();
        if (lines.last().isEmpty())
            at = lines.size() - 1;
        for (int i = section.size() - 1; i >= 0; --i)
            lines.insert(at, section.at(i));
        return lines.join(QLatin1Char('\n'));
    }
    for (int i = header + 1; i < end; ++i) {
        if (keyOf(lines.at(i).trimmed()) == FileChooserKey && !lines.at(i).trimmed().startsWith(QLatin1Char('#'))) {
            const QString old = lines.at(i);
            lines[i] = line;
            lines.insert(i, ReplacedPrefix + old);
            return lines.join(QLatin1Char('\n'));
        }
    }
    lines.insert(end, line);
    lines.insert(end, AddedLine);
    return lines.join(QLatin1Char('\n'));
}

QString withoutPanero(const QString &text)
{
    QStringList lines = text.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size(); ++i) {
        const QString line = lines.at(i);
        const bool ours = i + 1 < lines.size() && keyOf(lines.at(i + 1)) == FileChooserKey;
        if (line.startsWith(ReplacedPrefix) && ours) {
            lines[i + 1] = line.mid(ReplacedPrefix.size());
            lines.removeAt(i);
            --i;
        } else if (line == AddedLine && ours) {
            lines.removeAt(i + 1);
            lines.removeAt(i);
            --i;
        } else if (line == AddedSection) {
            // the section header and Panero's lines after it
            int last = i + 1;
            while (last + 1 < lines.size() && !isSection(lines.at(last + 1)) && !lines.at(last + 1).trimmed().isEmpty())
                ++last;
            for (int k = last; k >= i; --k)
                lines.removeAt(k);
            --i;
        }
    }
    return lines.join(QLatin1Char('\n'));
}

QStringList previousFileChoosers(const QString &text)
{
    for (const QString &line : text.split(QLatin1Char('\n'))) {
        if (line.startsWith(ReplacedPrefix))
            return chain(valueOf(line.mid(ReplacedPrefix.size())));
    }
    const QStringList lines = text.split(QLatin1Char('\n'));
    int header = 0;
    int end = 0;
    if (findPreferred(lines, &header, &end)) {
        for (int i = header + 1; i < end; ++i) {
            if (keyOf(lines.at(i).trimmed()) == QLatin1String("default") && !lines.at(i).trimmed().startsWith(QLatin1Char('#')))
                return chain(valueOf(lines.at(i)));
        }
    }
    return QStringList();
}

bool isEnabled()
{
    const QString file = effectiveFile();
    return !file.isEmpty() && fileChooserBackends(readText(file)).value(0) == QLatin1String(Backend);
}

void restartPortal(QObject *context, const std::function<void(const QString &error)> &done)
{
    QDBusMessage restart = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.systemd1"), QStringLiteral("/org/freedesktop/systemd1"),
                                                          QStringLiteral("org.freedesktop.systemd1.Manager"), QStringLiteral("RestartUnit"));
    restart << QStringLiteral("xdg-desktop-portal.service") << QStringLiteral("replace");
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(restart, 10000), context);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, context, [watcher, done]() {
        watcher->deleteLater();
        const QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        done(reply.isError() ? reply.error().message() : QString());
    });
}

QString setEnabled(bool on)
{
    if (on == isEnabled())
        return QString();
    const QString userFolder = configFolders().first();
    if (on) {
        if (!isInstalled())
            return tr("Panero's Open and Save dialog for other applications is not installed. It comes with Panero's package.");
        const QString target = userFile();
        const QString effective = effectiveFile();
        const QStringList legacy = legacyFileChoosers(currentDesktops());
        if (effective == target)
            return writeText(target, withPanero(readText(target), legacy));
        // a copy of the configuration in use, so every other portal stays as it was
        const QString base = effective.isEmpty() ? QString() : readText(effective);
        return writeText(target, ownMarker() + QLatin1Char('\n') + withPanero(base, legacy));
    }
    const QString effective = effectiveFile();
    if (effective.isEmpty() || !effective.startsWith(userFolder + QLatin1Char('/')))
        return tr("Panero's dialog is set in %1, outside your own settings. Change it there.").arg(effective);
    const QString text = readText(effective);
    if (text.startsWith(ownMarker())) {
        if (!QFile::remove(effective))
            return tr("Panero cannot remove %1.").arg(effective);
        return QString();
    }
    return writeText(effective, withoutPanero(text));
}

QStringList fallbackBackends()
{
    const QString text = readText(effectiveFile());
    QStringList names = fileChooserBackends(text);
    names.removeAll(QLatin1String(Backend));
    if (names.isEmpty())
        names = previousFileChoosers(text);
    names.removeAll(QLatin1String(Backend));
    names.removeAll(QStringLiteral("*"));
    names.removeAll(QStringLiteral("none"));
    if (names.isEmpty())
        names = legacyFileChoosers(currentDesktops());
    return names;
}
} // namespace PaneroPortalConfig
